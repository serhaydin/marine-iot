#include "MeasurementJournal.h"
#include "PosixJournalFile.h"
#include "ReliabilityTestSupport.h"
#include <stdio.h>
#include <stdlib.h>
using namespace marineTest;
using marineStorage::Recovery;
int main() {
  Bytes store; marineLog::Record r = record(1,1), got = {};
  { marineLog::Journal j(store, 4); assert(j.begin() && j.append(r) && j.count() == 1); assert(j.get(0, got) && got.header.sequence == 1); }
  const auto committed = store.data;
  for (size_t tail = 1; tail < marineLog::recordSize; ++tail) {
    store.data = committed; store.data.resize(committed.size() + tail, 0xAB);
    { marineLog::Journal j(store, 4); assert(!j.begin() && store.data.size() == committed.size() + tail); }
    { marineLog::Journal j(store, 4); assert(j.begin(Recovery::TrimPartialTail) && store.data == committed && j.count() == 1); }
  }
  for (auto failure : {Bytes::Before, Bytes::Partial, Bytes::After}) {
    store.data = committed; store.failure = failure;
    { marineLog::Journal j(store, 4); assert(j.begin()); assert(!j.append(record(2,2)) && !j.ready()); assert(!j.append(r)); }
    store.failure = Bytes::None;
    { marineLog::Journal j(store, 4); assert(j.begin(Recovery::TrimPartialTail)); assert(j.count() == (failure == Bytes::After ? 2u : 1u)); }
  }
  store.data = committed; store.data[10] ^= 1;
  { marineLog::Journal j(store, 4); assert(!j.begin(Recovery::TrimPartialTail)); assert(store.data.size() == committed.size()); }
  store.data = committed; store.failSync = true;
  { marineLog::Journal j(store, 4); assert(!j.begin() && !j.ready()); }
  store.failSync = false;
  { marineLog::Journal j(store, 1); assert(j.begin() && !j.append(r) && j.ready()); store.failRead = true; assert(!j.get(0,got) && !j.ready()); store.failRead = false; }
  store.data.push_back(0); store.failTruncate = true;
  { marineLog::Journal j(store, 4); assert(!j.begin(Recovery::TrimPartialTail)); }
  // Real Linux file adapter: exclusive creation, reopen, read, append, sync, recovery.
  char path[] = "/tmp/marine-journal-XXXXXX";
  int fd = mkstemp(path); assert(fd >= 0); assert(close(fd) == 0 && unlink(path) == 0);
  { marineStorage::PosixJournalFile file; assert(!file.openExisting(path)); assert(file.createExclusive(path)); marineLog::Journal j(file,4); assert(j.begin() && j.append(r)); }
  { marineStorage::PosixJournalFile file; assert(!file.createExclusive(path)); assert(file.openExisting(path)); uint8_t tail[5] = {}; assert(file.append(tail,sizeof(tail))); }
  { marineStorage::PosixJournalFile file; assert(file.openExisting(path)); marineLog::Journal j(file,4); assert(j.begin(Recovery::TrimPartialTail) && j.count() == 1 && j.get(0,got)); assert(j.append(record(2,2))); }
  assert(unlink(path) == 0);
  puts("Durable journal tests: PASS (48 tail lengths, failure injection, real POSIX reopen)");
}
