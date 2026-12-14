#include "GatewayReceiver.h"
#include "ReliabilityCryptoSupport.h"
#include <stdio.h>
using namespace marineTest;
using marineReliability::Acceptance;
int main() {
  Counter bs,gs; marineCounter::SequenceAllocator b(bs),g(gs); assert(b.begin() && g.begin());
  Bytes disk; marineLog::Journal journal(disk,16); assert(journal.begin());
  auto packet=raw(dataFrame(b,1));
  auto corrupt=packet; corrupt.at(marinePacket::headerSize + marinePayload::size)^=1;
  auto bad=marineGateway::receiveData(journal,toShore,buoyKey,corrupt.data(),corrupt.size());
  assert(bad.acceptance==Acceptance::Invalid && journal.count()==0 && bad.ack.sequence==0);
  uint8_t wire[marinePacket::maxWireSize]; size_t n=99;
  assert(!marineGateway::sealAck(bad,g,toShore,toBuoy,shoreKey,wire,sizeof(wire),n) && n==0);
  auto result=marineGateway::receiveData(journal,toShore,buoyKey,packet.data(),packet.size());
  assert(result.acceptance==Acceptance::Stored && journal.count()==1 && result.ack.sequence==1 && result.ack.measurementId==1);
  const marineSecure::Route wrongIncoming={123,2,99,1}, wrongOutgoing={123,99,2,2};
  assert(!marineGateway::sealAck(result,g,wrongIncoming,wrongOutgoing,shoreKey,wire,sizeof(wire),n));
  assert(marineGateway::sealAck(result,g,toShore,toBuoy,shoreKey,wire,sizeof(wire),n) && n==45);
  auto ack=raw(Frame(wire,wire+n)); marinePacket::Header h={}; uint8_t payload[12]; size_t m=0; marineControl::Ack decoded={};
  assert(marineSecure::openEnvelope(toBuoy,shoreKey,ack.data(),ack.size(),h,payload,sizeof(payload),m));
  assert(h.type==marinePacket::PacketType::Ack && marineControl::decodeAck(payload,m,decoded) && decoded.sequence==1 && decoded.measurementId==1);
  result=marineGateway::receiveData(journal,toShore,buoyKey,packet.data(),packet.size());
  assert(result.acceptance==Acceptance::Duplicate && journal.count()==1);
  auto invalid=measurement(2); invalid.timeStatus=255; uint8_t p[marinePayload::size]; assert(marinePayload::encode(invalid,p,sizeof(p)));
  auto malformed=raw(seal(b,toShore,buoyKey,marinePacket::PacketType::Data,p,sizeof(p)));
  assert(marineGateway::receiveData(journal,toShore,buoyKey,malformed.data(),malformed.size()).acceptance==Acceptance::Invalid);
  auto next=raw(dataFrame(b,3)); disk.failure=Bytes::After;
  result=marineGateway::receiveData(journal,toShore,buoyKey,next.data(),next.size());
  assert(result.acceptance==Acceptance::StorageError && !journal.ready() && result.ack.sequence==0);
  assert(!marineGateway::sealAck(result,g,toShore,toBuoy,shoreKey,wire,sizeof(wire),n));
  disk.failure=Bytes::None;
  marineLog::Journal rebooted(disk,16); assert(rebooted.begin());
  result=marineGateway::receiveData(rebooted,toShore,buoyKey,next.data(),next.size());
  assert(result.acceptance==Acceptance::Duplicate && rebooted.count()==2);
  puts("Authenticated ACK tests: PASS (durability before ACK, duplicate and tamper rejection)");
}
