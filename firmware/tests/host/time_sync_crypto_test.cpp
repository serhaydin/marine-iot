#include "TimeSync.h"
#include "ReliabilityCryptoSupport.h"
#include <stdio.h>
using namespace marineTest;
int main() {
  Counter bs,gs; marineCounter::SequenceAllocator b(bs),g(gs); assert(b.begin() && g.begin());
  marineTime::Client client; uint32_t now=UINT32_MAX-100, epoch=1704067300, clock=0;
  uint8_t wire[marinePacket::maxWireSize],reply[marinePacket::maxWireSize]; size_t n=0,m=0;
  assert(client.due(now) && client.request(now,b,toShore,buoyKey,wire,sizeof(wire),n) && n==33);
  auto req=raw(Frame(wire,wire+n)); assert(!client.due(now+9999));
  assert(!marineTime::respond(0,g,toShore,buoyKey,toBuoy,shoreKey,req.data(),req.size(),reply,sizeof(reply),m));
  auto corrupt=req; corrupt.at(marinePacket::headerSize)^=1;
  assert(!marineTime::respond(epoch,g,toShore,buoyKey,toBuoy,shoreKey,corrupt.data(),corrupt.size(),reply,sizeof(reply),m));
  assert(marineTime::respond(epoch,g,toShore,buoyKey,toBuoy,shoreKey,req.data(),req.size(),reply,sizeof(reply),m) && m==45);
  auto res=raw(Frame(reply,reply+m)); auto set=[&](uint32_t t){clock=t;return true;};
  assert(!client.receive(now+100,toBuoy,otherKey,res.data(),res.size(),set) && clock==0);
  uint8_t p[12]; assert(marineControl::encodeTimeResponse({99,epoch},p,sizeof(p)));
  auto unrelated=raw(seal(g,toBuoy,shoreKey,marinePacket::PacketType::TimeResponse,p,sizeof(p)));
  assert(!client.receive(now+100,toBuoy,shoreKey,unrelated.data(),unrelated.size(),set));
  assert(client.receive(now+100,toBuoy,shoreKey,res.data(),res.size(),set) && clock==epoch);
  assert(!client.receive(now+101,toBuoy,shoreKey,res.data(),res.size(),set));
  assert(!client.due(now+100+marineTime::syncIntervalMs-1)); now+=100+marineTime::syncIntervalMs;
  assert(client.request(now,b,toShore,buoyKey,wire,sizeof(wire),n));
  assert(!client.receive(now+10,toBuoy,shoreKey,res.data(),res.size(),set));
  req=raw(Frame(wire,wire+n)); assert(marineTime::respond(epoch+10,g,toShore,buoyKey,toBuoy,shoreKey,req.data(),req.size(),reply,sizeof(reply),m));
  res=raw(Frame(reply,reply+m)); assert(!client.receive(now+marineTime::requestTimeoutMs,toBuoy,shoreKey,res.data(),res.size(),set) && clock==epoch);
  assert(!client.due(now+marineTime::retryIntervalMs-1)); assert(client.due(now+marineTime::retryIntervalMs));
  now+=marineTime::retryIntervalMs; assert(client.request(now,b,toShore,buoyKey,wire,sizeof(wire),n));
  req=raw(Frame(wire,wire+n)); assert(marineTime::respond(epoch+11,g,toShore,buoyKey,toBuoy,shoreKey,req.data(),req.size(),reply,sizeof(reply),m)); res=raw(Frame(reply,reply+m));
  assert(!client.receive(now+100,toBuoy,shoreKey,res.data(),res.size(),[](uint32_t){return false;}));
  assert(!client.receive(now+101,toBuoy,shoreKey,res.data(),res.size(),set));
  assert(!client.due(now+100+marineTime::retryIntervalMs-1) && client.due(now+100+marineTime::retryIntervalMs));
  puts("Time synchronization tests: PASS (authenticated correlation, expiry, wraparound, failed clock set)");
}
