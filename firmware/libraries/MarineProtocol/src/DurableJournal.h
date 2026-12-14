#pragma once
#include <stddef.h>
#include <stdint.h>

namespace marineStorage {
// Single owner, serialized access. A successful mutation must be durable.
// A failed mutation may have changed storage; reopen and scan before reuse.
class ByteStore {
public:
  virtual bool size(size_t& out) = 0;
  virtual bool read(size_t offset, uint8_t* out, size_t count) = 0;
  virtual bool append(const uint8_t* data, size_t count) = 0;
  virtual bool truncate(size_t length) = 0;
  virtual bool sync() = 0; // Make existing contents durable before accepting them.
protected:
  ~ByteStore() = default;
};

enum class Recovery { Strict, TrimPartialTail };

// Codec supplies Value, size, encode and decode. No dynamic allocation.
// A complete invalid record is never skipped or truncated automatically.
template<class Codec>
class Journal {
public:
  using Value = typename Codec::Value;
  Journal(ByteStore& store, size_t maxRecords) : store_(store), max_(maxRecords) {}
  Journal(const Journal&) = delete;
  Journal& operator=(const Journal&) = delete;
  bool begin(Recovery recovery = Recovery::Strict) {
    if (started_) return false;
    started_ = true;
    size_t length = 0;
    if (!max_ || max_ > SIZE_MAX / Codec::size || !store_.size(length) ||
        length > max_ * Codec::size) return false;
    // A previous failed append may be fully visible but not yet durable.
    if (!store_.sync()) return false;
    const size_t complete = length / Codec::size;
    const size_t boundary = complete * Codec::size;
    uint8_t bytes[Codec::size];
    Value value = {};
    for (size_t i = 0; i < complete; ++i)
      if (!store_.read(i * Codec::size, bytes, sizeof(bytes)) ||
          !Codec::decode(bytes, sizeof(bytes), value)) return false;
    if (boundary != length) {
      if (recovery != Recovery::TrimPartialTail || !store_.truncate(boundary) ||
          !store_.size(length) || length != boundary) return false;
    }
    count_ = complete;
    ready_ = true;
    return true;
  }
  bool ready() const { return ready_; }
  size_t count() const { return count_; }
  size_t remaining() const { return ready_ ? max_ - count_ : 0; }
  bool get(size_t index, Value& value) {
    if (!ready_ || index >= count_) return false;
    uint8_t bytes[Codec::size];
    Value decoded = {};
    if (!store_.read(index * Codec::size, bytes, sizeof(bytes)) ||
        !Codec::decode(bytes, sizeof(bytes), decoded)) return disable();
    value = decoded;
    return true;
  }
  bool append(const Value& value) {
    if (!ready_ || count_ == max_) return false;
    uint8_t bytes[Codec::size];
    if (!Codec::encode(value, bytes, sizeof(bytes))) return false;
    size_t length = 0;
    if (!store_.size(length) || length != count_ * Codec::size ||
        !store_.append(bytes, sizeof(bytes)) || !store_.size(length) ||
        length != (count_ + 1) * Codec::size) return disable();
    uint8_t check[Codec::size];
    if (!store_.read(count_ * Codec::size, check, sizeof(check))) return disable();
    for (size_t i = 0; i < sizeof(bytes); ++i)
      if (bytes[i] != check[i]) return disable();
    ++count_;
    return true;
  }
  // Only an owner that proved all records disposable may call this.
  bool clearDisposable() {
    if (!ready_) return false;
    size_t length = 0;
    if (!store_.truncate(0) || !store_.size(length) || length != 0) return disable();
    count_ = 0;
    return true;
  }
private:
  bool disable() { ready_ = false; return false; }
  ByteStore& store_;
  const size_t max_;
  size_t count_ = 0;
  bool started_ = false, ready_ = false;
};
}
