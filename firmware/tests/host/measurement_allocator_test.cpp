#include "NvsMeasurementStore.h"
#include "NvsSequenceStore.h"
#include <assert.h>
#include <initializer_list>
#include <stdio.h>
#include <string.h>

namespace {
struct Record { bool exists; uint64_t high; } records[2];
bool opened, writable, pending, failCommit, persistOnFailure;
int stagedIndex;
uint64_t staged;
unsigned writes;
int indexOf(const char* key) {
  if (strcmp(key, "seq_hi") == 0) return 0;
  assert(strcmp(key, "meas_hi") == 0);
  return 1;
}
void reset() {
  records[0] = {true, 1}; records[1] = {true, 1};
  opened = writable = pending = failCommit = persistOnFailure = false;
  stagedIndex = -1; staged = 0; writes = 0;
}
}

esp_err_t nvs_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* out) {
  assert(!opened && strcmp(ns, "marine-sec") == 0);
  opened = true; writable = mode == NVS_READWRITE; *out = 1;
  return ESP_OK;
}
esp_err_t nvs_get_u64(nvs_handle_t h, const char* key, uint64_t* out) {
  assert(opened && h == 1);
  const int i = indexOf(key);
  if (!records[i].exists) return ESP_FAIL;
  *out = pending && stagedIndex == i ? staged : records[i].high;
  return ESP_OK;
}
esp_err_t nvs_set_u64(nvs_handle_t h, const char* key, uint64_t value) {
  assert(opened && writable && h == 1);
  stagedIndex = indexOf(key); staged = value; pending = true; ++writes;
  return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) {
  assert(opened && writable && pending && h == 1);
  if (!failCommit || persistOnFailure) records[stagedIndex] = {true, staged};
  return failCommit ? ESP_FAIL : ESP_OK;
}
void nvs_close(nvs_handle_t h) {
  assert(opened && h == 1);
  opened = writable = pending = false;
}

int main() {
  using namespace marineCounter;
  NvsMeasurementStore store;
  NvsSequenceStore seqStore;
  uint32_t id = 99;
  uint64_t seq = 0, high = 99;

  reset();
  { MeasurementAllocator m(store); SequenceAllocator s(seqStore);
    assert(m.begin() && m.ready() && !m.begin());
    assert(records[0].high == 1 && records[1].high == 257);
    assert(s.begin());
    for (uint32_t i = 1; i <= 300; ++i) assert(m.take(id) && id == i);
    assert(s.take(seq) && seq == 1);
    assert(records[0].high == 257 && records[1].high == 513); }
  { MeasurementAllocator m(store); assert(m.begin());
    assert(m.take(id) && id == 513 && records[1].high == 769); }
  assert(records[0].high == 257);

  reset(); records[1].exists = false; id = 99;
  { MeasurementAllocator m(store); assert(!m.begin() && !m.take(id)); }
  assert(id == 99 && writes == 0 && !records[1].exists);
  for (uint64_t bad : {uint64_t(0), measurementMaxExclusive + 1, UINT64_MAX}) {
    reset(); records[1].high = bad;
    assert(!store.load(high) && high == 99);
    MeasurementAllocator m(store); assert(!m.begin() && !m.take(id));
    assert(id == 99 && writes == 0);
  }

  reset(); records[1].high = UINT32_MAX - 1;
  { MeasurementAllocator m(store); assert(m.begin());
    assert(records[1].high == measurementMaxExclusive);
    assert(m.take(id) && id == UINT32_MAX - 1);
    assert(m.take(id) && id == UINT32_MAX);
    assert(!m.take(id) && id == UINT32_MAX && !m.ready()); }
  { MeasurementAllocator m(store); assert(!m.begin()); }
  assert(!store.reserve(measurementMaxExclusive, measurementMaxExclusive + 1));
  assert(writes == 1 && records[0].high == 1);

  for (int mode = 0; mode < 2; ++mode) {
    reset(); failCommit = true; persistOnFailure = mode != 0; id = 99;
    { MeasurementAllocator m(store); assert(!m.begin() && !m.take(id)); }
    assert(id == 99 && records[1].high == (mode ? 257u : 1u));
    failCommit = false;
    { MeasurementAllocator m(store); assert(m.begin() && m.take(id));
      assert(id == (mode ? 257u : 1u)); }
    assert(records[0].high == 1);
  }
  assert(!opened);
  puts("Measurement allocator tests: PASS (mock NVS, independent counters, uint32 exhaustion)");
}
