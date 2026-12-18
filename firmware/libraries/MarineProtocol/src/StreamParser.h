#pragma once
#include "Cobs.h"

namespace marineTransport {

enum class Result : uint8_t { Pending, Frame, Rejected };

class StreamParser {
public:
  // Frame data is structurally valid, NOT authenticated.
  // Access data and header only after Frame, before the next push.
  Result push(uint8_t byte) {
    rawLength_ = 0;

    if (discarding_) {
      if (byte == 0) discarding_ = false;
      return Result::Pending;
    }

    if (byte != 0) {
      if (used_ == sizeof(wire_) - 1) {
        used_ = 0;
        discarding_ = true;
        return Result::Rejected;
      }
      wire_[used_++] = byte;
      return Result::Pending;
    }

    if (used_ == 0) return Result::Pending;
    wire_[used_++] = 0;
    const size_t length = used_;
    used_ = 0;

    size_t decodedLength = 0;
    if (!marineCobs::decode(wire_, length, raw_, sizeof(raw_), decodedLength) ||
        !marinePacket::parseEnvelope(raw_, decodedLength, header_)) {
      return Result::Rejected;
    }
    rawLength_ = decodedLength;
    return Result::Frame;
  }

  // Optional caller-driven abort after a verified receive timeout.
  // Discard until the next delimiter; never parse a truncated suffix.
  void abortPartial() {
    rawLength_ = 0;
    if (used_ != 0) discarding_ = true;
    used_ = 0;
  }

  const uint8_t* data() const { return rawLength_ ? raw_ : nullptr; }
  size_t length() const { return rawLength_; }
  const marinePacket::Header& header() const { return header_; }

private:
  uint8_t wire_[marinePacket::maxWireSize] = {};
  uint8_t raw_[marinePacket::maxRawSize] = {};
  marinePacket::Header header_ = {};
  size_t used_ = 0;
  size_t rawLength_ = 0;
  bool discarding_ = false;
};

}
