#include <Arduino.h>
#include <math.h>

#include "HardwareConfig.h"
#include "Sensors.h"
#include "LegacyPacket.h"
#include "Radio.h"
#include "Storage.h"
#include "Clock.h"
#include "Commands.h"

uint32_t lastSampleMs = 0;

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
  commands::poll();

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

  const unsigned long measuredAt = buoyClock::now();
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
