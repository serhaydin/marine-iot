#pragma once
#include <stdint.h>

namespace marineCounter {

// A single owner per persistent sequence namespace is required. The store
// must not report success until the new exclusive high-water mark is durable.
// load() must fail for missing or invalid state; reserve() must verify the
// expected old mark and reject non-increasing writes. Neither may initialize.
class Store {
public:
  virtual bool load(uint64_t& exclusiveHigh) = 0;
  virtual bool reserve(uint64_t expected, uint64_t exclusiveHigh) = 0;
protected:
  ~Store() = default;
};

template<uint64_t MaxExclusive>
class RangeAllocator {
  static_assert(MaxExclusive > 1, "Counter range must contain an identifier");
public:
  static constexpr uint64_t blockSize = 256;
  explicit RangeAllocator(Store& store) : store_(store) {}
  RangeAllocator(const RangeAllocator&) = delete;
  RangeAllocator& operator=(const RangeAllocator&) = delete;

  // Call once per instance. A fresh instance after reboot abandons all
  // previously reserved numbers. Provisioning is deliberately separate.
  bool begin() {
    if (started_) return false;
    started_ = true;
    uint64_t high = 0;
    if (!store_.load(high) || high == 0 || high >= MaxExclusive) return false;
    next_ = limit_ = high;
    return reserveBlock();
  }

  // On failure, the caller's sequence remains unchanged. Any storage
  // failure permanently disables this instance; never retry a failed write
  // with the old in-memory range.
  bool take(uint64_t& sequence) {
    if (!ready_) return false;
    if (next_ == limit_ && !reserveBlock()) return false;
    sequence = next_++;
    return true;
  }

  bool ready() const { return ready_; }

private:
  bool reserveBlock() {
    ready_ = false;
    const uint64_t remaining = MaxExclusive - limit_;
    if (remaining == 0) return false;
    const uint64_t count = remaining < blockSize ? remaining : blockSize;
    const uint64_t high = limit_ + count;
    if (!store_.reserve(limit_, high)) return false;
    uint64_t verified = 0;
    if (!store_.load(verified) || verified != high) return false;
    next_ = limit_;
    limit_ = high;
    ready_ = true;
    return true;
  }

  Store& store_;
  uint64_t next_ = 0;
  uint64_t limit_ = 0;
  bool started_ = false;
  bool ready_ = false;
};

using SequenceAllocator = RangeAllocator<UINT64_MAX>;

}
