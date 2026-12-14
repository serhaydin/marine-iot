#pragma once
#include "SequenceAllocator.h"

namespace marineCounter {

// The wire identifier is uint32_t; the persisted exclusive boundary is
// uint64_t so that UINT32_MAX itself can be issued without wrapping to zero.
constexpr uint64_t measurementMaxExclusive = uint64_t(UINT32_MAX) + 1;

class MeasurementAllocator {
public:
  explicit MeasurementAllocator(Store& store) : allocator_(store) {}
  MeasurementAllocator(const MeasurementAllocator&) = delete;
  MeasurementAllocator& operator=(const MeasurementAllocator&) = delete;
  bool begin() { return allocator_.begin(); }
  bool ready() const { return allocator_.ready(); }
  bool take(uint32_t& id) {
    uint64_t next = 0;
    if (!allocator_.take(next)) return false;
    id = static_cast<uint32_t>(next);
    return true;
  }
private:
  RangeAllocator<measurementMaxExclusive> allocator_;
};

}
