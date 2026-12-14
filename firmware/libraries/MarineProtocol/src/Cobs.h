#pragma once
#include <stddef.h>
#include <stdint.h>
#include "PacketHeader.h"

namespace marineCobs {

// Bounded COBS: input and output buffers must not overlap.
// The encoded wire frame includes a trailing zero delimiter.
inline bool encode(const uint8_t* raw, size_t length, uint8_t* wire,
                   size_t capacity, size_t& written) {
  written = 0;
  if ((!raw && length != 0) || !wire ||
      length > marinePacket::maxRawSize || capacity < length + 2)
    return false;

  size_t codeIndex = 0;
  size_t pos = 1;
  uint8_t code = 1;

  for (size_t i = 0; i < length; ++i) {
    if (raw[i] == 0) {
      wire[codeIndex] = code;
      codeIndex = pos++;
      code = 1;
    } else {
      wire[pos++] = raw[i];
      ++code;
    }
  }

  wire[codeIndex] = code;
  wire[pos++] = 0;
  written = pos;
  return true;
}

// Accept exactly one complete wire frame, including its delimiter.
// On failure, written remains zero; discard any partial output.
inline bool decode(const uint8_t* wire, size_t length, uint8_t* raw,
                   size_t capacity, size_t& written) {
  written = 0;
  if (!wire || !raw || length < 2 ||
      length > marinePacket::maxWireSize || wire[length - 1] != 0 ||
      capacity < length - 2) return false;

  const size_t end = length - 1;
  size_t pos = 0;
  size_t out = 0;

  while (pos < end) {
    const uint8_t code = wire[pos++];
    if (code == 0 || code == 255 || size_t(code - 1) > end - pos)
      return false;

    for (size_t i = 1; i < code; ++i) {
      if (wire[pos] == 0) return false;
      raw[out++] = wire[pos++];
    }

    if (pos < end) raw[out++] = 0;
  }

  written = out;
  return true;
}

}
