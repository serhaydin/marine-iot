#pragma once
#include "ReliabilityTestSupport.h"
#include "SecurePacket.h"
#include "ControlPayload.h"
namespace marineTest {
using Frame = std::vector<uint8_t>;
// Public deterministic test fixtures, NEVER deployed as actual node keys.
const marineCrypto::Key buoyKey = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
const marineCrypto::Key shoreKey = {16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1};
const marineCrypto::Key otherKey = {7,6,5,4,3,2,1};
const marineSecure::Route toShore = {123,1,99,1};
const marineSecure::Route toBuoy = {123,99,1,2};
inline Frame seal(marineCounter::SequenceAllocator& counter, const marineSecure::Route& route,
                  const marineCrypto::Key& key, marinePacket::PacketType type, const uint8_t* data, size_t n) {
  uint8_t wire[marinePacket::maxWireSize]; size_t length=0;
  assert(marineSecure::sealFrame(counter,route,key,type,data,n,wire,sizeof(wire),length));
  return Frame(wire,wire+length);
}
inline Frame raw(const Frame& wire) {
  uint8_t bytes[marinePacket::maxRawSize]; size_t n=0;
  assert(marineCobs::decode(wire.data(),wire.size(),bytes,sizeof(bytes),n));
  return Frame(bytes,bytes+n);
}
inline Frame dataFrame(marineCounter::SequenceAllocator& c, uint32_t id) {
  uint8_t p[marinePayload::size]; assert(marinePayload::encode(measurement(id),p,sizeof(p)));
  return seal(c,toShore,buoyKey,marinePacket::PacketType::Data,p,sizeof(p));
}
inline Frame ackFrame(marineCounter::SequenceAllocator& c, uint64_t sequence, uint32_t id) {
  uint8_t p[marineControl::ackSize]; assert(marineControl::encodeAck({sequence,id},p,sizeof(p)));
  return seal(c,toBuoy,shoreKey,marinePacket::PacketType::Ack,p,sizeof(p));
}
}
