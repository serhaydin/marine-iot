#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <nvs.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <esp_random.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "BenchKeys.h"
#include "HardwareConfig.h"
#include <GatewayService.h>
#include <NvsSequenceStore.h>
#include <NvsMeasurementStore.h>
#include <PosixJournalFile.h>

namespace bench {
constexpr size_t queueEntries = 256;
constexpr size_t ledgerEntries = 256;
constexpr uint32_t byteTimeout = 1000;
constexpr uint32_t radioGuard = 250;
constexpr marineSecure::Route up{networkId, 1, 100, 1};
constexpr marineSecure::Route down{networkId, 100, 1, 2};
enum class Role : uint8_t { Buoy = 1, Gateway = 2 };
enum class State : uint8_t { NoFs, Virgin, Invalid, Ready };

inline const char* stateName(State s) {
  switch (s) {
    case State::NoFs: return "FS_MOUNT_FAIL";
    case State::Virgin: return "UNPROVISIONED";
    case State::Ready: return "READY";
    default: return "STATE_INVALID";
  }
}
inline bool fileAbsent(const char* path) {
  struct stat st = {};
  return ::stat(path, &st) != 0 && errno == ENOENT;
}
inline State inspect(Role role, const char* path) {
  nvs_handle_t h;
  const esp_err_t rc = nvs_open("marine-sec", NVS_READONLY, &h);
  if (rc == ESP_ERR_NVS_NOT_FOUND) return fileAbsent(path) ? State::Virgin : State::Invalid;
  if (rc != ESP_OK) return State::Invalid;
  uint32_t net = 0; uint8_t storedRole = 0;
  bool ok = nvs_get_u32(h, "bench_net", &net) == ESP_OK && net == networkId
      && nvs_get_u8(h, "bench_role", &storedRole) == ESP_OK && storedRole == uint8_t(role);
  nvs_close(h);
  marineCounter::NvsSequenceStore seq;
  marineCounter::NvsMeasurementStore meas;
  uint64_t high = 0;
  ok = ok && seq.load(high) && high < UINT64_MAX;
  if (role == Role::Buoy) ok = ok && meas.load(high) && high < marineCounter::measurementMaxExclusive;
  struct stat st = {};
  return ok && ::stat(path, &st) == 0 && S_ISREG(st.st_mode) ? State::Ready : State::Invalid;
}

// Check the actual VFS functions on a newly created disposable file only.
inline bool storageProbe(const char* path) {
  bool ok = false;
  {
    marineStorage::PosixJournalFile f;
    if (!f.createExclusive(path)) return false;
    uint8_t input[4] = {1,2,3,4}, output[4] = {};
    size_t n = 0;
    ok = f.append(input, sizeof(input)) && f.sync() && f.size(n) && n == 4
        && f.read(0, output, sizeof(output)) && memcmp(input, output, sizeof(input)) == 0
        && f.truncate(2) && f.size(n) && n == 2 && f.truncate(0) && f.size(n) && n == 0;
  }
  return ::unlink(path) == 0 && ok;
}

inline bool provision(Role role, const char* path) {
  if (inspect(role, path) != State::Virgin) return false;
  const size_t required = role == Role::Buoy ?
      queueEntries * marineQueue::Codec::size : ledgerEntries * marineLog::Codec::size;
  const size_t total = LittleFS.totalBytes(), used = LittleFS.usedBytes();
  if (used > total || total - used < required + 16384) return false;
  if (!storageProbe("/littlefs/marine-bench-probe.tmp")) {
    Serial.println("VFS_PROBE_FAIL");
    return false;
  }
  {
    marineStorage::PosixJournalFile f;
    if (!f.createExclusive(path)) return false;
  }
  // Never use an existing namespace or reset a counter. A failed/interrupted
  // provision deliberately leaves state requiring manual recovery.
  nvs_handle_t h;
  if (nvs_open("marine-sec", NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_set_u64(h, "seq_hi", 1) == ESP_OK;
  if (role == Role::Buoy) ok = ok && nvs_set_u64(h, "meas_hi", 1) == ESP_OK;
  ok = ok && nvs_set_u32(h, "bench_net", networkId) == ESP_OK
      && nvs_set_u8(h, "bench_role", uint8_t(role)) == ESP_OK
      && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok && inspect(role, path) == State::Ready;
}

inline void setupRadio() { Serial2.begin(hw::radioBaud, SERIAL_8N1, hw::radioRxPin, hw::radioTxPin); }
inline bool header(const uint8_t* wire, size_t n, marinePacket::Header& h) {
  uint8_t raw[marinePacket::maxRawSize]; size_t r = 0;
  return marineCobs::decode(wire, n, raw, sizeof(raw), r) && marinePacket::parseEnvelope(raw, r, h);
}
inline bool sendRadio(const uint8_t* data, size_t length) {
  marinePacket::Header h = {};
  if (!header(data, length, h)) return false;
  Serial.printf("TX type=%u seq=%" PRIu64 " bytes=%u\n", unsigned(h.type), h.sequence, unsigned(length));
  const size_t written = Serial2.write(data, length);
  Serial2.flush();
  return written == length;
}
inline void rxLog(marineApp::RxResult r) {
  switch(r) {
    case marineApp::RxResult::Accepted: Serial.println("RX_ACCEPTED"); break;
    case marineApp::RxResult::Rejected: Serial.println("RX_REJECTED"); break;
    case marineApp::RxResult::SendFailed: Serial.println("RX_REPLY_SEND_FAILED"); break;
    case marineApp::RxResult::StorageError: Serial.println("RX_STORAGE_ERROR"); break;
    case marineApp::RxResult::Ignored: Serial.println("RX_IGNORED"); break;
    default: break;
  }
}
class Clock {
public:
  bool set(uint32_t epoch) {
    if (!marinePayload::validEpoch(epoch)) return false;
    epoch_ = epoch; start_ = esp_timer_get_time(); return true;
  }
  uint32_t now() const {
    if (!epoch_) return 0;
    const uint64_t result = uint64_t(epoch_) + uint64_t(esp_timer_get_time() - start_) / 1000000;
    return result <= UINT32_MAX ? uint32_t(result) : 0;
  }
private:
  uint32_t epoch_ = 0; int64_t start_ = 0;
};
inline bool parseTime(const char* line, uint32_t& epoch) {
  if (strncmp(line, "TIME ", 5)) return false;
  const char* p = line + 5;
  if (!*p) return false;
  uint64_t value = 0;
  while (*p >= '0' && *p <= '9') {
    value = value * 10 + unsigned(*p++ - '0');
    if (value > UINT32_MAX) return false;
  }
  if (*p || !marinePayload::validEpoch(uint32_t(value))) return false;
  epoch = uint32_t(value); return true;
}
class Commands {
public:
  template<class Handler> void poll(Handler handler) {
    while (Serial.available()) {
      int c = Serial.read();
      if (c == '\r') continue;
      if (c == '\n') {
        if (overflow_) Serial.println("COMMAND_TOO_LONG");
        else if (used_) { buf_[used_] = 0; handler(buf_); }
        used_ = 0; overflow_ = false;
      } else if (c >= 32 && c <= 126) {
        if (used_ < sizeof(buf_) - 1) buf_[used_++] = char(c);
        else overflow_ = true;
      } else overflow_ = true;
    }
  }
private:
  char buf_[80] = {}; size_t used_ = 0; bool overflow_ = false;
};
}
