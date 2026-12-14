#pragma once
#include "BuoyService.h"
#include "GatewayExport.h"

namespace marineApp {
// One trusted route pair per active buoy; no keys are embedded in the library.
struct Peer {
  marineSecure::Route incoming;
  marineSecure::Route outgoing;
  const marineCrypto::Key* receiveKey;
  const marineCrypto::Key* sendKey;
};
constexpr uint32_t timeReplyIntervalMs = 5000;
// N is a compile-time peer capacity. All peers must target one gateway and
// network, and have distinct source IDs. Key lifecycle is external.
template<size_t N>
class GatewayService {
  static_assert(N > 0, "At least one peer is required");
public:
  GatewayService(marineLog::Journal& journal, marineCounter::SequenceAllocator& seq,
      const Peer (&peers)[N]) : journal_(journal), seq_(seq) {
    configured_ = true;
    for (size_t i = 0; i < N; ++i) {
      peers_[i] = peers[i];
      const Peer& p = peers_[i];
      if (!p.receiveKey || !p.sendKey || !marineGateway::reverseRoute(p.incoming, p.outgoing) ||
          p.incoming.sourceId == p.incoming.destinationId ||
          p.incoming.networkId != peers_[0].incoming.networkId ||
          p.incoming.destinationId != peers_[0].incoming.destinationId) configured_ = false;
      for (size_t j = 0; j < i; ++j)
        if (p.incoming.sourceId == peers_[j].incoming.sourceId) configured_ = false;
    }
  }
  GatewayService(const GatewayService&) = delete;
  GatewayService& operator=(const GatewayService&) = delete;
  bool ready() const { return configured_ && journal_.ready() && seq_.ready(); }
  // now is monotonic millis; epoch must come from a trusted gateway clock
  // (zero if unavailable). Send callback is responsible for radio readiness.
  template<class Send>
  RxResult push(uint8_t byte, uint32_t now, uint32_t epoch, Send send) {
    const auto r = parser_.push(byte);
    if (r == marineTransport::Result::Pending) return RxResult::Pending;
    if (r != marineTransport::Result::Frame) return RxResult::Rejected;
    if (!ready()) return RxResult::StorageError;
    const auto& h = parser_.header();
    size_t i = 0;
    for (; i < N; ++i) {
      const auto& route = peers_[i].incoming;
      if (h.sourceId == route.sourceId && h.destinationId == route.destinationId && h.keyId == route.keyId) break;
    }
    if (i == N) return RxResult::Rejected;
    const Peer& p = peers_[i];
    uint8_t wire[marinePacket::maxWireSize]; size_t n = 0;
    if (h.type == marinePacket::PacketType::Data) {
      const auto result = marineGateway::receiveData(journal_, p.incoming, *p.receiveKey, parser_.data(), parser_.length());
      if (result.acceptance == marineReliability::Acceptance::StorageError) return RxResult::StorageError;
      if (!marineReliability::shouldAck(result.acceptance)) return RxResult::Rejected;
      if (!marineGateway::sealAck(result, seq_, p.incoming, p.outgoing, *p.sendKey, wire, sizeof(wire), n))
        return RxResult::StorageError;
    } else if (h.type == marinePacket::PacketType::TimeRequest) {
      if (replied_[i] && !marineDelivery::elapsed(now, lastReply_[i], timeReplyIntervalMs)) return RxResult::Ignored;
      if (!marineTime::respond(epoch, seq_, p.incoming, *p.receiveKey, p.outgoing, *p.sendKey,
          parser_.data(), parser_.length(), wire, sizeof(wire), n)) return RxResult::Rejected;
      replied_[i] = true; lastReply_[i] = now;
    } else return RxResult::Ignored;
    return send(wire, n) ? RxResult::Accepted : RxResult::SendFailed;
  }
  template<class Sink> bool exportCsv(Sink& sink) { return configured_ && marineGateway::exportCsv(journal_, sink); }
  void abortPartial() { parser_.abortPartial(); }
private:
  marineLog::Journal& journal_;
  marineCounter::SequenceAllocator& seq_;
  Peer peers_[N] = {};
  bool replied_[N] = {};
  uint32_t lastReply_[N] = {};
  bool configured_ = false;
  marineTransport::StreamParser parser_;
};
}
