#pragma once
#include "MeasurementAllocator.h"
#include "TimeSync.h"
#include "StreamParser.h"

namespace marineApp {
enum class TxResult { Idle, Sent, SendFailed, StorageError };
enum class RxResult { Pending, Rejected, Accepted, SendFailed, StorageError, Ignored };
// Configuration and allocator references must outlive service. All operations
// serialized; caller owns actual radio readiness, scheduling and clock source.
class BuoyService {
public:
  BuoyService(marineQueue::OfflineQueue& queue, marineCounter::MeasurementAllocator& ids,
      marineCounter::SequenceAllocator& seq, const marineSecure::Route& outgoing,
      const marineCrypto::Key& txKey, const marineSecure::Route& incoming,
      const marineCrypto::Key& rxKey)
      : queue_(queue), ids_(ids), seq_(seq), out_(outgoing), in_(incoming), txKey_(txKey), rxKey_(rxKey) {}
  BuoyService(const BuoyService&) = delete;
  BuoyService& operator=(const BuoyService&) = delete;
  bool ready() const { return queue_.ready() && seq_.ready() && marineGateway::reverseRoute(out_, in_); }
  // A new sample receives a durable unique ID; an old queued sample never
  // receives a replacement measurement ID. Failed enqueue may leave ID gaps.
  bool enqueueSample(marinePayload::Measurement sample) {
    if (!ready() || !ids_.ready()) return false;
    sample.measurementId = 1; // validate all non-ID fields before allocation
    if (!marinePayload::validMeasurement(sample) || !ids_.take(sample.measurementId)) return false;
    return queue_.enqueue(sample);
  }
  // Invoke only when the physical radio can accept one transmission. Send
  // callback returns true only when all bytes were handed to the UART.
  template<class Send>
  TxResult poll(uint32_t now, uint32_t entropy, Send send) {
    if (!ready()) return TxResult::StorageError;
    if (time_.due(now)) {
      uint8_t wire[marinePacket::maxWireSize]; size_t n = 0;
      if (!time_.request(now, seq_, out_, txKey_, wire, sizeof(wire), n)) return TxResult::StorageError;
      return send(wire, n) ? TxResult::Sent : TxResult::SendFailed;
    }
    const auto p = delivery_.poll(now, entropy, queue_, seq_, out_, txKey_);
    if (p == marineDelivery::Poll::Error) return TxResult::StorageError;
    if (p != marineDelivery::Poll::Send) return TxResult::Idle;
    return send(delivery_.data(), delivery_.length()) ? TxResult::Sent : TxResult::SendFailed;
  }
  template<class SetClock>
  RxResult push(uint8_t byte, uint32_t now, SetClock setClock) {
    const auto r = parser_.push(byte);
    if (r == marineTransport::Result::Pending) return RxResult::Pending;
    if (r != marineTransport::Result::Frame) return RxResult::Rejected;
    if (!ready()) return RxResult::StorageError;
    // Header type is untrusted dispatch only; both handlers authenticate.
    if (parser_.header().type == marinePacket::PacketType::Ack) {
      if (delivery_.receiveAck(queue_, in_, rxKey_, parser_.data(), parser_.length())) return RxResult::Accepted;
      return queue_.ready() ? RxResult::Rejected : RxResult::StorageError;
    }
    if (parser_.header().type == marinePacket::PacketType::TimeResponse)
      return time_.receive(now, in_, rxKey_, parser_.data(), parser_.length(), setClock) ? RxResult::Accepted : RxResult::Rejected;
    return RxResult::Ignored;
  }
  void abortPartial() { parser_.abortPartial(); }
private:
  marineQueue::OfflineQueue& queue_;
  marineCounter::MeasurementAllocator& ids_;
  marineCounter::SequenceAllocator& seq_;
  const marineSecure::Route out_, in_;
  const marineCrypto::Key& txKey_;
  const marineCrypto::Key& rxKey_;
  marineDelivery::Delivery delivery_;
  marineTime::Client time_;
  marineTransport::StreamParser parser_;
};
}
