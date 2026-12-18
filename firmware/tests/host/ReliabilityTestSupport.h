#pragma once
#include "DurableJournal.h"
#include "MeasurementLogRecord.h"
#include "MeasurementValidation.h"
#include "SequenceAllocator.h"
#include <assert.h>
#include <vector>
#include <string.h>

namespace marineTest {
struct Bytes : marineStorage::ByteStore {
  std::vector<uint8_t> data;
  bool failRead = false, failSize = false, failTruncate = false, failSync = false;
  enum Failure { None, Before, Partial, After } failure = None;
  bool size(size_t& n) override { if (failSize) return false; n = data.size(); return true; }
  bool read(size_t p, uint8_t* out, size_t n) override {
    if (failRead || p > data.size() || n > data.size() - p) return false;
    if (n) memcpy(out, data.data() + p, n);
    return true;
  }
  bool append(const uint8_t* p, size_t n) override {
    if (failure == Before) return false;
    const size_t k = failure == Partial ? n / 2 : n;
    data.insert(data.end(), p, p + k);
    return failure == None;
  }
  bool sync() override { return !failSync; }
  bool truncate(size_t n) override { if (failTruncate || n > data.size()) return false; data.resize(n); return true; }
};
struct Counter : marineCounter::Store {
  uint64_t mark = 1; bool fail = false;
  bool load(uint64_t& high) override { if (fail) return false; high = mark; return true; }
  bool reserve(uint64_t expected, uint64_t high) override {
    if (fail || expected != mark || high <= mark) return false;
    mark = high; return true;
  }
};
inline marinePayload::Measurement measurement(uint32_t id) {
  marinePayload::Measurement m = {};
  m.measurementId = id; m.timestamp = 1704067200; m.timeStatus = marinePayload::TimeManual;
  marinePayload::setSensorRecords(m, 25.5f, 123, 3300, 2850);
  return m;
}
inline marineLog::Record record(uint64_t seq, uint32_t id, uint16_t source = 1, uint8_t key = 1) {
  marineLog::Record r = {};
  r.networkId = 123; r.header = {marinePacket::PacketType::Data, source, 99, key, seq, uint8_t(marinePayload::size)};
  r.measurement = measurement(id); return r;
}
}
