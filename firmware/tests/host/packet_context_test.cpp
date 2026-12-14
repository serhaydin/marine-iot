#include "PacketContext.h"
#include <assert.h>
#include <stdio.h>

int main() {
  using namespace marinePacket;
  using namespace marineContext;
  Header h = {PacketType::Data, 0x1234, 0x5678, 2,
              0x0102030405060708ULL, 23};
  uint8_t bytes[headerSize] = {};
  Nonce nonce = {};
  Aad aad = {};
  const Nonce expectedNonce = {
    0xA1,0xB2,0xC3,0xD4,0x12,0x34,0x56,0x78,1,2,3,4,5,6,7,8
  };
  const Aad expectedAad = {
    0xA1,0xB2,0xC3,0xD4,0x11,0x12,0x34,0x56,0x78,2,1,2,3,4,5,6,7,8,23
  };
  assert(encodeHeader(h, bytes, sizeof(bytes)));
  assert(build(0xA1B2C3D4u, bytes, sizeof(bytes), nonce, aad));
  assert(memcmp(nonce, expectedNonce, sizeof(nonce)) == 0);
  assert(memcmp(aad, expectedAad, sizeof(aad)) == 0);

  // Changes to every serialized header field affect the AAD.
  // Only source, destination and sequence affect the nonce.
  for (size_t i = 0; i < headerSize; ++i) {
    bytes[i] ^= (i == 0 ? 3 : 1);  // DATA -> ACK
    assert(build(0xA1B2C3D4u, bytes, sizeof(bytes), nonce, aad));
    assert(memcmp(aad, expectedAad, sizeof(aad)) != 0);
    const bool affectsNonce = (i >= 1 && i <= 4) || (i >= 6 && i <= 13);
    assert((memcmp(nonce, expectedNonce, sizeof(nonce)) != 0) == affectsNonce);
    bytes[i] ^= (i == 0 ? 3 : 1);
  }
  assert(build(0xA1B2C3D5u, bytes, sizeof(bytes), nonce, aad));
  assert(memcmp(nonce, expectedNonce, sizeof(nonce)) != 0);
  assert(memcmp(aad, expectedAad, sizeof(aad)) != 0);

  h.sequence = UINT64_MAX;
  assert(encodeHeader(h, bytes, sizeof(bytes)));
  assert(build(UINT32_MAX, bytes, sizeof(bytes), nonce, aad));
  for (size_t i = 0; i < 4; ++i) assert(nonce[i] == 255 && aad[i] == 255);
  for (size_t i = 8; i < nonceSize; ++i) assert(nonce[i] == 255);
  Nonce savedNonce = {};
  Aad savedAad = {};
  memcpy(savedNonce, nonce, sizeof(nonce));
  memcpy(savedAad, aad, sizeof(aad));
  assert(!build(0, nullptr, headerSize, nonce, aad));
  assert(!build(0, bytes, headerSize - 1, nonce, aad));
  assert(!build(0, bytes, headerSize + 1, nonce, aad));
  bytes[0] = 0x21;
  assert(!build(0, bytes, headerSize, nonce, aad));
  bytes[0] = 0x1F;
  assert(!build(0, bytes, headerSize, nonce, aad));
  bytes[0] = 0x11;
  bytes[14] = 160;
  assert(!build(0, bytes, headerSize, nonce, aad));
  assert(memcmp(nonce, savedNonce, sizeof(nonce)) == 0);
  assert(memcmp(aad, savedAad, sizeof(aad)) == 0);
  puts("Packet context tests: PASS");
}
