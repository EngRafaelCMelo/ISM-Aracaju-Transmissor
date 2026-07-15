#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>

namespace {
// Ajuste estes valores conforme o seu transdutor e condicionamento de sinal.
constexpr float PRESSURE_MIN_PSI = 0.0f;
constexpr float PRESSURE_MAX_PSI = 3000.0f;

// Transdutor 4-20 mA com resistor shunt medido em 149,8 ohms:
// 4 mA * 149,8 ohms = 0,5992 V; 20 mA * 149,8 ohms = 2,996 V.
constexpr float SENSOR_MIN_VOLTAGE = 0.5992f;
constexpr float SENSOR_MAX_VOLTAGE = 2.996f;

constexpr uint8_t PRESSURE_ADC_PIN = 34;
constexpr uint32_t SEND_INTERVAL_MS = 500;
constexpr uint8_t ADC_SAMPLES = 16;

// Broadcast dispensa cadastrar o MAC da tela. Para envio direto, troque pelo
// MAC impresso no monitor serial do receptor, por exemplo:
// uint8_t receiverMac[] = {0x24, 0x6F, 0x28, 0xAA, 0xBB, 0xCC};
uint8_t receiverMac[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

bool espNowReady = false;

float clampPressure(float pressure) {
  return constrain(pressure, PRESSURE_MIN_PSI, PRESSURE_MAX_PSI);
}

float voltageToPressure(float voltage) {
  const float spanVoltage = SENSOR_MAX_VOLTAGE - SENSOR_MIN_VOLTAGE;
  if (spanVoltage <= 0.0f) return 0.0f;

  const float normalized = (voltage - SENSOR_MIN_VOLTAGE) / spanVoltage;
  return clampPressure(PRESSURE_MIN_PSI +
                       normalized * (PRESSURE_MAX_PSI - PRESSURE_MIN_PSI));
}

float readPressurePsi() {
  uint32_t millivoltsSum = 0;
  uint32_t rawSum = 0;

  for (uint8_t i = 0; i < ADC_SAMPLES; ++i) {
    rawSum += analogRead(PRESSURE_ADC_PIN);
    millivoltsSum += analogReadMilliVolts(PRESSURE_ADC_PIN);
    delay(2);
  }

  const float raw = static_cast<float>(rawSum) / ADC_SAMPLES;
  const float voltage =
      static_cast<float>(millivoltsSum) / ADC_SAMPLES / 1000.0f;
  const float pressure = voltageToPressure(voltage);

  Serial.printf("ADC GPIO%u: raw=%.0f | %.4f V | %.1f psi\n",
                PRESSURE_ADC_PIN, raw, voltage, pressure);
  return pressure;
}

void onDataSent(const uint8_t* macAddress, esp_now_send_status_t status) {
  Serial.print("ESP-NOW envio: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "ok" : "falhou");
}

bool startEspNow() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);

  Serial.print("MAC do transmissor: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ERRO ao iniciar ESP-NOW.");
    return false;
  }

  esp_now_register_send_cb(onDataSent);

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, receiverMac, sizeof(receiverMac));
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("ERRO ao cadastrar receptor ESP-NOW.");
    return false;
  }

  return true;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);

  Serial.println("Transmissor de pressao ISM iniciado.");

  analogReadResolution(12);
  analogSetPinAttenuation(PRESSURE_ADC_PIN, ADC_11db);
  pinMode(PRESSURE_ADC_PIN, INPUT);
  Serial.printf("Leitura direta no ADC habilitada no GPIO%u.\n",
                PRESSURE_ADC_PIN);
  Serial.println(
      "Shunt 149,8 ohms: 0,5992 V = 0 psi | 2,996 V = 3000 psi.");

  espNowReady = startEspNow();
  if (espNowReady) {
    Serial.println("ESP-NOW pronto. Enviando pressao...");
  }
}

void loop() {
  static uint32_t lastSend = 0;

  if (!espNowReady || millis() - lastSend < SEND_INTERVAL_MS) {
    delay(10);
    return;
  }

  lastSend = millis();

  float pressurePsi = readPressurePsi();
  const esp_err_t result =
      esp_now_send(receiverMac,
                   reinterpret_cast<const uint8_t*>(&pressurePsi),
                   sizeof(pressurePsi));

  if (result != ESP_OK) {
    Serial.printf("ERRO esp_now_send: %d\n", result);
  }
}
