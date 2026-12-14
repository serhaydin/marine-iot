#pragma once
#include "MeasurementValidation.h"
#include "PacketHeader.h"

namespace marineControl {
constexpr size_t ackSize = 12;
constexpr size_t timeRequestSize = 0;
constexpr size_t timeResponseSize = 12;
struct Ack { uint64_t sequence; uint32_t measurementId; };
struct TimeResponse { uint64_t requestSequence; uint32_t epoch; };
inline bool validSequence(uint64_t n) { return n != 0 && n != UINT64_MAX; }
inline bool validLength(marinePacket::PacketType type, size_t length) {
  using marinePacket::PacketType;
  switch (type) {
    case PacketType::Data: return length == marinePayload::size;
    case PacketType::Ack: return length == ackSize;
    case PacketType::TimeRequest: return length == timeRequestSize;
    case PacketType::TimeResponse: return length == timeResponseSize;
    default: return false;
  }
}
inline void put64(uint8_t* p, uint64_t value) {
  for (size_t i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>(value >> (56 - 8*i));
}
inline uint64_t get64(const uint8_t* p) {
  uint64_t n = 0;
  for (size_t i = 0; i < 8; ++i) n = (n << 8) | p[i];
  return n;
}
inline bool encodeAck(const Ack& a, uint8_t* out, size_t n) {
  if (!out || n < ackSize || !validSequence(a.sequence) || !a.measurementId) return false;
  put64(out, a.sequence); marinePayload::detail::put32(out + 8, a.measurementId);
  return true;
}
inline bool decodeAck(const uint8_t* in, size_t n, Ack& a) {
  if (!in || n != ackSize) return false;
  const Ack v = {get64(in), marinePayload::detail::get32(in + 8)};
  if (!validSequence(v.sequence) || !v.measurementId) return false;
  a = v; return true;
}
inline bool encodeTimeResponse(const TimeResponse& a, uint8_t* out, size_t n) {
  if (!out || n < timeResponseSize || !validSequence(a.requestSequence) || !marinePayload::validEpoch(a.epoch)) return false;
  put64(out, a.requestSequence); marinePayload::detail::put32(out + 8, a.epoch);
  return true;
}
inline bool decodeTimeResponse(const uint8_t* in, size_t n, TimeResponse& a) {
  if (!in || n != timeResponseSize) return false;
  const TimeResponse v = {get64(in), marinePayload::detail::get32(in + 8)};
  if (!validSequence(v.requestSequence) || !marinePayload::validEpoch(v.epoch)) return false;
  a = v; return true;
}
}
