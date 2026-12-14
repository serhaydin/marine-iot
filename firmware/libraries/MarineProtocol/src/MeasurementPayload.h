#pragma once
#include <stddef.h>
#include <stdint.h>

namespace marinePayload {

constexpr size_t size = 23;
constexpr uint8_t profileId = 1;

struct Measurement {
  uint32_t timestamp;
  uint32_t measurementId;
  uint8_t timeStatus;
  uint8_t status[4];
  int16_t temperatureCentiC;
  uint16_t waterLevelAdc;
  uint16_t phMv;
  uint16_t turbidityMv;
};

namespace detail {

inline void put16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v >> 8);
  p[1] = static_cast<uint8_t>(v);
}

inline uint16_t get16(const uint8_t* p) {
  return static_cast<uint16_t>((uint16_t(p[0]) << 8) | p[1]);
}

inline void put32(uint8_t* p, uint32_t v) {
  put16(p, static_cast<uint16_t>(v >> 16));
  put16(p + 2, static_cast<uint16_t>(v));
}

inline uint32_t get32(const uint8_t* p) {
  return (uint32_t(get16(p)) << 16) | get16(p + 2);
}

}

inline bool encode(const Measurement& m, uint8_t* out, size_t capacity) {
  if (!out || capacity < size) return false;

  detail::put32(out, m.timestamp);
  detail::put32(out + 4, m.measurementId);
  out[8] = profileId;
  out[9] = m.timeStatus;

  const uint16_t values[] = {
      static_cast<uint16_t>(m.temperatureCentiC),
      m.waterLevelAdc, m.phMv, m.turbidityMv
  };

  for (size_t i = 0; i < 4; ++i) {
    out[10 + 3*i] = m.status[i];
    detail::put16(out + 11 + 3*i, values[i]);
  }

  out[22] = 0;
  return true;
}

inline bool decode(const uint8_t* in, size_t length, Measurement& m) {
  if (!in || length != size || in[8] != profileId || in[22] != 0)
    return false;

  Measurement result = {};

  result.timestamp = detail::get32(in);
  result.measurementId = detail::get32(in + 4);
  result.timeStatus = in[9];

  for (size_t i = 0; i < 4; ++i)
    result.status[i] = in[10 + 3*i];

  const uint16_t raw = detail::get16(in + 11);

  result.temperatureCentiC = static_cast<int16_t>(
      raw <= 32767 ? int32_t(raw) : int32_t(raw) - 65536);

  result.waterLevelAdc = detail::get16(in + 14);
  result.phMv = detail::get16(in + 17);
  result.turbidityMv = detail::get16(in + 20);

  m = result;
  return true;
}

}
