#pragma once
#include <stdint.h>

namespace marineReliability {
enum class Replay { Fresh, Seen, TooOld, Invalid };
class ReplayWindow {
public:
  static constexpr uint64_t width = 128;
  Replay classify(uint64_t seq) const {
    if (!seq || seq == UINT64_MAX) return Replay::Invalid;
    if (!high_ || seq > high_) return Replay::Fresh;
    const uint64_t distance = high_ - seq;
    if (distance >= width) return Replay::TooOld;
    return ((bits_[distance / 64] >> (distance % 64)) & 1u) ? Replay::Seen : Replay::Fresh;
  }
  // Only commit authenticated and durably accepted identifiers.
  bool mark(uint64_t seq) {
    if (classify(seq) != Replay::Fresh) return false;
    if (seq > high_) {
      const uint64_t shift = seq - high_;
      if (shift >= width) bits_[0] = bits_[1] = 0;
      else if (shift >= 64) { bits_[1] = bits_[0] << (shift - 64); bits_[0] = 0; }
      else if (shift) { bits_[1] = (bits_[1] << shift) | (bits_[0] >> (64 - shift)); bits_[0] <<= shift; }
      high_ = seq;
    }
    const uint64_t distance = high_ - seq;
    bits_[distance / 64] |= UINT64_C(1) << (distance % 64);
    return true;
  }
  uint64_t high() const { return high_; }
private:
  uint64_t high_ = 0, bits_[2] = {};
};
}
