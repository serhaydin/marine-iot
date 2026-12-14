#pragma once

#include <stddef.h>

namespace packets {

int formatMeasurement(char* buffer, size_t capacity,
                      unsigned long measuredAt, long temperatureCentiC,
                      int waterLevelAdc, unsigned long phMv,
                      unsigned long turbidityMv);

}
