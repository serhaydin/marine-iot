const int waterSensorPin = 34;

void setup() {
  Serial.begin(115200);
}

void loop() {
  int rawValue = analogRead(waterSensorPin);
  Serial.println(rawValue);
  delay(500);
}