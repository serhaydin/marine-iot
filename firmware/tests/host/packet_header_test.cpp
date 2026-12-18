#include "PacketHeader.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

int main() {
  using namespace marinePacket;

  Header h = {PacketType::Data, 0x1234, 0x5678, 2,
              0x0102030405060708ULL, 23};
  const uint8_t expected[] = {
    0x11,0x12,0x34,0x56,0x78,2,1,2,3,4,5,6,7,8,23
  };
  uint8_t frame[maxRawSize] = {};
  Header decoded = {};

  assert(headerSize == sizeof(expected));
  assert(maxPayloadSize == 159);
  assert(encodeHeader(h, frame, sizeof(frame)));
  assert(memcmp(frame, expected, headerSize) == 0);
  assert(decodeHeader(frame, headerSize, decoded));
  assert(decoded.type == h.type && decoded.sourceId == h.sourceId);
  assert(decoded.destinationId == h.destinationId && decoded.keyId == h.keyId);
  assert(decoded.sequence == h.sequence && decoded.payloadLength == 23);

  assert(parseEnvelope(frame, 54, decoded));
  assert(!parseEnvelope(frame, 53, decoded));
  assert(!parseEnvelope(frame, 55, decoded));
  assert(!decodeHeader(frame, 14, decoded));
  assert(!decodeHeader(nullptr, 15, decoded));
  assert(!encodeHeader(h, nullptr, 15));
  assert(!encodeHeader(h, frame, 14));

  frame[0] = 0x21;
  assert(!decodeHeader(frame, 15, decoded));
  frame[0] = 0x1F;
  assert(!decodeHeader(frame, 15, decoded));
  frame[0] = 0x11;
  frame[14] = 160;
  assert(!decodeHeader(frame, 15, decoded));

  h.payloadLength = 160;
  assert(!encodeHeader(h, frame, sizeof(frame)));
  h.payloadLength = 159;
  h.sequence = UINT64_MAX;
  assert(encodeHeader(h, frame, sizeof(frame)));
  assert(parseEnvelope(frame, maxRawSize, decoded));
  assert(decoded.sequence == UINT64_MAX);

  h.type = PacketType::TimeRequest;
  h.payloadLength = 0;
  assert(encodeHeader(h, frame, sizeof(frame)));
  assert(parseEnvelope(frame, headerSize + tagSize, decoded));
  assert(decoded.type == PacketType::TimeRequest);
  h.type = static_cast<PacketType>(15);
  assert(!encodeHeader(h, frame, sizeof(frame)));

  puts("Packet header tests: PASS");
}
