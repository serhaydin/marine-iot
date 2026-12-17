#include "BenchCommon.h"
#include "Sensors.h"
#include "HardwareConfig.h"
#include <MeasurementQuality.h>
namespace {
constexpr char path[] = "/littlefs/marine-bench-buoy.bin";
constexpr auto role = bench::Role::Buoy;
constexpr uint32_t sampleIntervalMs = 10000;
// Leave a turnaround window after TIME_REQUEST before DATA, too.
constexpr uint32_t txGuardMs = 1500;
bench::State state = bench::State::NoFs;
marineStorage::PosixJournalFile file;
marineQueue::OfflineQueue queue(file, bench::queueEntries);
marineCounter::NvsSequenceStore seqStore;
marineCounter::NvsMeasurementStore idStore;
marineCounter::SequenceAllocator seq(seqStore);
marineCounter::MeasurementAllocator ids(idStore);
marineApp::BuoyService service(queue, ids, seq, bench::up, bench::uplinkKey, bench::down, bench::downlinkKey);
bench::Clock benchClock;
bench::Commands commands;
bool active=false, sampling=false, paused=false, dropData=false, partial=false;
uint32_t lastSample=0, lastRx=0, lastTx=0;
uint8_t lastData[marinePacket::maxWireSize] = {};
size_t lastLength = 0;
void status() {
  Serial.printf("BUOY %s pending=%u sampling=%u paused=%u epoch=%" PRIu32 "\n",
      active ? "READY" : bench::stateName(state), unsigned(queue.pending()), unsigned(sampling), unsigned(paused), benchClock.now());
}
bool send(const uint8_t* data, size_t n) {
  marinePacket::Header h = {};
  if (!bench::header(data, n, h)) return false;
  if (h.type == marinePacket::PacketType::Data) {
    memcpy(lastData, data, n); lastLength = n;
    if (dropData) { dropData = false; Serial.println("TEST_DROP_DATA"); return false; }
  }
  const bool ok = bench::sendRadio(data, n);
  lastTx = millis();
  return ok;
}
bool radioReady() {
  return !partial && !Serial2.available()
      && uint32_t(millis()-lastTx) >= txGuardMs
      && uint32_t(millis()-lastRx) >= bench::radioGuard;
}
void sample() {
  marinePayload::Measurement m = {};
  m.timestamp = benchClock.now();
  m.timeStatus = m.timestamp ? marinePayload::TimeSynchronized : marinePayload::TimeUnknown;
  float t = NAN;
  const bool tempOk = sensors::readTemperatureC(t);
  if (!tempOk && t != -127.0f) t = NAN;
  const int level = sensors::readWaterLevelAdc();
  const uint32_t ph = sensors::readPhMillivolts();
  const uint32_t turbidity = sensors::readTurbidityMillivolts();
  marinePayload::setSensorRecords(m, t, level, ph, turbidity);
  if (!service.enqueueSample(m)) {
    Serial.println("ENQUEUE_FAILED");
    sampling = false;
  } else {
    Serial.printf("ENQUEUED pending=%u temp_status=%u temp_centi=%d water_adc=%u ph_mv=%u turbidity_mv=%u time_status=%u\n",
      unsigned(queue.pending()), unsigned(m.status[0]), int(m.temperatureCentiC), unsigned(m.waterLevelAdc),
      unsigned(m.phMv), unsigned(m.turbidityMv), unsigned(m.timeStatus));
  }
  lastSample=millis();
}
void replay(bool tamper) {
  if (!paused || !lastLength || !radioReady()) { Serial.println("REPLAY_NEEDS_PAUSED_TX_AND_READY_RADIO"); return; }
  if (!tamper) {
    Serial.println("TEST_REPLAY"); bench::sendRadio(lastData,lastLength);
  } else {
    uint8_t raw[marinePacket::maxRawSize], wire[marinePacket::maxWireSize]; size_t n=0,w=0;
    if (!marineCobs::decode(lastData,lastLength,raw,sizeof(raw),n) || n < marinePacket::tagSize) return;
    raw[n-1] ^= 1;
    if (!marineCobs::encode(raw,n,wire,sizeof(wire),w)) return;
    Serial.println("TEST_TAMPER"); bench::sendRadio(wire,w);
  }
  lastTx=millis();
}
void command(const char* line) {
  if (!strcmp(line,"STATUS")) { status(); return; }
  if (!strcmp(line,"PROVISION")) {
    if (state != bench::State::Virgin || !bench::provision(role,path)) {
      Serial.println("PROVISION_DENIED_OR_FAILED"); return;
    }
    Serial.println("PROVISION_OK_RESTART"); Serial.flush(); ESP.restart(); return;
  }
  if (!active) { Serial.println("NOT_READY"); return; }
  if (!strcmp(line,"START")) { sampling=true; Serial.println("SAMPLING_STARTED"); }
  else if (!strcmp(line,"STOP")) { sampling=false; Serial.println("SAMPLING_STOPPED"); }
  else if (!strcmp(line,"SAMPLE")) { if (uint32_t(millis()-lastSample)>=1000) sample(); else Serial.println("SAMPLE_WAIT"); }
  else if (!strcmp(line,"PAUSE_TX")) { paused=true; Serial.println("TX_PAUSED"); }
  else if (!strcmp(line,"RESUME_TX")) { paused=false; Serial.println("TX_RESUMED"); }
  else if (!strcmp(line,"DROP_DATA")) { dropData=true; Serial.println("DROP_DATA_ARMED"); }
  else if (!strcmp(line,"REPLAY")) replay(false);
  else if (!strcmp(line,"TAMPER")) replay(true);
  else Serial.println("COMMANDS: STATUS PROVISION START STOP SAMPLE PAUSE_TX RESUME_TX DROP_DATA REPLAY TAMPER");
}
}
void setup() {
  Serial.begin(hw::usbBaud); delay(500);
  Serial.println("MARINE_BENCH_BUOY base=8dc5a0c");
  if (LittleFS.begin(false,"/littlefs",10)) {
    state=bench::inspect(role,path);
    if (state==bench::State::Ready) {
      active=file.openExisting(path) && queue.begin(marineStorage::Recovery::TrimPartialTail)
          && seq.begin() && ids.begin() && service.ready();
      if (!active) state=bench::State::Invalid;
    }
  }
  if (active) { bench::setupRadio(); sensors::begin(); lastSample=millis(); }
  status();
}
void loop() {
  commands.poll(command);
  if (!active) { delay(10); return; }
  if (partial && uint32_t(millis()-lastRx)>=bench::byteTimeout) {
    service.abortPartial(); partial=false; Serial.println("RX_PARTIAL_TIMEOUT");
  }
  while (Serial2.available()) {
    const int c=Serial2.read(); if(c<0) break;
    lastRx=millis(); partial=c!=0;
    const size_t before=queue.pending();
    const auto r=service.push(uint8_t(c),lastRx,[](uint32_t epoch){
      const bool ok=benchClock.set(epoch); if(ok) Serial.println("TIME_SYNC_OK"); return ok;
    });
    if(queue.pending()<before) Serial.printf("ACK_COMMITTED pending=%u\n",unsigned(queue.pending()));
    bench::rxLog(r);
    if(r==marineApp::RxResult::StorageError || !service.ready()) { active=false; break; }
  }
  if (active && sampling && uint32_t(millis()-lastSample)>=sampleIntervalMs) sample();
  if (active && !paused && radioReady()) {
    const auto r=service.poll(millis(),esp_random(),send);
    if(r==marineApp::TxResult::StorageError) { Serial.println("TX_STORAGE_ERROR"); active=false; }
    if(r==marineApp::TxResult::SendFailed) Serial.println("TX_SEND_FAILED");
  }
  if (active && (!service.ready() || !ids.ready())) active=false;
  if (!active) { state=bench::State::Invalid; sampling=false; status(); }
  delay(1);
}
