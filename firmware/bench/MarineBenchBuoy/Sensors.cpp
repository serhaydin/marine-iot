#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <math.h>

#include "HardwareConfig.h"
#include "Sensors.h"

namespace {

OneWire oneWire(hw::waterTemperaturePin);
DallasTemperature temperatureSensor(&oneWire);

uint32_t readModuleMillivolts(int pin) {
  constexpr uint32_t sampleCount = 16;
  uint32_t totalMv = 0;

  for (uint32_t i = 0; i < sampleCount; ++i) {
    totalMv += analogReadMilliVolts(pin);
    delay(5);
  }

  // Iki esit direncli bolucu: modul cikisi, GPIO geriliminin iki kati.
  return (2 * totalMv + sampleCount / 2) / sampleCount;
}

}

namespace sensors {

void begin() {
  analogSetPinAttenuation(hw::waterLevelPin, ADC_11db);
  analogSetPinAttenuation(hw::phPin, ADC_11db);
  analogSetPinAttenuation(hw::turbidityPin, ADC_11db);

  temperatureSensor.begin();
  temperatureSensor.setWaitForConversion(false);
  temperatureSensor.requestTemperatures();
}

bool readTemperatureC(float& value) {
  value = temperatureSensor.getTempCByIndex(0);
  temperatureSensor.requestTemperatures();

  return isfinite(value) && value != DEVICE_DISCONNECTED_C;
}

int readWaterLevelAdc() {
  return analogRead(hw::waterLevelPin);
}

uint32_t readPhMillivolts() {
  return readModuleMillivolts(hw::phPin);
}

uint32_t readTurbidityMillivolts() {
  return readModuleMillivolts(hw::turbidityPin);
}

}
