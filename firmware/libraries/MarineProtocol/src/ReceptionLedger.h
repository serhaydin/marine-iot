#pragma once
#include "DuplicateDetection.h"
#include "ReplayWindow.h"

namespace marineReliability {
inline bool sameStream(const marineLog::Record& a, const marineLog::Record& b) {
  return a.networkId == b.networkId && a.header.sourceId == b.header.sourceId &&
         a.header.destinationId == b.header.destinationId && a.header.keyId == b.header.keyId;
}
enum class Acceptance { Stored, Duplicate, Replayed, Conflict, Invalid, StorageError };
inline bool shouldAck(Acceptance r) { return r == Acceptance::Stored || r == Acceptance::Duplicate; }
// Input must already be authenticated. Single serialized journal owner.
// Every fresh accepted DATA sequence is a durable receipt, including a
// repackaged logical duplicate. Logical exports suppress duplicate receipts.
inline Acceptance accept(marineLog::Journal& journal, const marineLog::Record& record) {
  if (!marineLog::detail::validRecord(record) || !marinePayload::validMeasurement(record.measurement)) return Acceptance::Invalid;
  if (!journal.ready()) return Acceptance::StorageError;
  ReplayWindow window;
  bool logical = false, exact = false;
  for (size_t i = 0; i < journal.count(); ++i) {
    marineLog::Record old = {};
    if (!journal.get(i, old)) return Acceptance::StorageError;
    if (!marinePayload::validMeasurement(old.measurement)) return Acceptance::StorageError;
    if (sameIdentity(old, record)) {
      if (!marinePayload::sameMeasurement(old.measurement, record.measurement)) return Acceptance::Conflict;
      logical = true;
    }
    if (!sameStream(old, record)) continue;
    if (!window.mark(old.header.sequence)) return Acceptance::StorageError;
    if (old.header.sequence == record.header.sequence) {
      if (!marinePayload::sameMeasurement(old.measurement, record.measurement)) return Acceptance::Conflict;
      exact = true;
    }
  }
  const Replay state = window.classify(record.header.sequence);
  if (state == Replay::TooOld) return Acceptance::Replayed;
  if (state == Replay::Seen) return exact ? Acceptance::Duplicate : Acceptance::StorageError;
  if (state != Replay::Fresh) return Acceptance::Invalid;
  if (!journal.append(record)) return Acceptance::StorageError;
  return logical ? Acceptance::Duplicate : Acceptance::Stored;
}
}
