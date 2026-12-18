#pragma once
#include "DurableJournal.h"
#include "MeasurementLogRecord.h"

namespace marineLog {
struct Codec {
  using Value = Record;
  static constexpr size_t size = recordSize;
  static bool encode(const Value& v, uint8_t* p, size_t n) { return marineLog::encode(v, p, n); }
  static bool decode(const uint8_t* p, size_t n, Value& v) { return marineLog::decode(p, n, v); }
};
using Journal = marineStorage::Journal<Codec>;
}
