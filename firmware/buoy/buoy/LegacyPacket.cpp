#include "LegacyPacket.h"
#include <stdio.h>

namespace packets {

int formatMeasurement(char* buffer, size_t capacity,
                      unsigned long measuredAt, long temperatureCentiC,
                      int waterLevelAdc, unsigned long phMv,
                      unsigned long turbidityMv) {
  return snprintf(buffer, capacity,
                  "%lu;4;0,1,%ld;1,2,%d;2,3,%lu;3,4,%lu\n",
                  measuredAt, temperatureCentiC, waterLevelAdc, phMv, turbidityMv);
}

}
