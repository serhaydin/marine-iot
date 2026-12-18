#include "NvsSequenceStore.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

namespace {
bool exists, opened, writable, pending, failOpen, failGet, failSet;
bool failCommit, persistOnFailure, failReadback;
uint64_t durable, staged;
unsigned writes, commits;
void reset(bool present = true, uint64_t high = 1) {
  exists = present; durable = high;
  opened = writable = pending = failOpen = failGet = failSet = false;
  failCommit = persistOnFailure = failReadback = false;
  staged = 0; writes = commits = 0;
}
}

esp_err_t nvs_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* out) {
  assert(!opened && strcmp(ns, "marine-sec") == 0);
  if (failOpen || (!exists && mode == NVS_READONLY)) return ESP_FAIL;
  opened = true; writable = mode == NVS_READWRITE; *out = 1;
  return ESP_OK;
}
esp_err_t nvs_get_u64(nvs_handle_t h, const char* key, uint64_t* out) {
  assert(opened && h == 1 && strcmp(key, "seq_hi") == 0);
  if (!exists || failGet || (failReadback && commits)) return ESP_FAIL;
  *out = pending ? staged : durable;
  return ESP_OK;
}
esp_err_t nvs_set_u64(nvs_handle_t h, const char* key, uint64_t value) {
  assert(opened && writable && h == 1 && strcmp(key, "seq_hi") == 0);
  ++writes;
  if (failSet) return ESP_FAIL;
  pending = true; staged = value;
  return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) {
  assert(opened && writable && pending && h == 1);
  ++commits;
  if (!failCommit || persistOnFailure) { durable = staged; exists = true; }
  return failCommit ? ESP_FAIL : ESP_OK;
}
void nvs_close(nvs_handle_t h) {
  assert(opened && h == 1);
  opened = writable = pending = false;
}

int main() {
  using namespace marineCounter;
  NvsSequenceStore store;
  uint64_t seq = 99, high = 99;

  reset(false);
  assert(!store.load(high) && high == 99);
  assert(!store.reserve(1, 257) && writes == 0);
  { SequenceAllocator a(store); assert(!a.begin() && !a.take(seq)); }
  assert(seq == 99 && !opened && !exists);

  reset(true, 0);
  assert(!store.load(high) && high == 99);
  assert(!store.reserve(0, 256) && writes == 0);

  reset();
  assert(!store.reserve(2, 258) && writes == 0);
  assert(!store.reserve(1, 1) && writes == 0);
  { SequenceAllocator a(store); assert(a.begin() && durable == 257);
    for (uint64_t i = 1; i <= 42; ++i) assert(a.take(seq) && seq == i); }
  assert(writes == 1 && commits == 1 && !opened);
  { SequenceAllocator a(store); assert(a.begin() && durable == 513);
    assert(a.take(seq) && seq == 257); }
  assert(writes == 2 && commits == 2 && !opened);

  for (int mode = 0; mode < 6; ++mode) {
    reset();
    failOpen = mode == 0; failGet = mode == 1; failSet = mode == 2;
    failCommit = mode == 3 || mode == 4;
    persistOnFailure = mode == 4; failReadback = mode == 5;
    SequenceAllocator a(store); seq = 99;
    assert(!a.begin() && !a.ready() && !a.take(seq) && seq == 99 && !opened);
    assert(durable == ((mode == 4 || mode == 5) ? 257u : 1u));
    failOpen = failGet = failSet = failCommit = failReadback = false;
    SequenceAllocator restarted(store);
    assert(restarted.begin() && restarted.take(seq));
    assert(seq == ((mode == 4 || mode == 5) ? 257u : 1u));
  }

  reset(true, UINT64_MAX - 1);
  { SequenceAllocator a(store); assert(a.begin() && durable == UINT64_MAX);
    assert(a.take(seq) && seq == UINT64_MAX - 1);
    assert(!a.take(seq) && !a.ready()); }
  { SequenceAllocator a(store); assert(!a.begin()); }
  assert(!opened);
  puts("NVS sequence store tests: PASS (mock backend)");
}
