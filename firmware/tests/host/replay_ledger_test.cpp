#include "ReceptionLedger.h"
#include "ReliabilityTestSupport.h"
#include <stdio.h>
#include <set>
using namespace marineTest;
using namespace marineReliability;
int main() {
  // Compare the bitset implementation against a reference set under many jumps.
  ReplayWindow w; std::set<uint64_t> seen; uint64_t high=0; uint32_t seed=12345;
  for (unsigned i=0; i<100000; ++i) {
    seed=seed*1664525u+1013904223u;
    const uint64_t seq = (seed%3==0) ? high+1+seed%180 : (high>200 ? high-200+seed%201 : 1+seed%201);
    const Replay expected = high>=seq && high-seq>=128 ? Replay::TooOld : seen.count(seq) ? Replay::Seen : Replay::Fresh;
    assert(w.classify(seq)==expected);
    if (expected==Replay::Fresh) { assert(w.mark(seq)); seen.insert(seq); if(seq>high) high=seq; }
    else assert(!w.mark(seq));
    assert(w.high()==high);
  }
  assert(w.classify(0)==Replay::Invalid && w.classify(UINT64_MAX)==Replay::Invalid);
  ReplayWindow edge; assert(edge.mark(UINT64_MAX-1) && edge.classify(UINT64_MAX-128)==Replay::Fresh && edge.classify(UINT64_MAX-129)==Replay::TooOld);
  Bytes storage;
  { marineLog::Journal j(storage, 32); assert(j.begin());
    assert(accept(j,record(1,1))==Acceptance::Stored);
    assert(accept(j,record(1,1))==Acceptance::Duplicate && j.count()==1);
    assert(accept(j,record(2,1))==Acceptance::Duplicate && j.count()==2);
    auto conflict=record(3,1); conflict.measurement.temperatureCentiC++;
    assert(accept(j,conflict)==Acceptance::Conflict && j.count()==2);
    assert(accept(j,record(2,3))==Acceptance::Conflict);
    assert(accept(j,record(200,2))==Acceptance::Stored);
    assert(accept(j,record(1,1))==Acceptance::Replayed);
    assert(accept(j,record(199,3))==Acceptance::Stored);
    assert(accept(j,record(1,1,2))==Acceptance::Stored);
    assert(accept(j,record(1,1,1,2))==Acceptance::Duplicate);
  }
  { marineLog::Journal j(storage,32); assert(j.begin()); assert(accept(j,record(199,3))==Acceptance::Duplicate);
    assert(accept(j,record(1,1))==Acceptance::Replayed); storage.failure=Bytes::After;
    assert(accept(j,record(201,4))==Acceptance::StorageError && !j.ready()); }
  storage.failure=Bytes::None;
  { marineLog::Journal j(storage,32); assert(j.begin()); assert(accept(j,record(201,4))==Acceptance::Duplicate); }
  puts("Replay ledger tests: PASS (100000 oracle comparisons, persistent receipts)");
}
