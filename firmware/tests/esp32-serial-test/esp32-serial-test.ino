
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("Marine IoT - ESP32 Initial Test");
  Serial.println("ESP32 initialized successfully!");
}

void loop() {
  Serial.println("ESP32 is running...");
  delay(1000);
}
