#include <DHT.h>

const int waterSensorPin = 34;
const int dhtPin = 27;
const unsigned long waterIntervalMs = 500;
const unsigned long csvIntervalMs = 2000;

DHT dht(dhtPin, DHT11);

unsigned long lastWaterReadMs = 0;
unsigned long lastCsvRowMs = 0;
int waterAdc = 0;

void setup() {
  Serial.begin(115200);
  dht.begin();
  Serial.println("elapsed_ms,water_adc,temperature_c,humidity_pct");
}

void loop() {
  const unsigned long now = millis();

  if (now - lastWaterReadMs >= waterIntervalMs) {
    lastWaterReadMs = now;
    waterAdc = analogRead(waterSensorPin);
  }

  if (now - lastCsvRowMs >= csvIntervalMs) {
    lastCsvRowMs = now;

    const float humidity = dht.readHumidity();
    const float temperature = dht.readTemperature();

    if (isnan(temperature) || isnan(humidity)) {
      Serial.printf("%lu,%d,,\n", now, waterAdc);
    } else {
      Serial.printf("%lu,%d,%.1f,%.1f\n",
                    now, waterAdc, temperature, humidity);
    }
  }
}