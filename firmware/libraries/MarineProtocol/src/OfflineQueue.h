#pragma once
#include "DurableJournal.h"
#include "MeasurementLogRecord.h"
#include "MeasurementValidation.h"

namespace marineQueue {
enum class Operation : uint8_t { Enqueue = 1, Delivered = 2 };
struct Entry { Operation operation; marinePayload::Measurement measurement; };
struct Codec {
  using Value = Entry;
  static constexpr size_t size = 4 + marinePayload::size + 4;
  static bool encode(const Value& v, uint8_t* out, size_t n) {
    if (!out || n < size || !marinePayload::validMeasurement(v.measurement) ||
        (v.operation != Operation::Enqueue && v.operation != Operation::Delivered)) return false;
    uint8_t bytes[size] = {0x4d, 0x51, 1, static_cast<uint8_t>(v.operation)};
    if (!marinePayload::encode(v.measurement, bytes + 4, marinePayload::size)) return false;
    marineLog::detail::put32(bytes + size - 4, marineLog::crc32(bytes, size - 4));
    memcpy(out, bytes, size);
    return true;
  }
  static bool decode(const uint8_t* in, size_t n, Value& v) {
    if (!in || n != size || in[0] != 0x4d || in[1] != 0x51 || in[2] != 1 ||
        (in[3] != 1 && in[3] != 2) || marineLog::detail::get32(in + size - 4) != marineLog::crc32(in, size - 4)) return false;
    Value value = {};
    value.operation = static_cast<Operation>(in[3]);
    if (!marinePayload::decode(in + 4, marinePayload::size, value.measurement) ||
        !marinePayload::validMeasurement(value.measurement)) return false;
    v = value;
    return true;
  }
};

// Append-only FIFO of logical measurements. A tombstone is committed only
// after an authenticated matching ACK. Reserve a tombstone slot for every
// pending item. Reclaim only when no pending measurement remains.
class OfflineQueue {
public:
  OfflineQueue(marineStorage::ByteStore& store, size_t maxEntries) : journal_(store, maxEntries) {}
  OfflineQueue(const OfflineQueue&) = delete;
  OfflineQueue& operator=(const OfflineQueue&) = delete;
  bool begin(marineStorage::Recovery recovery = marineStorage::Recovery::Strict) {
    if (started_) return false;
    started_ = true;
    if (!journal_.begin(recovery)) return false;
    for (size_t i = 0; i < journal_.count(); ++i) {
      Entry e = {};
      if (!journal_.get(i, e)) return false;
      if (e.operation == Operation::Enqueue) {
        if (e.measurement.measurementId <= lastId_) return false;
        if (!pending_) head_ = i;
        lastId_ = e.measurement.measurementId;
        ++pending_;
      } else {
        Entry first = {};
        if (!pending_ || !journal_.get(head_, first) || first.operation != Operation::Enqueue ||
            !marinePayload::sameMeasurement(first.measurement, e.measurement)) return false;
        --pending_;
        if (pending_ && !advance(i)) return false;
      }
    }
    if (journal_.remaining() < pending_) return false;
    ready_ = true;
    return true;
  }
  bool ready() const { return ready_ && journal_.ready(); }
  size_t pending() const { return pending_; }
  bool enqueue(const marinePayload::Measurement& value) {
    if (!ready() || !marinePayload::validMeasurement(value) || value.measurementId <= lastId_) return false;
    if (!pending_ && journal_.remaining() < 2 && !reclaimEmpty()) return false;
    if (journal_.remaining() < pending_ || journal_.remaining() - pending_ < 2) return false;
    const size_t position = journal_.count();
    if (!journal_.append(Entry{Operation::Enqueue, value})) return false;
    if (!pending_) head_ = position;
    ++pending_; lastId_ = value.measurementId;
    return true;
  }
  bool peek(marinePayload::Measurement& value) {
    if (!ready() || !pending_) return false;
    Entry e = {};
    if (!journal_.get(head_, e) || e.operation != Operation::Enqueue) return disable();
    value = e.measurement;
    return true;
  }
  bool acknowledge(uint32_t id) {
    marinePayload::Measurement first = {};
    if (!peek(first) || first.measurementId != id) return false;
    const size_t position = journal_.count();
    if (!journal_.append(Entry{Operation::Delivered, first})) return false;
    --pending_;
    if (pending_ && !advance(position)) return disable();
    return true;
  }
  bool reclaimEmpty() {
    if (!ready() || pending_) return false;
    if (!journal_.clearDisposable()) return disable();
    head_ = 0;
    // Preserve lastId during this boot; durable MeasurementAllocator supplies
    // globally increasing IDs across reboot even after an empty-log reclaim.
    return true;
  }
private:
  bool disable() { ready_ = false; return false; }
  bool advance(size_t before) {
    for (size_t i = head_ + 1; i < before; ++i) {
      Entry e = {};
      if (!journal_.get(i, e)) return false;
      if (e.operation == Operation::Enqueue) { head_ = i; return true; }
    }
    return false;
  }
  marineStorage::Journal<Codec> journal_;
  size_t head_ = 0, pending_ = 0;
  uint32_t lastId_ = 0;
  bool started_ = false, ready_ = false;
};
}
