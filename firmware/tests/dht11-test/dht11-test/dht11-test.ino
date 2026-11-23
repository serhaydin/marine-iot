#include <DHT.h>

const int dhtPin = 27;
DHT dht(dhtPin, DHT11);

void setup() {
  Serial.begin(115200);
  dht.begin();
}

void loop() {
  delay(2000);

  const float humidity = dht.readHumidity();
  const float temperature = dht.readTemperature();

  if (isnan(humidity) || isnan(temperature)) {
    Serial.println("DHT11 read failed");
    return;
  }

  Serial.printf("Temperature: %.1f C | Humidity: %.1f %%RH\n",
                temperature, humidity);
}