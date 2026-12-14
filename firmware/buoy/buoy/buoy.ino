#include <Arduino.h>
#include <LittleFS.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <math.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "HardwareConfig.h"
constexpr char logPath[] = "/buoy-packets.log";

OneWire oneWire(hw::waterTemperaturePin);
DallasTemperature temperatureSensor(&oneWire);

uint32_t lastSampleMs = 0;
bool clockReady = false;
bool loggingReady = false;

uint32_t readModuleMillivolts(int pin) {
  constexpr uint32_t sampleCount = 16;
  uint32_t totalMv = 0;

  for (uint32_t i = 0; i < sampleCount; ++i) {
    totalMv += analogReadMilliVolts(pin);
    delay(5);
  }

  // Iki esit direncli bolucu: modul cikisi, GPIO geriliminin iki kati.
  return (2 * totalMv + sampleCount / 2) / sampleCount;
}

void handleSerialCommand() {
  if (!Serial.available()) {
    return;
  }

  String command = Serial.readStringUntil('\n');
  command.trim();

  if (command == "DUMP") {
    if (!loggingReady) {
      Serial.println("LittleFS logu kullanilamiyor.");
      return;
    }

    File file = LittleFS.open(logPath, FILE_READ);
    if (!file) {
      Serial.println("Henuz paket kaydi yok.");
      return;
    }

    uint8_t buffer[128];
    size_t bytesRead;
    while ((bytesRead = file.read(buffer, sizeof(buffer))) > 0) {
      Serial.write(buffer, bytesRead);
    }
    file.close();
    return;
  }

  if (command.startsWith("TIME ")) {
    const char* value = command.c_str() + 5;
    char* end = nullptr;
    const unsigned long long epoch = strtoull(value, &end, 10);

    if (*value < '0' || *value > '9' || *end != '\0' ||
        epoch < 1704067200ULL || epoch > UINT32_MAX) {
      Serial.println("Kullanim: TIME <Unix saniyesi>");
      return;
    }

    timeval now = {};
    now.tv_sec = static_cast<time_t>(epoch);
    clockReady = settimeofday(&now, nullptr) == 0;
    Serial.println(clockReady ? "Saat ayarlandi." : "Saat ayarlanamadi.");
  }
}

void setup() {
  Serial.begin(hw::usbBaud);
  Serial.setTimeout(100);

  // E220: GPIO16 RX, GPIO17 TX, 9600 baud, 8N1.
  Serial2.begin(hw::radioBaud, SERIAL_8N1, hw::radioRxPin, hw::radioTxPin);

  analogSetPinAttenuation(hw::waterLevelPin, ADC_11db);
  analogSetPinAttenuation(hw::phPin, ADC_11db);
  analogSetPinAttenuation(hw::turbidityPin, ADC_11db);

  temperatureSensor.begin();
  temperatureSensor.setWaitForConversion(false);
  temperatureSensor.requestTemperatures();

  loggingReady = LittleFS.begin(false);
  if (!loggingReady) {
    Serial.println("LittleFS acilamadi. LoRa testi kayitsiz devam edecek.");
  }

  lastSampleMs = millis();
  Serial.println("Buoy hazir. Saat icin TIME <Unix saniyesi> gir.");
}

void loop() {
  handleSerialCommand();

  const uint32_t nowMs = millis();
  if (nowMs - lastSampleMs < hw::sampleIntervalMs) {
    return;
  }
  lastSampleMs = nowMs;

  const float temperatureC = temperatureSensor.getTempCByIndex(0);
  temperatureSensor.requestTemperatures();

  if (!isfinite(temperatureC) || temperatureC == DEVICE_DISCONNECTED_C) {
    Serial.println("DS18B20 okunamadi. Bu olcum gonderilmedi.");
    return;
  }

  const unsigned long measuredAt =
      clockReady ? static_cast<unsigned long>(time(nullptr)) : 0UL;
  const long temperatureCentiC = lroundf(temperatureC * 100.0f);
  const int waterLevelAdc = analogRead(hw::waterLevelPin);
  const unsigned long phMv = readModuleMillivolts(hw::phPin);
  const unsigned long turbidityMv = readModuleMillivolts(hw::turbidityPin);

  char packet[96];
  const int length = snprintf(
      packet, sizeof(packet),
      "%lu;4;0,1,%ld;1,2,%d;2,3,%lu;3,4,%lu\n",
      measuredAt, temperatureCentiC, waterLevelAdc, phMv, turbidityMv);

  if (length <= 0 || static_cast<size_t>(length) >= sizeof(packet)) {
    Serial.println("Paket olusturulamadi.");
    return;
  }

  const auto* bytes = reinterpret_cast<const uint8_t*>(packet);
  const size_t packetSize = static_cast<size_t>(length);

  if (loggingReady) {
    File file = LittleFS.open(logPath, FILE_APPEND);
    if (!file || file.write(bytes, packetSize) != packetSize) {
      loggingReady = false;
      Serial.println("LittleFS yazma hatasi. LoRa testi kayitsiz devam edecek.");
    }
    if (file) {
      file.close();
    }
  }

  Serial2.write(bytes, packetSize);
  Serial.print("TX: ");
  Serial.write(bytes, packetSize);
}
