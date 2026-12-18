#include "Cobs.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

int main() {
  using namespace marinePacket;
  uint8_t raw[maxRawSize] = {};
  uint8_t wire[maxWireSize] = {};
  uint8_t decoded[maxRawSize] = {};
  size_t n = 0, m = 0;

  const uint8_t sample[] = {0x11, 0, 0x22, 0x33, 0};
  const uint8_t expected[] = {2, 0x11, 3, 0x22, 0x33, 1, 0};
  assert(marineCobs::encode(sample, sizeof(sample), wire, sizeof(wire), n));
  assert(n == sizeof(expected) && memcmp(wire, expected, n) == 0);
  assert(marineCobs::decode(wire, n, decoded, sizeof(decoded), m));
  assert(m == sizeof(sample) && memcmp(decoded, sample, m) == 0);

  uint32_t rng = 42;
  for (size_t len = 0; len <= maxRawSize; ++len) {
    for (unsigned pattern = 0; pattern < 4; ++pattern) {
      for (size_t i = 0; i < len; ++i) {
        rng = rng * 1664525u + 1013904223u;
        raw[i] = pattern == 0 ? 0 : pattern == 1 ? 255 :
                 pattern == 2 ? uint8_t(i % 2 ? 0 : 1) : uint8_t(rng >> 24);
      }
      assert(marineCobs::encode(raw, len, wire, len + 2, n));
      assert(n == len + 2 && wire[n - 1] == 0);
      for (size_t i = 0; i + 1 < n; ++i) assert(wire[i] != 0);
      assert(marineCobs::decode(wire, n, decoded, len, m));
      assert(m == len && memcmp(raw, decoded, len) == 0);
    }
  }

  assert(marineCobs::encode(raw, 54, wire, sizeof(wire), n) && n == 56);
  assert(!marineCobs::encode(raw, 54, wire, 55, n) && n == 0);
  assert(!marineCobs::encode(raw, maxRawSize + 1, wire, sizeof(wire), n));
  assert(!marineCobs::encode(nullptr, 1, wire, sizeof(wire), n));
  assert(!marineCobs::encode(raw, 1, nullptr, sizeof(wire), n));
  assert(marineCobs::encode(nullptr, 0, wire, sizeof(wire), n) && n == 2);
  assert(marineCobs::decode(wire, n, decoded, 0, m) && m == 0);

  const uint8_t missingDelimiter[] = {2, 1};
  const uint8_t truncated[] = {3, 1, 0};
  const uint8_t embeddedZero[] = {3, 0, 1, 0};
  const uint8_t zeroCode[] = {1, 0, 0};
  const uint8_t longCode[] = {255, 0};

  assert(!marineCobs::decode(missingDelimiter, sizeof(missingDelimiter), decoded, sizeof(decoded), m));
  assert(!marineCobs::decode(truncated, sizeof(truncated), decoded, sizeof(decoded), m));
  assert(!marineCobs::decode(embeddedZero, sizeof(embeddedZero), decoded, sizeof(decoded), m));
  assert(!marineCobs::decode(zeroCode, sizeof(zeroCode), decoded, sizeof(decoded), m));
  assert(!marineCobs::decode(longCode, sizeof(longCode), decoded, sizeof(decoded), m));
  assert(!marineCobs::decode(expected, sizeof(expected), decoded, 4, m) && m == 0);
  assert(!marineCobs::decode(nullptr, 2, decoded, sizeof(decoded), m));
  assert(!marineCobs::decode(expected, sizeof(expected), nullptr, sizeof(decoded), m));
  assert(!marineCobs::decode(wire, maxWireSize + 1, decoded, sizeof(decoded), m));

  puts("COBS tests: PASS (764 round trips)");
}
