#include <Arduino.h>

constexpr int phPin = 33;
constexpr int sampleCount = 16;

void setup() {
  Serial.begin(115200);
  analogSetPinAttenuation(phPin, ADC_11db);
}

void loop() {
  uint32_t totalMv = 0;

  for (int i = 0; i < sampleCount; ++i) {
    totalMv += analogReadMilliVolts(phPin);
    delay(5);
  }

  const float gpioMv = totalMv / static_cast<float>(sampleCount);
  const float phOutputMv = gpioMv * 2.0f;  // Iki esit 4,7 kOhm direnc

  Serial.printf("GPIO33: %.0f mV | pH karti Po: ~%.0f mV\n",
                gpioMv, phOutputMv);
  delay(1000);
}