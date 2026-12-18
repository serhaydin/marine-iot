#include "OfflineQueue.h"
#include "ReliabilityTestSupport.h"
#include <deque>
#include <stdio.h>
using namespace marineTest;
int main() {
  Bytes storage; marinePayload::Measurement m = {};
  { marineQueue::OfflineQueue q(storage,6); assert(q.begin());
    assert(q.enqueue(measurement(1)) && q.enqueue(measurement(2)) && q.enqueue(measurement(3)));
    assert(!q.enqueue(measurement(4)) && q.pending()==3);
    assert(!q.acknowledge(2) && !q.reclaimEmpty()); assert(q.acknowledge(1)); }
  { marineQueue::OfflineQueue q(storage,6); assert(q.begin() && q.pending()==2 && q.peek(m) && m.measurementId==2);
    assert(q.acknowledge(2) && q.acknowledge(3) && !q.pending()); assert(q.enqueue(measurement(4)) && q.peek(m) && m.measurementId==4); }
  { marineQueue::OfflineQueue q(storage,6); assert(q.begin() && q.pending()==1); storage.failure=Bytes::Partial;
    assert(!q.acknowledge(4) && !q.ready()); }
  storage.failure=Bytes::None;
  { marineQueue::OfflineQueue q(storage,6); assert(q.begin(marineStorage::Recovery::TrimPartialTail) && q.pending()==1);
    storage.failure=Bytes::After; assert(!q.acknowledge(4)); }
  storage.failure=Bytes::None;
  { marineQueue::OfflineQueue q(storage,6); assert(q.begin() && q.pending()==0); assert(q.reclaimEmpty()); }
  // Randomized enqueue/pop/restart oracle. IDs never reset, even after reclaim.
  storage.data.clear(); uint32_t seed=555,id=0; std::deque<uint32_t> expected;
  for (unsigned boot=0; boot<300; ++boot) {
    marineQueue::OfflineQueue q(storage,128); assert(q.begin() && q.pending()==expected.size());
    for (unsigned i=0;i<30;++i) {
      seed=seed*1664525u+1013904223u;
      if(seed%3==0) { ++id; if(q.enqueue(measurement(id))) expected.push_back(id); }
      else if(!expected.empty()) { assert(q.peek(m) && m.measurementId==expected.front()); assert(q.acknowledge(expected.front())); expected.pop_front(); }
      else if(seed%7==0) assert(q.reclaimEmpty());
      assert(q.pending()==expected.size());
      if(!expected.empty()) assert(q.peek(m) && m.measurementId==expected.front());
    }
  }
  puts("Offline queue tests: PASS (300 restarts, 9000 randomized operations, torn ACK)");
}
