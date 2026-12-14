#pragma once
#include <string.h>
#include "PacketHeader.h"

namespace marineContext {

constexpr size_t networkIdSize = 4;
constexpr size_t nonceSize = 16;
constexpr size_t aadSize = networkIdSize + marinePacket::headerSize;
using Nonce = uint8_t[nonceSize];
using Aad = uint8_t[aadSize];
static_assert(marinePacket::headerSize == 15, "Review context offsets");

// headerBytes must contain exactly the serialized outer header.
// Outputs must not overlap each other or the input. No output is changed
// on structural failure. This does not allocate or guarantee a fresh nonce.
inline bool build(uint32_t networkId, const uint8_t* headerBytes,
                  size_t length, Nonce& nonce, Aad& aad) {
  marinePacket::Header header = {};
  if (length != marinePacket::headerSize ||
      !marinePacket::decodeHeader(headerBytes, length, header)) return false;

  for (size_t i = 0; i < networkIdSize; ++i)
    aad[i] = static_cast<uint8_t>(networkId >> (24 - 8*i));
  memcpy(aad + networkIdSize, headerBytes, marinePacket::headerSize);

  memcpy(nonce, aad, networkIdSize);
  memcpy(nonce + 4, headerBytes + 1, 4);  // source and destination
  memcpy(nonce + 8, headerBytes + 6, 8);  // sequence
  return true;
}

}
