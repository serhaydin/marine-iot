#include <Arduino.h>

constexpr int loraRxPin = 16;  // E220 TXD -> ESP32 GPIO16
constexpr int loraTxPin = 17;  // ESP32 GPIO17 -> E220 RXD

void setup() {
  Serial.begin(115200);
  Serial2.begin(9600, SERIAL_8N1, loraRxPin, loraTxPin);
  Serial.println("LoRa testi hazir. Mesaj yazip Enter'a bas.");
}

void loop() {
  while (Serial.available() > 0) {
    Serial2.write(static_cast<uint8_t>(Serial.read()));
  }

  while (Serial2.available() > 0) {
    Serial.write(static_cast<uint8_t>(Serial2.read()));
  }
}