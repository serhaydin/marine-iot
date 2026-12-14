#include "AsconAead.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main() {
  using namespace marineCrypto;
  Key key = {};
  Nonce nonce = {};
  for (size_t i = 0; i < 16; ++i) {
    key[i] = static_cast<uint8_t>(i);
    nonce[i] = static_cast<uint8_t>(16 + i);
  }
  const uint8_t emptyTag[] = {
    0x4F,0x9C,0x27,0x82,0x11,0xBE,0xC9,0x31,
    0x6B,0xF6,0x8F,0x46,0xEE,0x8B,0x2E,0xC6
  };
  uint8_t combined[maxCombinedSize] = {};
  uint8_t plaintext[maxPlaintextSize] = {};
  uint8_t received[maxPlaintextSize] = {};
  uint8_t aad[19] = {};
  size_t n = 0, m = 0;
  assert(seal(key, nonce, nullptr, 0, nullptr, 0, combined, sizeof(combined), n));
  assert(n == sizeof(emptyTag) && memcmp(combined, emptyTag, n) == 0);
  assert(open(key, nonce, nullptr, 0, combined, n, nullptr, 0, m) && m == 0);
  combined[0] ^= 1;
  assert(!open(key, nonce, nullptr, 0, combined, n, nullptr, 0, m) && m == 0);

  for (size_t i = 0; i < sizeof(plaintext); ++i) plaintext[i] = static_cast<uint8_t>(i);
  for (size_t i = 0; i < sizeof(aad); ++i) aad[i] = static_cast<uint8_t>(i + 32);
  for (size_t len = 1; len <= maxPlaintextSize; ++len) {
    // Each encryption uses a distinct test nonce.
    nonce[0] = static_cast<uint8_t>(len);
    assert(seal(key, nonce, aad, sizeof(aad), plaintext, len, combined, sizeof(combined), n));
    assert(n == len + marinePacket::tagSize);
    assert(open(key, nonce, aad, sizeof(aad), combined, n, received, sizeof(received), m));
    assert(m == len && memcmp(received, plaintext, len) == 0);
    for (size_t j = 0; j < n; ++j) {
      combined[j] ^= 1;
      memset(received, 0xA5, sizeof(received));
      m = 123;
      assert(!open(key, nonce, aad, sizeof(aad), combined, n, received, sizeof(received), m));
      assert(m == 0);
      for (uint8_t value : received) assert(value == 0xA5);
      combined[j] ^= 1;
    }
  }
  aad[0] ^= 1;
  assert(!open(key, nonce, aad, sizeof(aad), combined, n, received, sizeof(received), m));
  aad[0] ^= 1;
  key[0] ^= 1;
  assert(!open(key, nonce, aad, sizeof(aad), combined, n, received, sizeof(received), m));
  key[0] ^= 1;
  nonce[0] ^= 1;
  assert(!open(key, nonce, aad, sizeof(aad), combined, n, received, sizeof(received), m));
  nonce[0] ^= 1;
  assert(!open(key, nonce, aad, sizeof(aad), combined, n, received, maxPlaintextSize - 1, m));
  assert(!open(key, nonce, nullptr, 1, combined, n, received, sizeof(received), m));
  assert(!open(key, nonce, aad, sizeof(aad), combined, 15, received, sizeof(received), m));
  assert(!open(key, nonce, aad, sizeof(aad), combined, maxCombinedSize + 1, received, sizeof(received), m));
  assert(!open(key, nonce, aad, sizeof(aad), nullptr, n, received, sizeof(received), m));
  assert(!open(key, nonce, aad, sizeof(aad), combined, n, nullptr, sizeof(received), m));
  for (uint8_t value : received) assert(value == 0xA5);

  memset(combined, 0x5A, sizeof(combined));
  assert(!seal(key, nonce, aad, sizeof(aad), plaintext, 23, combined, 38, n) && n == 0);
  assert(!seal(key, nonce, aad, sizeof(aad), plaintext, maxPlaintextSize + 1, combined, sizeof(combined), n));
  assert(!seal(key, nonce, nullptr, 1, plaintext, 23, combined, sizeof(combined), n));
  assert(!seal(key, nonce, aad, maxAadSize + 1, plaintext, 23, combined, sizeof(combined), n));
  assert(!seal(key, nonce, aad, sizeof(aad), nullptr, 23, combined, sizeof(combined), n));
  assert(!seal(key, nonce, aad, sizeof(aad), plaintext, 23, nullptr, sizeof(combined), n));
  for (uint8_t value : combined) assert(value == 0x5A);

  // In-place application buffers are supported by the staging layer.
  nonce[0] = 0xFF;
  memcpy(combined, plaintext, 23);
  assert(seal(key, nonce, aad, sizeof(aad), combined, 23, combined, sizeof(combined), n));
  assert(n == 39);
  assert(open(key, nonce, aad, sizeof(aad), combined, n, combined, sizeof(combined), m));
  assert(m == 23 && memcmp(combined, plaintext, 23) == 0);
  puts("Ascon wrapper tests: PASS");
}
