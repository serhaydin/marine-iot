#pragma once
#include <stddef.h>
#include <stdint.h>

namespace marinePacket {

constexpr uint8_t version = 1;
constexpr size_t headerSize = 15;
constexpr size_t tagSize = 16;
constexpr size_t maxWireSize = 192;
constexpr size_t maxRawSize = maxWireSize - 2;
constexpr size_t maxPayloadSize = maxRawSize - headerSize - tagSize;

static_assert(maxRawSize < 254, "Revisit COBS overhead");
static_assert(maxPayloadSize <= UINT8_MAX, "Payload length overflow");

enum class PacketType : uint8_t {
  Data = 1,
  Ack = 2,
  TimeRequest = 3,
  TimeResponse = 4
};

struct Header {
  PacketType type;
  uint16_t sourceId;
  uint16_t destinationId;
  uint8_t keyId;
  uint64_t sequence;
  uint8_t payloadLength;
};

inline bool validType(PacketType type) {
  switch (type) {
    case PacketType::Data:
    case PacketType::Ack:
    case PacketType::TimeRequest:
    case PacketType::TimeResponse:
      return true;
    default:
      return false;
  }
}

inline bool encodeHeader(const Header& h, uint8_t* out, size_t capacity) {
  if (!out || capacity < headerSize || !validType(h.type) ||
      h.payloadLength > maxPayloadSize) return false;

  out[0] = static_cast<uint8_t>((version << 4) | static_cast<uint8_t>(h.type));
  out[1] = static_cast<uint8_t>(h.sourceId >> 8);
  out[2] = static_cast<uint8_t>(h.sourceId);
  out[3] = static_cast<uint8_t>(h.destinationId >> 8);
  out[4] = static_cast<uint8_t>(h.destinationId);
  out[5] = h.keyId;

  for (size_t i = 0; i < 8; ++i)
    out[6 + i] = static_cast<uint8_t>(h.sequence >> (56 - 8*i));

  out[14] = h.payloadLength;
  return true;
}

inline bool decodeHeader(const uint8_t* in, size_t length, Header& h) {
  if (!in || length < headerSize || (in[0] >> 4) != version) return false;

  Header result = {};
  result.type = static_cast<PacketType>(in[0] & 0x0F);
  result.payloadLength = in[14];
  if (!validType(result.type) || result.payloadLength > maxPayloadSize)
    return false;

  result.sourceId = static_cast<uint16_t>((uint16_t(in[1]) << 8) | in[2]);
  result.destinationId = static_cast<uint16_t>((uint16_t(in[3]) << 8) | in[4]);
  result.keyId = in[5];

  for (size_t i = 0; i < 8; ++i)
    result.sequence = (result.sequence << 8) | in[6 + i];

  h = result;
  return true;
}

// Structural validation only. Authentication is a separate step.
inline bool parseEnvelope(const uint8_t* in, size_t length, Header& h) {
  Header result = {};
  if (!decodeHeader(in, length, result)) return false;
  if (length != headerSize + result.payloadLength + tagSize) return false;
  h = result;
  return true;
}

}
