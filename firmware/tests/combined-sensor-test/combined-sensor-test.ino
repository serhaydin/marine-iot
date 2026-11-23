#include <DHT.h>

const int waterSensorPin = 34;
const int dhtPin = 27;
const unsigned long waterIntervalMs = 500;
const unsigned long dhtIntervalMs = 2000;

DHT dht(dhtPin, DHT11);
unsigned long lastWaterReadMs = 0;
unsigned long lastDhtReadMs = 0;

void setup() {
  Serial.begin(115200);
  dht.begin();
}

void loop() {
  const unsigned long now = millis();

  if (now - lastWaterReadMs >= waterIntervalMs) {
    lastWaterReadMs = now;
    Serial.printf("Water ADC: %d\n", analogRead(waterSensorPin));
  }

  if (now - lastDhtReadMs >= dhtIntervalMs) {
    lastDhtReadMs = now;
    const float humidity = dht.readHumidity();
    const float temperature = dht.readTemperature();

    if (isnan(humidity) || isnan(temperature)) {
      Serial.println("DHT11 read failed");
    } else {
      Serial.printf("Temperature: %.1f C | Humidity: %.1f %%RH\n",
                    temperature, humidity);
    }
  }
}
