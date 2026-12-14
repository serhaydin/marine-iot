#include "SequenceAllocator.h"
#include <assert.h>
#include <stdio.h>
#include <set>

using namespace marineCounter;

class MockStore : public Store {
public:
  uint64_t high = 1;
  unsigned writes = 0;
  bool missing = false;
  bool failBefore = false;
  bool failAfter = false;
  bool corruptReadback = false;
  bool load(uint64_t& value) override {
    if (missing) return false;
    value = high;
    return true;
  }
  bool reserve(uint64_t expected, uint64_t value) override {
    if (missing || failBefore || expected != high || value <= high)
      return false;
    high = value;
    ++writes;
    if (corruptReadback) missing = true;
    return !failAfter;
  }
};

int main() {
  uint64_t seq = 0;
  MockStore store;
  {
    SequenceAllocator a(store);
    assert(!a.take(seq));
    assert(a.begin() && a.ready() && store.high == 257);
    assert(!a.begin());
    for (uint64_t i = 1; i <= 42; ++i) {
      assert(a.take(seq) && seq == i);
    }
    assert(store.writes == 1);
  }
  {
    SequenceAllocator a(store);
    assert(a.begin() && store.high == 513);
    for (uint64_t i = 257; i <= 512; ++i) {
      assert(a.take(seq) && seq == i);
    }
    assert(store.writes == 2);
    assert(a.take(seq) && seq == 513 && store.high == 769);
  }

  // Missing/invalid state must not silently reset or provision a counter.
  MockStore absent;
  absent.missing = true;
  SequenceAllocator missing(absent);
  assert(!missing.begin() && !missing.ready() && absent.writes == 0);
  absent.missing = false;
  assert(!missing.begin());
  absent.high = 0;
  SequenceAllocator invalid(absent);
  assert(!invalid.begin() && absent.writes == 0);

  // Fail before committing a new range, after a successful range is used.
  MockStore before;
  SequenceAllocator a(before);
  assert(a.begin());
  for (unsigned i = 0; i < 256; ++i) assert(a.take(seq));
  before.failBefore = true;
  seq = 12345;
  assert(!a.take(seq) && seq == 12345 && !a.ready());
  before.failBefore = false;
  assert(!a.take(seq));
  SequenceAllocator afterReboot(before);
  assert(afterReboot.begin() && afterReboot.take(seq) && seq == 257);

  // Ambiguous failure: durable write succeeded, acknowledgment failed.
  MockStore ambiguous;
  ambiguous.failAfter = true;
  SequenceAllocator uncertain(ambiguous);
  assert(!uncertain.begin() && ambiguous.high == 257);
  assert(!uncertain.take(seq));
  ambiguous.failAfter = false;
  SequenceAllocator recovered(ambiguous);
  assert(recovered.begin() && recovered.take(seq) && seq == 257);

  MockStore unreadable;
  unreadable.corruptReadback = true;
  SequenceAllocator unreadableCounter(unreadable);
  assert(!unreadableCounter.begin() && !unreadableCounter.take(seq));

  // UINT64_MAX is reserved as the exhausted exclusive high-water mark.
  MockStore edge;
  edge.high = UINT64_MAX - 2;
  SequenceAllocator last(edge);
  assert(last.begin() && edge.high == UINT64_MAX);
  assert(last.take(seq) && seq == UINT64_MAX - 2);
  assert(last.take(seq) && seq == UINT64_MAX - 1);
  assert(!last.take(seq) && seq == UINT64_MAX - 1 && !last.ready());
  SequenceAllocator exhausted(edge);
  assert(!exhausted.begin());

  // Repeated simulated resets at deterministic varying points.
  MockStore many;
  std::set<uint64_t> issued;
  uint64_t previous = 0;
  uint32_t rng = 42;
  for (unsigned boot = 0; boot < 500; ++boot) {
    SequenceAllocator counter(many);
    assert(counter.begin());
    rng = rng * 1664525u + 1013904223u;
    const unsigned count = rng % 700;
    for (unsigned i = 0; i < count; ++i) {
      assert(counter.take(seq));
      assert(seq > previous && seq < many.high);
      assert(issued.insert(seq).second);
      previous = seq;
    }
  }
  printf("Sequence allocator tests: PASS (500 simulated boots, %zu unique sequences)\n", issued.size());
}
