#include <Arduino.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <esp_now.h>

TFT_eSPI tft;

namespace {
constexpr float PRESSURE_MIN = 0.0f;
constexpr float PRESSURE_MAX = 3000.0f;
constexpr float ALARM_LOW = 300.0f;
constexpr float ALARM_HIGH = 2700.0f;
constexpr uint32_t SIGNAL_TIMEOUT_MS = 5000;

constexpr uint16_t BACKGROUND = 0x0841;
constexpr uint16_t PANEL = 0x10A2;
constexpr uint16_t BORDER = 0x39E7;
constexpr uint16_t HEADER = 0x0014;

float previousPressure = 0.0f;
volatile float receivedPressure = 0.0f;
volatile uint32_t lastPacketTime = 0;
volatile bool newPressureAvailable = false;

uint16_t statusColor(float pressure) {
  if (pressure <= ALARM_LOW || pressure >= ALARM_HIGH) {
    return TFT_RED;
  }
  if (pressure <= 600.0f || pressure >= 2400.0f) {
    return TFT_YELLOW;
  }
  return TFT_GREEN;
}

const char* statusText(float pressure) {
  if (pressure <= ALARM_LOW) return "PRESSAO BAIXA";
  if (pressure >= ALARM_HIGH) return "PRESSAO ALTA";
  if (pressure <= 600.0f || pressure >= 2400.0f) return "ATENCAO";
  return "NORMAL";
}

void drawStaticScreen() {
  tft.fillScreen(BACKGROUND);

  // Cabecalho.
  tft.fillRect(0, 0, 480, 48, HEADER);
  tft.drawFastHLine(0, 47, 480, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, HEADER);
  tft.setTextSize(2);
  tft.drawString("ISM Engenharia", 240, 23, 2);
  tft.setTextSize(1);

  // Painel principal.
  tft.fillRoundRect(12, 60, 310, 210, 8, PANEL);
  tft.drawRoundRect(12, 60, 310, 210, 8, BORDER);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("PRESSAO MEDIDA", 28, 74, 2);
  tft.setTextDatum(TR_DATUM);
  tft.drawString("PT-101", 304, 74, 2);

  // Barra e escala de 0 a 3000 psi.
  tft.drawRoundRect(32, 181, 270, 28, 5, TFT_LIGHTGREY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, PANEL);
  for (int value = 0; value <= 3000; value += 600) {
    const int x = 34 + value * 266 / 3000;
    tft.drawFastVLine(x, 211, 8, TFT_LIGHTGREY);
    tft.drawString(String(value), x, 232, 2);
  }
  tft.drawString("Faixa: 0 a 3000 psi", 167, 255, 2);

  // Painel de informacoes.
  tft.fillRoundRect(334, 60, 134, 210, 8, PANEL);
  tft.drawRoundRect(334, 60, 134, 210, 8, BORDER);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_CYAN, PANEL);
  tft.drawString("PROCESSO", 401, 78, 2);
  tft.drawFastHLine(350, 94, 102, BORDER);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Limite alto", 401, 112, 2);
  tft.setTextColor(TFT_RED, PANEL);
  tft.drawString("2700 psi", 401, 132, 2);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Limite baixo", 401, 158, 2);
  tft.setTextColor(TFT_YELLOW, PANEL);
  tft.drawString("300 psi", 401, 178, 2);

  tft.setTextColor(TFT_LIGHTGREY, PANEL);
  tft.drawString("Tendencia", 401, 206, 2);

  // Rodape.
  tft.fillRect(0, 282, 480, 38, HEADER);
  tft.drawFastHLine(0, 282, 480, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, HEADER);
  tft.drawString("Projeto de Rafael C. Melo", 240, 302, 2);
}

void updateScreen(float pressure) {
  const uint16_t color = statusColor(pressure);

  // Valor principal.
  tft.fillRect(28, 98, 276, 68, PANEL);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(color, PANEL);
  tft.drawString(String(pressure, 0), 226, 132, 7);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, PANEL);
  tft.drawString("psi", 238, 142, 4);

  // Preenchimento proporcional da barra.
  const int barWidth =
      constrain(static_cast<int>(pressure * 266.0f / PRESSURE_MAX), 0, 266);
  tft.fillRoundRect(34, 183, 266, 24, 4, TFT_BLACK);
  if (barWidth > 0) {
    tft.fillRoundRect(34, 183, barWidth, 24, 4, color);
  }

  // Estado e tendencia.
  tft.fillRect(346, 222, 110, 38, PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(color, PANEL);
  tft.drawString(statusText(pressure), 401, 247, 2);

  tft.fillRect(374, 218, 54, 20, PANEL);
  tft.setTextColor(TFT_CYAN, PANEL);
  const char* trend =
      pressure > previousPressure + 0.02f ? "SUBINDO" :
      pressure < previousPressure - 0.02f ? "CAINDO" : "ESTAVEL";
  tft.drawString(trend, 401, 226, 1);

  previousPressure = pressure;
}

void showNoSignal() {
  tft.fillRect(28, 98, 276, 68, PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_RED, PANEL);
  tft.drawString("--", 167, 132, 7);

  tft.fillRoundRect(34, 183, 266, 24, 4, TFT_BLACK);
  tft.fillRect(346, 218, 110, 42, PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_RED, PANEL);
  tft.drawString("SEM SINAL", 401, 242, 2);
}

void onPressureReceived(const uint8_t* senderMac, const uint8_t* data,
                        int dataLength) {
  if (dataLength != sizeof(float)) return;

  float pressure;
  memcpy(&pressure, data, sizeof(pressure));
  if (!isfinite(pressure) ||
      pressure < PRESSURE_MIN || pressure > PRESSURE_MAX) {
    return;
  }

  receivedPressure = pressure;
  lastPacketTime = millis();
  newPressureAvailable = true;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);

  tft.init();
  tft.setRotation(3);  // Rotacao de 180 graus em relacao a paisagem normal.
  drawStaticScreen();
  showNoSignal();

  Serial.println("Supervisorio ISM Engenharia iniciado.");

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  Serial.print("MAC do receptor ESP-NOW: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ERRO ao iniciar ESP-NOW.");
    return;
  }

  esp_now_register_recv_cb(onPressureReceived);
  Serial.println("ESP-NOW pronto. Aguardando pressao...");
}

void loop() {
  static bool signalLost = true;

  if (newPressureAvailable) {
    const float pressure = receivedPressure;
    newPressureAvailable = false;

    updateScreen(pressure);
    signalLost = false;
    Serial.printf("Recebido: %.0f psi | %s\n",
                  pressure, statusText(pressure));
  }

  if (!signalLost && millis() - lastPacketTime > SIGNAL_TIMEOUT_MS) {
    showNoSignal();
    signalLost = true;
    Serial.println("ESP-NOW: sinal perdido.");
  }

  delay(10);
}
