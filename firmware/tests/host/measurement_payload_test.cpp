#include "MeasurementPayload.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

int main() {
  using namespace marinePayload;

  Measurement m = {
    0x01020304, 0x11223344, 1,
    {0,1,2,3}, -250, 4095, 3957, 2921
  };

  const uint8_t expected[] = {
    1,2,3,4, 0x11,0x22,0x33,0x44, 1,1,
    0,0xFF,0x06, 1,0x0F,0xFF,
    2,0x0F,0x75, 3,0x0B,0x69, 0
  };

  uint8_t data[size] = {};

  assert(sizeof(expected) == size);
  assert(encode(m, data, sizeof(data)));
  assert(memcmp(data, expected, size) == 0);

  Measurement decoded = {};

  assert(decode(data, size, decoded));
  assert(decoded.timestamp == m.timestamp);
  assert(decoded.measurementId == m.measurementId);
  assert(decoded.timeStatus == m.timeStatus);
  assert(memcmp(decoded.status, m.status, 4) == 0);
  assert(decoded.temperatureCentiC == -250);
  assert(decoded.waterLevelAdc == 4095);
  assert(decoded.phMv == 3957);
  assert(decoded.turbidityMv == 2921);

  assert(!encode(m, data, size - 1));
  assert(!encode(m, nullptr, size));
  assert(!decode(data, size - 1, decoded));
  assert(!decode(data, size + 1, decoded));
  assert(!decode(nullptr, size, decoded));

  data[8] = 2;
  assert(!decode(data, size, decoded));

  data[8] = profileId;
  data[22] = 1;
  assert(!decode(data, size, decoded));

  m.timestamp = 0;
  m.measurementId = UINT32_MAX;
  m.temperatureCentiC = INT16_MIN;

  assert(encode(m, data, size));
  assert(decode(data, size, decoded));
  assert(decoded.timestamp == 0);
  assert(decoded.measurementId == UINT32_MAX);
  assert(decoded.temperatureCentiC == INT16_MIN);

  puts("Measurement payload tests: PASS");
}
