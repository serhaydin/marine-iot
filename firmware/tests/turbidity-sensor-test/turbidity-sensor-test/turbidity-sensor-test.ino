#include <Arduino.h>

constexpr int turbidityPin = 32;
constexpr int sampleCount = 16;

void setup() {
  Serial.begin(115200);
  analogSetPinAttenuation(turbidityPin, ADC_11db);
}

void loop() {
  uint32_t totalMv = 0;

  for (int i = 0; i < sampleCount; ++i) {
    totalMv += analogReadMilliVolts(turbidityPin);
    delay(5);
  }

  const float gpioMv = totalMv / static_cast<float>(sampleCount);
  const float sensorMv = gpioMv * 2.0f;  // Iki esit direncli bolucu

  Serial.printf("GPIO32: %.0f mV | Sensor cikisi: ~%.0f mV\n",
                gpioMv, sensorMv);

  delay(1000);
}