#pragma once

#include <stdint.h>

namespace sensors {

void begin();

bool readTemperatureC(float& value);

int readWaterLevelAdc();

uint32_t readPhMillivolts();

uint32_t readTurbidityMillivolts();

}
