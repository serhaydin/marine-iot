#pragma once

#include <Arduino.h>

namespace storage {

bool begin();

bool ready();

bool append(const uint8_t* data, size_t length);

void dump(Print& output);

}
