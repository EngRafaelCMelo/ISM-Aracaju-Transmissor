#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>

namespace {
// Ajuste estes valores conforme o seu transdutor e condicionamento de sinal.
constexpr float PRESSURE_MIN_BAR = 0.0f;
constexpr float PRESSURE_MAX_BAR = 100.0f;
constexpr float SHUNT_OHMS = 149.0f;
constexpr float SENSOR_FAULT_CURRENT_MA = 3.0f;
constexpr float SENSOR_MIN_CURRENT_MA = 4.0f;
constexpr float SENSOR_MAX_CURRENT_MA = 20.0f;
constexpr float FILTER_ALPHA = 0.20f;

// Transdutor 4-20 mA com resistor shunt medido em 149,0 ohms:
// 4 mA * 149,0 ohms = 0,596 V; 20 mA * 149,0 ohms = 2,980 V.
constexpr float SENSOR_MIN_VOLTAGE = 0.596f;
constexpr float SENSOR_MAX_VOLTAGE = 2.980f;

constexpr uint8_t PRESSURE_ADC_PIN = 34;
constexpr uint32_t SEND_INTERVAL_MS = 500;
constexpr uint8_t ADC_SAMPLES = 16;

// Broadcast dispensa cadastrar o MAC da tela. Para envio direto, troque pelo
// MAC impresso no monitor serial do receptor, por exemplo:
// uint8_t receiverMac[] = {0x24, 0x6F, 0x28, 0xAA, 0xBB, 0xCC};
uint8_t receiverMac[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

bool espNowReady = false;
float filteredCurrentMa = SENSOR_MIN_CURRENT_MA;
bool filterInitialized = false;

struct __attribute__((packed)) PressurePacket {
  float pressureBar;
  float currentMa;
  bool sensorOk;
};

float clampPressure(float pressure) {
  return constrain(pressure, PRESSURE_MIN_BAR, PRESSURE_MAX_BAR);
}

float currentToPressure(float currentMa) {
  const float normalized =
      (currentMa - SENSOR_MIN_CURRENT_MA) /
      (SENSOR_MAX_CURRENT_MA - SENSOR_MIN_CURRENT_MA);
  return clampPressure(PRESSURE_MIN_BAR +
                       normalized * (PRESSURE_MAX_BAR - PRESSURE_MIN_BAR));
}

PressurePacket readPressurePacket() {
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
  const float rawCurrentMa = voltage * 1000.0f / SHUNT_OHMS;
  const bool sensorOk = rawCurrentMa >= SENSOR_FAULT_CURRENT_MA;
  float currentMa = rawCurrentMa;

  if (sensorOk) {
    if (!filterInitialized) {
      filteredCurrentMa = rawCurrentMa;
      filterInitialized = true;
    } else {
      filteredCurrentMa +=
          FILTER_ALPHA * (rawCurrentMa - filteredCurrentMa);
    }
    currentMa = filteredCurrentMa;
  } else {
    // Nao atrasa o alarme e reinicia o filtro apos desconectar o sensor.
    filterInitialized = false;
  }

  const float pressure = currentToPressure(currentMa);

  Serial.printf("ADC GPIO%u: raw=%.0f | %.4f V | bruto=%.2f mA | "
                "filtrado=%.2f mA | %.1f bar | %s\n",
                PRESSURE_ADC_PIN, raw, voltage, rawCurrentMa, currentMa, pressure,
                sensorOk ? "sensor ok" : "FALHA NO TRANSDUTOR");
  Serial.printf("MEDICAO: %.1f bar%s\n", pressure,
                sensorOk ? "" : " | FALHA NO TRANSDUTOR");
  return {pressure, currentMa, sensorOk};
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
      "Shunt 149,0 ohms: 0,596 V = 0 bar | 2,980 V = 100 bar.");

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

  const PressurePacket packet = readPressurePacket();
  const esp_err_t result =
      esp_now_send(receiverMac,
                   reinterpret_cast<const uint8_t*>(&packet),
                   sizeof(packet));

  if (result != ESP_OK) {
    Serial.printf("ERRO esp_now_send: %d\n", result);
  }
}
