#include "SecurePacket.h"
#include "StreamParser.h"
#include "MeasurementQuality.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

class TestStore final : public marineCounter::Store {
public:
  uint64_t high = 1;
  bool fail = false;
  bool load(uint64_t& value) override { value = high; return true; }
  bool reserve(uint64_t expected, uint64_t next) override {
    if (fail || expected != high || next <= high) return false;
    high = next;
    return true;
  }
};

int main() {
  using namespace marinePacket;
  using namespace marineSecure;
  TestStore store;
  marineCounter::SequenceAllocator counter(store);
  const Route route = {0x01020304, 1, 2, 3};
  marineCrypto::Key key = {}, wrongKey = {};
  for (size_t i = 0; i < sizeof(key); ++i) key[i] = static_cast<uint8_t>(i);
  memcpy(wrongKey, key, sizeof(key)); wrongKey[0] ^= 1;
  marinePayload::Measurement measurement = {};
  measurement.timestamp = 1800000000u;
  measurement.measurementId = 42;
  measurement.timeStatus = 1;
  marinePayload::setSensorRecords(measurement, -127.0f, 1234, 3957, 2921);
  uint8_t payload[marinePayload::size] = {};
  assert(marinePayload::encode(measurement, payload, sizeof(payload)));
  uint8_t wire[maxWireSize] = {}, raw[maxRawSize] = {}, out[maxPayloadSize] = {};
  size_t n = 0, m = 0, rawLength = 0;
  Header h = {};
  assert(!sealFrame(counter, route, key, PacketType::Data, payload, sizeof(payload), wire, sizeof(wire), n));
  assert(counter.begin());
  assert(!sealFrame(counter, route, key, PacketType::Data, payload, sizeof(payload)-1, wire, sizeof(wire), n));
  assert(!sealFrame(counter, route, key, PacketType::Data, payload, sizeof(payload), wire, 55, n));
  assert(!sealFrame(counter, route, key, PacketType::Data, nullptr, sizeof(payload), wire, sizeof(wire), n));
  assert(sealFrame(counter, route, key, PacketType::Data, payload, sizeof(payload), wire, sizeof(wire), n));
  assert(n == 56);
  marineTransport::StreamParser parser;
  for (size_t i = 0; i < n; ++i) {
    const auto result = parser.push(wire[i]);
    assert(result == (i + 1 == n ? marineTransport::Result::Frame : marineTransport::Result::Pending));
  }
  assert(parser.length() == 54);
  assert(openEnvelope(route, key, parser.data(), parser.length(), h, out, sizeof(out), m));
  assert(h.sequence == 1 && h.type == PacketType::Data && m == sizeof(payload));
  assert(memcmp(payload, out, m) == 0);
  marinePayload::Measurement decoded = {};
  assert(marinePayload::decode(out, m, decoded));
  assert(decoded.measurementId == 42 && decoded.status[0] == marinePayload::Disconnected);
  assert(decoded.waterLevelAdc == 1234 && decoded.phMv == 3957 && decoded.turbidityMv == 2921);
  assert(marineCobs::decode(wire, n, raw, sizeof(raw), rawLength) && rawLength == 54);
  // Retry of identical bytes still authenticates; replay is a later layer.
  assert(openEnvelope(route, key, raw, rawLength, h, out, sizeof(out), m) && h.sequence == 1);
  Header sentinel = {PacketType::Ack, 99, 98, 97, 96, 95};
  h = sentinel;
  memset(out, 0xA5, sizeof(out));
  auto unchanged = [&]() {
    assert(m == 0 && h.type == sentinel.type && h.sourceId == sentinel.sourceId &&
           h.destinationId == sentinel.destinationId && h.keyId == sentinel.keyId &&
           h.sequence == sentinel.sequence && h.payloadLength == sentinel.payloadLength);
    for (uint8_t b : out) assert(b == 0xA5);
  };
  for (size_t i = 0; i < rawLength; ++i) {
    raw[i] ^= 1;
    assert(!openEnvelope(route, key, raw, rawLength, h, out, sizeof(out), m)); unchanged();
    raw[i] ^= 1;
  }
  assert(!openEnvelope(route, wrongKey, raw, rawLength, h, out, sizeof(out), m)); unchanged();
  Route wrong = route; wrong.networkId ^= 1;
  assert(!openEnvelope(wrong, key, raw, rawLength, h, out, sizeof(out), m)); unchanged();
  wrong = route; wrong.sourceId ^= 1;
  assert(!openEnvelope(wrong, key, raw, rawLength, h, out, sizeof(out), m)); unchanged();
  wrong = route; wrong.destinationId ^= 1;
  assert(!openEnvelope(wrong, key, raw, rawLength, h, out, sizeof(out), m)); unchanged();
  wrong = route; wrong.keyId ^= 1;
  assert(!openEnvelope(wrong, key, raw, rawLength, h, out, sizeof(out), m)); unchanged();
  assert(!openEnvelope(route, key, raw, rawLength, h, out, sizeof(payload)-1, m)); unchanged();
  assert(!openEnvelope(route, key, raw, rawLength-1, h, out, sizeof(out), m)); unchanged();
  assert(!openEnvelope(route, key, nullptr, rawLength, h, out, sizeof(out), m)); unchanged();
  // Other types exercise transport lengths only, not control-message semantics.
  uint8_t data[maxPayloadSize] = {};
  for (size_t i = 0; i < sizeof(data); ++i) data[i] = static_cast<uint8_t>(i);
  for (size_t len = 0; len <= sizeof(data); ++len) {
    assert(sealFrame(counter, route, key, PacketType::TimeResponse, data, len, wire, sizeof(wire), n));
    assert(n == headerSize + len + tagSize + 2);
    assert(marineCobs::decode(wire, n, raw, sizeof(raw), rawLength));
    assert(openEnvelope(route, key, raw, rawLength, h, out, sizeof(out), m));
    assert(h.sequence == len + 2 && m == len && memcmp(data, out, len) == 0);
  }
  // Consume the first reservation, then inject a failed durable write.
  uint64_t unused = 0;
  for (uint64_t i = 162; i <= 256; ++i) assert(counter.take(unused) && unused == i);
  store.fail = true; memset(wire, 0x5A, sizeof(wire));
  assert(!sealFrame(counter, route, key, PacketType::Data, payload, sizeof(payload), wire, sizeof(wire), n));
  assert(n == 0 && !counter.ready());
  for (uint8_t b : wire) assert(b == 0x5A);
  store.fail = false;
  marineCounter::SequenceAllocator rebooted(store);
  assert(rebooted.begin());
  assert(sealFrame(rebooted, route, key, PacketType::Data, payload, sizeof(payload), wire, sizeof(wire), n));
  assert(marineCobs::decode(wire, n, raw, sizeof(raw), rawLength));
  assert(openEnvelope(route, key, raw, rawLength, h, out, sizeof(out), m) && h.sequence == 257);
  puts("Secure packet tests: PASS (56-byte DATA, 160 transport lengths, tampering and counter failures)");
}
