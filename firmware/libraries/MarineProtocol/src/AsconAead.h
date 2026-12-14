#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "PacketHeader.h"

#ifdef ASCON_PRINT_STATE
#error "Secret-state debugging must be disabled"
#endif

extern "C" {
#include "vendor/ascon/crypto_aead.h"
}

namespace marineCrypto {

using Key = uint8_t[16];
using Nonce = uint8_t[16];
constexpr size_t maxPlaintextSize = marinePacket::maxPayloadSize;
constexpr size_t maxCombinedSize = maxPlaintextSize + marinePacket::tagSize;
// Protocol-specific bound. The planned AAD is much smaller than this.
constexpr size_t maxAadSize = marinePacket::maxWireSize;

namespace detail {
inline void wipe(uint8_t* p, size_t n) {
  volatile uint8_t* v = p;
  while (n--) *v++ = 0;
}
}

// Buffers must be valid for the supplied lengths. Key, nonce and written
// must not alias the output. Payload and output may overlap (staged copy).
// Caller must supply a fresh nonce for every new encryption under a key.
// On failure the destination is unchanged and written is zero.
inline bool seal(const Key& key, const Nonce& nonce,
                 const uint8_t* aad, size_t aadLength,
                 const uint8_t* plaintext, size_t plaintextLength,
                 uint8_t* combined, size_t capacity, size_t& written) {
  written = 0;
  if (aadLength > maxAadSize || plaintextLength > maxPlaintextSize ||
      (!aad && aadLength) || (!plaintext && plaintextLength) ||
      !combined || capacity < plaintextLength + marinePacket::tagSize)
    return false;

  const uint8_t dummy = 0;
  uint8_t scratch[maxCombinedSize] = {};
  unsigned long long length = 0;
  const int rc = crypto_aead_encrypt(scratch, &length,
      plaintext ? plaintext : &dummy, plaintextLength,
      aad ? aad : &dummy, aadLength, nullptr, nonce, key);
  const bool ok = rc == 0 && length == plaintextLength + marinePacket::tagSize;
  if (ok) {
    memcpy(combined, scratch, static_cast<size_t>(length));
    written = static_cast<size_t>(length);
  }
  detail::wipe(scratch, sizeof(scratch));
  return ok;
}

// Never release unauthenticated plaintext. This does not prevent replay;
// replay protection and routing checks are separate receiver layers.
inline bool open(const Key& key, const Nonce& nonce,
                 const uint8_t* aad, size_t aadLength,
                 const uint8_t* combined, size_t combinedLength,
                 uint8_t* plaintext, size_t capacity, size_t& written) {
  written = 0;
  if (aadLength > maxAadSize || (!aad && aadLength) || !combined ||
      combinedLength < marinePacket::tagSize || combinedLength > maxCombinedSize)
    return false;

  const size_t expected = combinedLength - marinePacket::tagSize;
  if ((!plaintext && expected) || capacity < expected) return false;

  const uint8_t dummy = 0;
  uint8_t scratch[maxPlaintextSize] = {};
  unsigned long long length = 0;
  const int rc = crypto_aead_decrypt(scratch, &length, nullptr,
      combined, combinedLength, aad ? aad : &dummy, aadLength, nonce, key);
  const bool ok = rc == 0 && length == expected;
  if (ok) {
    if (expected) memcpy(plaintext, scratch, expected);
    written = expected;
  }
  detail::wipe(scratch, sizeof(scratch));
  return ok;
}

}
