const int tdsPin = 35;

void setup() {
  Serial.begin(115200);
  analogSetPinAttenuation(tdsPin, ADC_11db);
}

void loop() {
  int raw = analogRead(tdsPin);
  uint32_t mv = analogReadMilliVolts(tdsPin);
  Serial.printf("raw=%d  mV=%lu\n", raw, (unsigned long)mv);
  delay(500);
}