#include <Arduino.h>
#include <math.h>
#include <stdlib.h>
#include <sys/time.h>
#include <time.h>

#include "HardwareConfig.h"
#include "Sensors.h"
#include "LegacyPacket.h"
#include "Radio.h"
#include "Storage.h"

uint32_t lastSampleMs = 0;
bool clockReady = false;

void handleSerialCommand() {
  if (!Serial.available()) {
    return;
  }

  String command = Serial.readStringUntil('\n');
  command.trim();

  if (command == "DUMP") {
    storage::dump(Serial);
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
  radio::begin();

  sensors::begin();

  if (!storage::begin()) {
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

  float temperatureC;

  if (!sensors::readTemperatureC(temperatureC)) {
    Serial.println("DS18B20 okunamadi. Bu olcum gonderilmedi.");
    return;
  }

  const unsigned long measuredAt =
      clockReady ? static_cast<unsigned long>(time(nullptr)) : 0UL;
  const long temperatureCentiC = lroundf(temperatureC * 100.0f);
  const int waterLevelAdc = sensors::readWaterLevelAdc();
  const unsigned long phMv = sensors::readPhMillivolts();
  const unsigned long turbidityMv = sensors::readTurbidityMillivolts();

  char packet[96];
  const int length = packets::formatMeasurement(
      packet, sizeof(packet),
      measuredAt, temperatureCentiC, waterLevelAdc, phMv, turbidityMv);

  if (length <= 0 || static_cast<size_t>(length) >= sizeof(packet)) {
    Serial.println("Paket olusturulamadi.");
    return;
  }

  const auto* bytes = reinterpret_cast<const uint8_t*>(packet);
  const size_t packetSize = static_cast<size_t>(length);

  if (storage::ready() && !storage::append(bytes, packetSize)) {
    Serial.println("LittleFS yazma hatasi. LoRa testi kayitsiz devam edecek.");
  }

  radio::send(bytes, packetSize);
  Serial.print("TX: ");
  Serial.write(bytes, packetSize);
}
