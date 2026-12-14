#include "MeasurementQuality.h"
#include <assert.h>
#include <stdio.h>

int main() {
  using namespace marinePayload;

  Measurement m = {};
  m.timestamp = 1800000000UL;
  m.measurementId = 42;
  m.timeStatus = 1;

  setSensorRecords(m, 24.69f, 0, 3957, 2921);

  assert(m.temperatureCentiC == 2469);
  assert(m.status[Temperature] == Valid);
  assert(m.waterLevelAdc == 0 && m.status[WaterLevel] == Valid);
  assert(m.phMv == 3957 && m.status[Ph] == NotCalibrated);
  assert(m.turbidityMv == 2921 &&
         m.status[Turbidity] == NotCalibrated);

  setSensorRecords(m, -127.0f, 1234, 3957, 2921);

  assert(m.status[Temperature] == Disconnected &&
         m.temperatureCentiC == 0);
  assert(m.waterLevelAdc == 1234 &&
         m.phMv == 3957 && m.turbidityMv == 2921);
  assert(m.timestamp == 1800000000UL &&
         m.measurementId == 42 && m.timeStatus == 1);

  uint8_t bytes[size] = {};
  Measurement decoded = {};

  assert(encode(m, bytes, sizeof(bytes)));
  assert(decode(bytes, sizeof(bytes), decoded));
  assert(decoded.status[Temperature] == Disconnected);
  assert(decoded.temperatureCentiC == 0 &&
         decoded.waterLevelAdc == 1234);
  assert(decoded.phMv == 3957 && decoded.turbidityMv == 2921);

  setSensorRecords(m, NAN, -1, 65536UL, 0);

  assert(m.status[Temperature] == InvalidReading &&
         m.temperatureCentiC == 0);
  assert(m.status[WaterLevel] == OutOfRange &&
         m.waterLevelAdc == 0);
  assert(m.status[Ph] == OutOfRange && m.phMv == 0);
  assert(m.status[Turbidity] == NotCalibrated &&
         m.turbidityMv == 0);

  setTemperature(m, INFINITY);
  assert(m.status[Temperature] == InvalidReading);

  setTemperature(m, -55.0f);
  assert(m.status[Temperature] == Valid &&
         m.temperatureCentiC == -5500);

  setTemperature(m, 125.0f);
  assert(m.status[Temperature] == Valid &&
         m.temperatureCentiC == 12500);

  setTemperature(m, 126.0f);
  assert(m.status[Temperature] == OutOfRange &&
         m.temperatureCentiC == 0);

  setTemperature(m, -2.5f);
  assert(m.status[Temperature] == Valid &&
         m.temperatureCentiC == -250);

  setWaterLevel(m, 4095);
  assert(m.status[WaterLevel] == Valid &&
         m.waterLevelAdc == 4095);

  setWaterLevel(m, 4096);
  assert(m.status[WaterLevel] == OutOfRange &&
         m.waterLevelAdc == 0);

  puts("Measurement quality tests: PASS");
}
