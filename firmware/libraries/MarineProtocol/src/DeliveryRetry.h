#pragma once
#include "OfflineQueue.h"
#include "SecurePacket.h"
#include "ControlPayload.h"

namespace marineDelivery {
constexpr uint32_t initialWaitMs = 2000;
constexpr uint32_t maxJitterMs = 500;
constexpr uint32_t cooldownMs = 30000;
constexpr unsigned maxAttempts = 4;
inline bool elapsed(uint32_t now, uint32_t since, uint32_t duration) { return uint32_t(now - since) >= duration; }
inline uint32_t waitMs(unsigned attempt, uint32_t entropy) {
  const unsigned shift = attempt == 0 ? 0 : (attempt > maxAttempts ? maxAttempts - 1 : attempt - 1);
  return (initialWaitMs << shift) + entropy % (maxJitterMs + 1);
}
inline bool frameSequence(const uint8_t* wire, size_t n, uint64_t& seq) {
  uint8_t raw[marinePacket::maxRawSize]; size_t length = 0;
  marinePacket::Header h = {};
  if (!marineCobs::decode(wire, n, raw, sizeof(raw), length) ||
      !marinePacket::parseEnvelope(raw, length, h) || !marineControl::validSequence(h.sequence)) return false;
  seq = h.sequence; return true;
}
enum class Poll { Idle, Waiting, Send, CoolingDown, Error };
// Single outstanding FIFO item. A Send result counts an attempt even if UART
// send fails. On timeout after four attempts retain the queued measurement and
// repackage with a fresh sequence after cooldown. Retries reuse exact bytes.
class Delivery {
public:
  Delivery() = default;
  Delivery(const Delivery&) = delete;
  Delivery& operator=(const Delivery&) = delete;
  Poll poll(uint32_t now, uint32_t entropy, marineQueue::OfflineQueue& queue,
            marineCounter::SequenceAllocator& counter, const marineSecure::Route& route,
            const marineCrypto::Key& key) {
    if (!queue.ready() || !counter.ready()) return Poll::Error;
    if (cooling_) {
      if (!elapsed(now, since_, cooldownMs)) return Poll::CoolingDown;
      cooling_ = false;
    }
    if (!active_) {
      if (!queue.pending()) return Poll::Idle;
      marinePayload::Measurement m = {};
      uint8_t payload[marinePayload::size];
      if (!queue.peek(m) || !marinePayload::encode(m, payload, sizeof(payload)) ||
          !marineSecure::sealFrame(counter, route, key, marinePacket::PacketType::Data,
                                  payload, sizeof(payload), wire_, sizeof(wire_), length_) ||
          !frameSequence(wire_, length_, sequence_)) return Poll::Error;
      route_ = route; id_ = m.measurementId; active_ = true; attempts_ = 0;
    }
    if (attempts_ && !elapsed(now, since_, wait_)) return Poll::Waiting;
    if (attempts_ >= maxAttempts) {
      active_ = false; cooling_ = true; since_ = now; length_ = 0;
      return Poll::CoolingDown;
    }
    ++attempts_; since_ = now; wait_ = waitMs(attempts_, entropy);
    return Poll::Send;
  }
  const uint8_t* data() const { return active_ ? wire_ : nullptr; }
  size_t length() const { return active_ ? length_ : 0; }
  uint64_t sequence() const { return active_ ? sequence_ : 0; }
  // ACK must come from the expected reverse route, using its own trusted
  // directional key. Pop only after the delivery tombstone is durable.
  bool receiveAck(marineQueue::OfflineQueue& queue, const marineSecure::Route& incoming,
      const marineCrypto::Key& key, const uint8_t* raw, size_t length) {
    if (!active_ || incoming.networkId != route_.networkId || incoming.sourceId != route_.destinationId ||
        incoming.destinationId != route_.sourceId) return false;
    uint8_t payload[marineControl::ackSize]; size_t n = 0;
    marinePacket::Header h = {}; marineControl::Ack ack = {};
    if (!marineSecure::openEnvelope(incoming, key, raw, length, h, payload, sizeof(payload), n) ||
        h.type != marinePacket::PacketType::Ack || !marineControl::decodeAck(payload, n, ack) ||
        ack.sequence != sequence_ || ack.measurementId != id_ || !queue.acknowledge(id_)) return false;
    active_ = false; cooling_ = false; length_ = 0; return true;
  }
private:
  uint8_t wire_[marinePacket::maxWireSize] = {};
  size_t length_ = 0;
  marineSecure::Route route_ = {};
  uint64_t sequence_ = 0;
  uint32_t id_ = 0, since_ = 0, wait_ = 0;
  unsigned attempts_ = 0;
  bool active_ = false, cooling_ = false;
};
}
