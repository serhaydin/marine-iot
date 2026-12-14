#pragma once

#include <stddef.h>
#include <stdint.h>

namespace radio {

void begin();

size_t send(const uint8_t* data, size_t length);

}
