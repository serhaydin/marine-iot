#include "MeasurementLogRecord.h"
#include <assert.h>
#include <stdio.h>

using namespace marineLog;

static void rejected(const uint8_t* bytes, size_t length, const Record& sentinel) {
  Record out = sentinel;
  assert(!decode(bytes, length, out));
  uint8_t before[recordSize], after[recordSize];
  assert(encode(sentinel, before, sizeof(before)));
  assert(encode(out, after, sizeof(after)));
  assert(memcmp(before, after, recordSize) == 0);
}

int main() {
  const uint8_t check[] = {'1','2','3','4','5','6','7','8','9'};
  assert(crc32(check, sizeof(check)) == UINT32_C(0xCBF43926));
  const Record r = {0xA1B2C3D4u,
      {marinePacket::PacketType::Data, 0x1234, 0x4567, 2,
       UINT64_C(0x0102030405060708), 23},
      {0x10203040u, 0x11223344u, 1, {0,0,4,4}, -250, 4095, 3957, 2921}};
  const uint8_t expected[] = {
    0x4D,0x4C,0x01,0xA1,0xB2,0xC3,0xD4,0x11,0x12,0x34,0x45,0x67,
    0x02,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x17,0x10,0x20,
    0x30,0x40,0x11,0x22,0x33,0x44,0x01,0x01,0x00,0xFF,0x06,0x00,
    0x0F,0xFF,0x04,0x0F,0x75,0x04,0x0B,0x69,0x00,0x33,0x90,0xA0,0x60
  };
  static_assert(sizeof(expected) == recordSize, "Golden record size");
  uint8_t bytes[recordSize + 1] = {};
  assert(encode(r, bytes, sizeof(bytes)));
  assert(memcmp(bytes, expected, recordSize) == 0 && bytes[recordSize] == 0);
  Record out = {};
  assert(decode(bytes, recordSize, out));
  assert(out.networkId == r.networkId && out.header.sourceId == r.header.sourceId &&
         out.header.sequence == r.header.sequence && out.measurement.measurementId == r.measurement.measurementId &&
         out.measurement.temperatureCentiC == -250);
  uint8_t roundTrip[recordSize];
  assert(encode(out, roundTrip, sizeof(roundTrip)));
  assert(memcmp(roundTrip, expected, recordSize) == 0);
  for (size_t i = 0; i < recordSize; ++i) rejected(bytes, i, r);
  rejected(bytes, sizeof(bytes), r);
  rejected(nullptr, recordSize, r);
  for (size_t i = 0; i < recordSize; ++i) {
    for (unsigned bit = 0; bit < 8; ++bit) {
      bytes[i] ^= static_cast<uint8_t>(1u << bit);
      rejected(bytes, recordSize, r);
      bytes[i] ^= static_cast<uint8_t>(1u << bit);
    }
  }
  // Correct CRC cannot make an unsupported record structurally valid.
  const size_t offsets[] = {0,2,headerOffset,headerOffset+14,payloadOffset+8,payloadOffset+22};
  for (size_t offset : offsets) {
    memcpy(bytes, expected, recordSize);
    bytes[offset] ^= 1u;
    detail::put32(bytes + crcOffset, crc32(bytes, crcOffset));
    rejected(bytes, recordSize, r);
  }
  memcpy(bytes, expected, recordSize);
  memset(bytes + headerOffset + 6, 0, 8);
  detail::put32(bytes + crcOffset, crc32(bytes, crcOffset));
  rejected(bytes, recordSize, r);
  memcpy(bytes, expected, recordSize);
  memset(bytes + payloadOffset + 4, 0, 4);
  detail::put32(bytes + crcOffset, crc32(bytes, crcOffset));
  rejected(bytes, recordSize, r);
  for (int mode = 0; mode < 5; ++mode) {
    Record bad = r;
    if (mode == 0) bad.header.type = marinePacket::PacketType::Ack;
    if (mode == 1) bad.header.payloadLength = 22;
    if (mode == 2) bad.header.sequence = 0;
    if (mode == 3) bad.header.sequence = UINT64_MAX;
    if (mode == 4) bad.measurement.measurementId = 0;
    memcpy(bytes, expected, recordSize);
    assert(!encode(bad, bytes, sizeof(bytes)));
    assert(memcmp(bytes, expected, recordSize) == 0);
  }
  assert(!encode(r, nullptr, recordSize));
  assert(!encode(r, bytes, recordSize - 1));
  assert(memcmp(bytes, expected, recordSize) == 0);
  Record maximum = r;
  maximum.header.sequence = UINT64_MAX - 1;
  maximum.measurement.measurementId = UINT32_MAX;
  maximum.measurement.timestamp = 0;
  maximum.measurement.temperatureCentiC = INT16_MIN;
  assert(encode(maximum, bytes, sizeof(bytes)) && decode(bytes, recordSize, out));
  assert(out.header.sequence == UINT64_MAX - 1 && out.measurement.measurementId == UINT32_MAX &&
         out.measurement.temperatureCentiC == INT16_MIN && out.measurement.timestamp == 0);
  puts("Measurement log record tests: PASS (392 single-bit corruptions)");
}
