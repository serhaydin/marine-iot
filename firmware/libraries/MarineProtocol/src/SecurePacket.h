#pragma once
#include "AsconAead.h"
#include "PacketContext.h"
#include "Cobs.h"
#include "SequenceAllocator.h"
#include "MeasurementPayload.h"

namespace marineSecure {

// Callers must provision the correct directional key and use one durable
// outgoing allocator per node. Serialize calls. No replay policy here.
struct Route {
  uint32_t networkId;
  uint16_t sourceId;
  uint16_t destinationId;
  uint8_t keyId;
};

inline bool validPayloadLength(marinePacket::PacketType type, size_t length) {
  return marinePacket::validType(type) && length <= marinePacket::maxPayloadSize &&
         (type != marinePacket::PacketType::Data || length == marinePayload::size);
}

// Returns one complete COBS-delimited frame. Each attempted encryption uses
// a fresh reserved sequence; failed encryptions never return it to the pool.
// Retries must send the original frame, not call sealFrame again.
// Caller owns key/route matching and packet-specific semantic validation.
// Output and written must not overlap each other, key, route or allocator.
inline bool sealFrame(marineCounter::SequenceAllocator& counter,
                      const Route& route, const marineCrypto::Key& key,
                      marinePacket::PacketType type,
                      const uint8_t* plaintext, size_t length,
                      uint8_t* wire, size_t capacity, size_t& written) {
  written = 0;
  if (!validPayloadLength(type, length) || (!plaintext && length) || !wire ||
      capacity < marinePacket::headerSize + length + marinePacket::tagSize + 2)
    return false;
  uint64_t sequence = 0;
  if (!counter.take(sequence)) return false;
  const marinePacket::Header h = {type, route.sourceId, route.destinationId,
      route.keyId, sequence, static_cast<uint8_t>(length)};
  uint8_t raw[marinePacket::maxRawSize] = {};
  marineContext::Nonce nonce = {};
  marineContext::Aad aad = {};
  size_t combinedLength = 0;
  if (!marinePacket::encodeHeader(h, raw, sizeof(raw)) ||
      !marineContext::build(route.networkId, raw, marinePacket::headerSize, nonce, aad) ||
      !marineCrypto::seal(key, nonce, aad, sizeof(aad), plaintext, length,
          raw + marinePacket::headerSize, sizeof(raw) - marinePacket::headerSize,
          combinedLength)) return false;
  return marineCobs::encode(raw, marinePacket::headerSize + combinedLength,
                           wire, capacity, written);
}

// Input is the raw envelope from StreamParser, not COBS bytes. Expected route
// is provisioned locally (or resolved via a trusted key table), not copied
// blindly from an untrusted header. Header and plaintext stay unchanged on
// failure; written becomes zero. Success is authentication, NOT freshness.
// Output header and written must not alias any other argument or each other.
inline bool openEnvelope(const Route& expected, const marineCrypto::Key& key,
                         const uint8_t* raw, size_t rawLength,
                         marinePacket::Header& authenticatedHeader,
                         uint8_t* plaintext, size_t capacity, size_t& written) {
  written = 0;
  marinePacket::Header h = {};
  if (!marinePacket::parseEnvelope(raw, rawLength, h) ||
      h.sourceId != expected.sourceId || h.destinationId != expected.destinationId ||
      h.keyId != expected.keyId || h.sequence == 0 || h.sequence == UINT64_MAX ||
      !validPayloadLength(h.type, h.payloadLength)) return false;
  marineContext::Nonce nonce = {};
  marineContext::Aad aad = {};
  if (!marineContext::build(expected.networkId, raw, marinePacket::headerSize, nonce, aad) ||
      !marineCrypto::open(key, nonce, aad, sizeof(aad), raw + marinePacket::headerSize,
          rawLength - marinePacket::headerSize, plaintext, capacity, written)) return false;
  authenticatedHeader = h;
  return true;
}

}
