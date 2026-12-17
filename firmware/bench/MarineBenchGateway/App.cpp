#include "BenchCommon.h"
#include <esp_partition.h>
namespace {
constexpr char path[] = "/littlefs/marine-bench-gateway.bin";
constexpr auto role = bench::Role::Gateway;
bench::State state = bench::State::NoFs;
marineStorage::PosixJournalFile file;
marineLog::Journal journal(file, bench::ledgerEntries);
marineCounter::NvsSequenceStore store;
marineCounter::SequenceAllocator seq(store);
const marineApp::Peer peers[] = {{bench::up, bench::down, &bench::uplinkKey, &bench::downlinkKey}};
marineApp::GatewayService<1> service(journal, seq, peers);
bench::Clock benchClock;
bench::Commands commands;
bool active = false, dropAck = false, partial = false;
uint32_t lastRx = 0;
struct Sink {
  bool write(const char* data, size_t n) {
    bool ok = Serial.write(reinterpret_cast<const uint8_t*>(data), n) == n;
    yield();
    return ok;
  }
};
void status() {
  Serial.printf("GATEWAY %s records=%u remaining=%u epoch=%" PRIu32 "\n",
      active ? "READY" : bench::stateName(state), unsigned(journal.count()), unsigned(journal.remaining()), benchClock.now());
}
bool reply(const uint8_t* data, size_t n) {
  marinePacket::Header h = {};
  if (!bench::header(data, n, h)) return false;
  if (dropAck && h.type == marinePacket::PacketType::Ack) {
    dropAck = false; Serial.println("TEST_DROP_ACK"); return false;
  }
  // AUX is not wired in the recorded baseline. Conservative bench guard,
  // not a measured physical-channel arbitration guarantee.
  delay(bench::radioGuard);
  return bench::sendRadio(data, n);
}
void initBlankFs() {
  if (state != bench::State::NoFs) {
    Serial.println("INIT_FS_DENIED");
    return;
  }

  nvs_handle_t h;
  const auto rc = nvs_open("marine-sec", NVS_READONLY, &h);
  if (rc == ESP_OK) nvs_close(h);
  if (rc != ESP_ERR_NVS_NOT_FOUND) {
    Serial.println("INIT_FS_NVS_EXISTS_OR_ERROR");
    return;
  }

  const esp_partition_t* p = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA,
      ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");

  if (!p || !p->size) {
    Serial.println("FS_PARTITION_NOT_FOUND");
    return;
  }

  uint8_t buf[512];
  for (size_t off = 0; off < p->size;) {
    size_t n = p->size - off;
    if (n > sizeof(buf)) n = sizeof(buf);

    if (esp_partition_read(p, off, buf, n) != ESP_OK) {
      Serial.println("FS_READ_FAIL");
      return;
    }
    for (size_t i = 0; i < n; ++i) {
      if (buf[i] != 0xff) {
        Serial.println("FS_NOT_BLANK_STOP");
        return;
      }
    }
    off += n;
    delay(1);
  }

  Serial.println("FS_BLANK_CONFIRMED");

  if (!LittleFS.begin(true, "/littlefs", 10, "spiffs")) {
    Serial.println("FS_INIT_FAIL");
    return;
  }

  state = bench::inspect(role, path);
  status();
}

void command(const char* line) {
  if (!strcmp(line, "INIT_FS")) {
    initBlankFs();
    return;
  }
  if (!strcmp(line, "STATUS")) { status(); return; }
  if (!strcmp(line, "PROVISION")) {
    if (state != bench::State::Virgin || !bench::provision(role, path)) {
      Serial.println("PROVISION_DENIED_OR_FAILED"); return;
    }
    Serial.println("PROVISION_OK_RESTART"); Serial.flush(); ESP.restart(); return;
  }
  if (!active) { Serial.println("NOT_READY"); return; }
  uint32_t epoch = 0;
  if (bench::parseTime(line, epoch) && benchClock.set(epoch)) { Serial.println("TIME_SET"); return; }
  if (!strcmp(line, "DROP_ACK")) { dropAck = true; Serial.println("DROP_ACK_ARMED"); return; }
  if (!strcmp(line, "DUMP")) {
    Sink sink;
    Serial.println("CSV_BEGIN");
    Serial.println(service.exportCsv(sink) ? "CSV_END" : "CSV_FAILED");
    return;
  }
  Serial.println("COMMANDS: STATUS PROVISION TIME <epoch> DROP_ACK DUMP");
}
}
void setup() {
  Serial.begin(hw::usbBaud); delay(500);
  Serial.println("MARINE_BENCH_GATEWAY base=8dc5a0c");
  if (LittleFS.begin(false, "/littlefs", 10)) {
    state = bench::inspect(role, path);
    if (state == bench::State::Ready) {
      active = file.openExisting(path) && journal.begin(marineStorage::Recovery::TrimPartialTail)
          && seq.begin() && service.ready();
      if (!active) state = bench::State::Invalid;
    }
  }
  if (active) bench::setupRadio();
  status();
}
void loop() {
  commands.poll(command);
  if (!active) { delay(10); return; }
  if (partial && uint32_t(millis() - lastRx) >= bench::byteTimeout) {
    service.abortPartial(); partial = false; Serial.println("RX_PARTIAL_TIMEOUT");
  }
  while (Serial2.available()) {
    const int c = Serial2.read(); if (c < 0) break;
    lastRx = millis(); partial = c != 0;
    const size_t before = journal.count();
    const auto r = service.push(uint8_t(c), lastRx, benchClock.now(), reply);
    if (journal.count() != before) {
      marineLog::Record record = {};
      if (journal.get(journal.count()-1, record))
        Serial.printf("JOURNAL_APPEND id=%" PRIu32 " seq=%" PRIu64 " records=%u\n",
          record.measurement.measurementId, record.header.sequence, unsigned(journal.count()));
    }
    bench::rxLog(r);
    if (r == marineApp::RxResult::StorageError || !service.ready()) {
      active = false; state = bench::State::Invalid; status(); break;
    }
  }
  delay(1);
}
