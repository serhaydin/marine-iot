#include <OneWire.h>
#include <DallasTemperature.h>

constexpr int temperaturePin = 25;
OneWire oneWire(temperaturePin);
DallasTemperature sensor(&oneWire);

void setup() {
  Serial.begin(115200);
  sensor.begin();
  Serial.printf("Bulunan DS18B20 sayisi: %d\n", sensor.getDeviceCount());
}

void loop() {
  sensor.requestTemperatures();
  const float temperature = sensor.getTempCByIndex(0);

  if (temperature == DEVICE_DISCONNECTED_C) {
    Serial.println("Sensor okunamadi. DATA, 3V3, GND ve direnci kontrol et.");
  } else {
    Serial.printf("Su sicakligi: %.2f C\n", temperature);
  }

  delay(1000);
}