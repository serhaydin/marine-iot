#pragma once
#include "SecurePacket.h"
#include "ReceptionLedger.h"
#include "ControlPayload.h"

namespace marineGateway {
inline bool reverseRoute(const marineSecure::Route& in, const marineSecure::Route& out) {
  return in.networkId == out.networkId && in.sourceId == out.destinationId &&
         in.destinationId == out.sourceId;
}
struct DataResult {
  marineReliability::Acceptance acceptance;
  marineControl::Ack ack;
  marineSecure::Route authenticatedRoute;
};
// The expected route and directional key are trusted local configuration.
// No ACK information is released for unauthenticated or rejected DATA.
inline DataResult receiveData(marineLog::Journal& journal, const marineSecure::Route& incoming,
    const marineCrypto::Key& key, const uint8_t* raw, size_t length) {
  using marineReliability::Acceptance;
  DataResult result = {Acceptance::Invalid, {0, 0}, {}};
  marinePacket::Header h = {};
  uint8_t payload[marinePayload::size]; size_t n = 0;
  if (!marineSecure::openEnvelope(incoming, key, raw, length, h, payload, sizeof(payload), n) ||
      h.type != marinePacket::PacketType::Data) return result;
  marineLog::Record record = {};
  record.networkId = incoming.networkId; record.header = h;
  if (!marinePayload::decode(payload, n, record.measurement)) return result;
  result.acceptance = marineReliability::accept(journal, record);
  if (marineReliability::shouldAck(result.acceptance)) {
    result.ack = {h.sequence, record.measurement.measurementId};
    result.authenticatedRoute = incoming;
  }
  return result;
}
inline bool sealAck(const DataResult& result, marineCounter::SequenceAllocator& seq,
    const marineSecure::Route& incoming, const marineSecure::Route& outgoing,
    const marineCrypto::Key& key, uint8_t* wire, size_t capacity, size_t& written) {
  written = 0;
  uint8_t payload[marineControl::ackSize];
  const auto& route = result.authenticatedRoute;
  return marineReliability::shouldAck(result.acceptance) && reverseRoute(incoming, outgoing) &&
      route.networkId == incoming.networkId && route.sourceId == incoming.sourceId &&
      route.destinationId == incoming.destinationId && route.keyId == incoming.keyId &&
      marineControl::encodeAck(result.ack, payload, sizeof(payload)) &&
      marineSecure::sealFrame(seq, outgoing, key, marinePacket::PacketType::Ack,
          payload, sizeof(payload), wire, capacity, written);
}
}
