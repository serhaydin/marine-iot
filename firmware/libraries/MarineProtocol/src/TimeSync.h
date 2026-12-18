#pragma once
#include "ControlPayload.h"
#include "DeliveryRetry.h"
#include "GatewayReceiver.h"

namespace marineTime {
constexpr uint32_t requestTimeoutMs = 10000;
constexpr uint32_t retryIntervalMs = 30000;
constexpr uint32_t syncIntervalMs = 6u * 60u * 60u * 1000u;
// Time requests use an empty authenticated payload. The sequence of the
// request is echoed in the response. No request survives a reboot.
class Client {
public:
  Client() = default;
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;
  bool due(uint32_t now) {
    if (pending_ && marineDelivery::elapsed(now, sent_, requestTimeoutMs)) pending_ = false;
    if (pending_) return false;
    if (!attempted_) return true;
    return marineDelivery::elapsed(now, anchor_, synchronized_ ? syncIntervalMs : retryIntervalMs);
  }
  bool request(uint32_t now, marineCounter::SequenceAllocator& counter,
      const marineSecure::Route& route, const marineCrypto::Key& key,
      uint8_t* wire, size_t capacity, size_t& written) {
    written = 0;
    if (!due(now)) return false;
    attempted_ = true; synchronized_ = false; anchor_ = now;
    if (!marineSecure::sealFrame(counter, route, key, marinePacket::PacketType::TimeRequest,
        nullptr, 0, wire, capacity, written) || !marineDelivery::frameSequence(wire, written, sequence_)) {
      written = 0; return false;
    }
    route_ = route; sent_ = now; pending_ = true; return true;
  }
  // Callback returns true only if the local wall clock was actually set.
  // Gateway timestamp is transmit-time seconds; no RTT correction claimed.
  template<class SetClock>
  bool receive(uint32_t now, const marineSecure::Route& incoming, const marineCrypto::Key& key,
      const uint8_t* raw, size_t length, SetClock setClock) {
    if (!pending_ || marineDelivery::elapsed(now, sent_, requestTimeoutMs) ||
        !marineGateway::reverseRoute(route_, incoming)) return false;
    marinePacket::Header h = {}; uint8_t payload[marineControl::timeResponseSize]; size_t n = 0;
    marineControl::TimeResponse response = {};
    if (!marineSecure::openEnvelope(incoming, key, raw, length, h, payload, sizeof(payload), n) ||
        h.type != marinePacket::PacketType::TimeResponse ||
        !marineControl::decodeTimeResponse(payload, n, response) || response.requestSequence != sequence_) return false;
    pending_ = false; anchor_ = now;
    synchronized_ = setClock(response.epoch); return synchronized_;
  }
private:
  marineSecure::Route route_ = {};
  uint64_t sequence_ = 0;
  uint32_t sent_ = 0, anchor_ = 0;
  bool attempted_ = false, pending_ = false, synchronized_ = false;
};
// Gateway must pass a trusted local time. Authenticate the request before
// replying; stateless handling can answer a replayed request but cannot set
// trusted gateway state. Rate-limit requests in the gateway application.
inline bool respond(uint32_t epoch, marineCounter::SequenceAllocator& counter,
    const marineSecure::Route& incoming, const marineCrypto::Key& receiveKey,
    const marineSecure::Route& outgoing, const marineCrypto::Key& sendKey,
    const uint8_t* raw, size_t length, uint8_t* wire, size_t capacity, size_t& written) {
  written = 0;
  marinePacket::Header h = {}; size_t n = 0;
  uint8_t payload[marineControl::timeResponseSize];
  if (!marinePayload::validEpoch(epoch) || !marineGateway::reverseRoute(incoming, outgoing) ||
      !marineSecure::openEnvelope(incoming, receiveKey, raw, length, h, nullptr, 0, n) ||
      h.type != marinePacket::PacketType::TimeRequest || n != 0 ||
      !marineControl::encodeTimeResponse({h.sequence, epoch}, payload, sizeof(payload))) return false;
  return marineSecure::sealFrame(counter, outgoing, sendKey, marinePacket::PacketType::TimeResponse,
      payload, sizeof(payload), wire, capacity, written);
}
}
