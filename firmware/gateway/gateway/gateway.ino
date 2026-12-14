#include <Arduino.h>
#include "HardwareConfig.h"

unsigned long lastCheck = 0;

void setup() {
  Serial.begin(hw::usbBaud);
  delay(1000);

  Serial.println("ESP32 START OK");

  Serial2.begin(hw::radioBaud, SERIAL_8N1, hw::radioRxPin, hw::radioTxPin);
  Serial.println("UART2 START OK");
}

void loop() {
  if (millis() - lastCheck >= hw::heartbeatIntervalMs) {
    lastCheck = millis();
    Serial.println("Gateway running...");
  }

  while (Serial2.available() > 0) {
    Serial.write(Serial2.read());
  }
}
