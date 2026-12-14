#pragma once

#include <stdint.h>

namespace buoyClock {

bool isValidEpoch(uint64_t epoch);

bool setEpoch(uint64_t epoch);

bool ready();

unsigned long now();

}
