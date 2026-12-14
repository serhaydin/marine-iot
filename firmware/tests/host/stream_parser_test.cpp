#include "StreamParser.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

using namespace marinePacket;
using namespace marineTransport;

static size_t makeFrame(uint8_t* wire, size_t payload, uint64_t sequence) {
  uint8_t raw[maxRawSize] = {};
  Header h = {PacketType::Data, 1, 2, 1, sequence, uint8_t(payload)};
  assert(encodeHeader(h, raw, sizeof(raw)));
  size_t n = 0;
  assert(marineCobs::encode(raw, headerSize + payload + tagSize,
                            wire, maxWireSize, n));
  return n;
}

static void expectFrame(StreamParser& p, const uint8_t* wire, size_t n,
                        uint64_t sequence) {
  for (size_t i = 0; i + 1 < n; ++i) {
    assert(p.push(wire[i]) == Result::Pending);
    assert(p.data() == nullptr && p.length() == 0);
  }
  assert(p.push(wire[n - 1]) == Result::Frame);
  assert(p.length() == n - 2 && p.header().sequence == sequence);
  uint8_t expected[maxRawSize] = {};
  size_t decoded = 0;
  assert(marineCobs::decode(wire, n, expected, sizeof(expected), decoded));
  assert(decoded == p.length() && memcmp(expected, p.data(), decoded) == 0);
}

int main() {
  StreamParser p;
  uint8_t wire[maxWireSize] = {};
  size_t n = makeFrame(wire, 23, 42);
  assert(n == 56);
  assert(p.push(0) == Result::Pending);
  expectFrame(p, wire, n, 42);
  expectFrame(p, wire, n, 42); // back-to-back frames

  // Every possible split of a complete DATA frame.
  for (size_t split = 0; split < n; ++split) {
    StreamParser fragmented;
    for (size_t i = 0; i < split; ++i)
      assert(fragmented.push(wire[i]) == Result::Pending);
    for (size_t i = split; i + 1 < n; ++i)
      assert(fragmented.push(wire[i]) == Result::Pending);
    assert(fragmented.push(0) == Result::Frame);
    assert(fragmented.header().sequence == 42);
  }

  assert(p.push(3) == Result::Pending);
  assert(p.push(1) == Result::Pending);
  assert(p.push(0) == Result::Rejected); // truncated COBS
  assert(p.data() == nullptr);
  expectFrame(p, wire, n, 42);

  assert(p.push(1) == Result::Pending);
  assert(p.push(0) == Result::Rejected); // empty envelope
  expectFrame(p, wire, n, 42);

  for (size_t i = 0; i < maxWireSize - 1; ++i)
    assert(p.push(1) == Result::Pending);
  assert(p.push(1) == Result::Rejected); // oversized frame
  for (unsigned i = 0; i < 500; ++i)
    assert(p.push(1) == Result::Pending);
  assert(p.push(0) == Result::Pending);
  expectFrame(p, wire, n, 42);

  for (size_t i = 0; i < 8; ++i)
    assert(p.push(wire[i]) == Result::Pending);
  p.abortPartial();
  for (size_t i = 8; i < n; ++i)
    assert(p.push(wire[i]) == Result::Pending);
  expectFrame(p, wire, n, 42);

  // Structurally malformed header inside valid COBS.
  uint8_t raw[54] = {};
  raw[0] = 0x21;
  size_t bad = 0;
  uint8_t invalid[maxWireSize] = {};
  assert(marineCobs::encode(raw, sizeof(raw), invalid, sizeof(invalid), bad));
  for (size_t i = 0; i + 1 < bad; ++i)
    assert(p.push(invalid[i]) == Result::Pending);
  assert(p.push(0) == Result::Rejected);
  expectFrame(p, wire, n, 42);

  n = makeFrame(wire, maxPayloadSize, UINT64_MAX);
  assert(n == maxWireSize);
  expectFrame(p, wire, n, UINT64_MAX);
  assert(p.push(0) == Result::Pending && p.data() == nullptr);

  // Exercise arbitrary input and re-synchronize at a delimiter.
  uint32_t rng = 7;
  for (unsigned i = 0; i < 100000; ++i) {
    rng = rng * 1664525u + 1013904223u;
    p.push(uint8_t(rng >> 24));
  }
  p.push(0);
  expectFrame(p, wire, n, UINT64_MAX);
  puts("Stream parser tests: PASS");
}
