#pragma once
#include "MeasurementJournal.h"
#include "MeasurementValidation.h"

namespace marineReliability {
inline bool sameIdentity(const marineLog::Record& a, const marineLog::Record& b) {
  return a.networkId == b.networkId && a.header.sourceId == b.header.sourceId &&
         a.measurement.measurementId == b.measurement.measurementId;
}
enum class Duplicate { New, Identical, Conflict, StorageError };
inline Duplicate findMeasurement(marineLog::Journal& journal, const marineLog::Record& record, size_t before) {
  if (!journal.ready() || before > journal.count()) return Duplicate::StorageError;
  bool found = false;
  for (size_t i = 0; i < before; ++i) {
    marineLog::Record old = {};
    if (!journal.get(i, old)) return Duplicate::StorageError;
    if (!sameIdentity(old, record)) continue;
    if (!marinePayload::sameMeasurement(old.measurement, record.measurement)) return Duplicate::Conflict;
    found = true;
  }
  return found ? Duplicate::Identical : Duplicate::New;
}
}
