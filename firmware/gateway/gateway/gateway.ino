#include <Arduino.h>
#include "HardwareConfig.h"
#include "Radio.h"

unsigned long lastCheck = 0;

void setup() {
  Serial.begin(hw::usbBaud);
  delay(1000);

  Serial.println("ESP32 START OK");

  radio::begin();
  Serial.println("UART2 START OK");
}

void loop() {
  if (millis() - lastCheck >= hw::heartbeatIntervalMs) {
    lastCheck = millis();
    Serial.println("Gateway running...");
  }

  while (radio::available() > 0) {
    Serial.write(radio::readByte());
  }
}
