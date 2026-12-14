#include <Arduino.h>

unsigned long lastCheck = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("ESP32 START OK");

  Serial2.begin(9600, SERIAL_8N1, 16, 17);
  Serial.println("UART2 START OK");
}

void loop() {
  if (millis() - lastCheck >= 2000) {
    lastCheck = millis();
    Serial.println("Gateway running...");
  }

  while (Serial2.available() > 0) {
    Serial.write(Serial2.read());
  }
}
