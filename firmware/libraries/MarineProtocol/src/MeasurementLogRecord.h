#pragma once
#include <string.h>
#include "PacketHeader.h"
#include "MeasurementPayload.h"

namespace marineLog {

constexpr uint8_t version = 1;
constexpr size_t networkOffset = 3;
constexpr size_t headerOffset = networkOffset + 4;
constexpr size_t payloadOffset = headerOffset + marinePacket::headerSize;
constexpr size_t crcOffset = payloadOffset + marinePayload::size;
constexpr size_t recordSize = crcOffset + 4;
static_assert(recordSize == 49, "Review journal format version");

struct Record {
  uint32_t networkId;
  marinePacket::Header header;
  marinePayload::Measurement measurement;
};

// CRC-32/ISO-HDLC: reflected polynomial, initial and final XOR all ones.
// Detects accidental corruption only; not a cryptographic authenticator.
inline uint32_t crc32(const uint8_t* data, size_t length) {
  uint32_t crc = UINT32_MAX;
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (unsigned bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1u) ? UINT32_C(0xEDB88320) : 0u);
  }
  return crc ^ UINT32_MAX;
}

namespace detail {
inline void put32(uint8_t* p, uint32_t value) {
  for (size_t i = 0; i < 4; ++i)
    p[i] = static_cast<uint8_t>(value >> (24 - 8*i));
}
inline uint32_t get32(const uint8_t* p) {
  uint32_t value = 0;
  for (size_t i = 0; i < 4; ++i) value = (value << 8) | p[i];
  return value;
}
inline bool validRecord(const Record& r) {
  return r.header.type == marinePacket::PacketType::Data &&
         r.header.payloadLength == marinePayload::size &&
         r.header.sequence != 0 && r.header.sequence != UINT64_MAX &&
         r.measurement.measurementId != 0;
}
}

// Caller must authenticate and semantically validate DATA before logging.
// This codec does not prove authentication, enforce replay or deduplicate.
// Output must not overlap the input record. Failure leaves output unchanged.
inline bool encode(const Record& record, uint8_t* out, size_t capacity) {
  if (!out || capacity < recordSize || !detail::validRecord(record))
    return false;
  uint8_t bytes[recordSize] = {};
  bytes[0] = 0x4D; bytes[1] = 0x4C; bytes[2] = version;
  detail::put32(bytes + networkOffset, record.networkId);
  if (!marinePacket::encodeHeader(record.header, bytes + headerOffset,
                                   marinePacket::headerSize) ||
      !marinePayload::encode(record.measurement, bytes + payloadOffset,
                             marinePayload::size)) return false;
  detail::put32(bytes + crcOffset, crc32(bytes, crcOffset));
  memcpy(out, bytes, recordSize);
  return true;
}

// Accept one complete record. Failure leaves the destination unchanged.
// A valid CRC is not evidence of a trusted or authenticated record.
inline bool decode(const uint8_t* in, size_t length, Record& record) {
  if (!in || length != recordSize || in[0] != 0x4D || in[1] != 0x4C ||
      in[2] != version || detail::get32(in + crcOffset) != crc32(in, crcOffset))
    return false;
  Record result = {};
  result.networkId = detail::get32(in + networkOffset);
  if (!marinePacket::decodeHeader(in + headerOffset, marinePacket::headerSize,
                                  result.header) ||
      !marinePayload::decode(in + payloadOffset, marinePayload::size,
                             result.measurement) ||
      !detail::validRecord(result)) return false;
  record = result;
  return true;
}

}
