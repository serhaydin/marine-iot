#include "GatewayService.h"
#include "ReliabilityCryptoSupport.h"
#include <string>
#include <stdio.h>
#include <algorithm>
using namespace marineTest;
using namespace marineApp;
struct Sink { std::string s; bool write(const char* p,size_t n){s.append(p,n);return true;} };
struct Link {
  Frame frame;
  bool operator()(const uint8_t* p,size_t n) {frame.assign(p,p+n);return true;}
};
template<class Gateway> RxResult toGateway(Gateway& g,const Frame& wire,uint32_t now,Frame& response) {
  RxResult result=RxResult::Pending; response.clear();
  for(auto b:wire) result=g.push(b,now,1704067300,[&](const uint8_t* p,size_t n){response.assign(p,p+n);return true;});
  return result;
}
RxResult toNode(BuoyService& b,const Frame& wire,uint32_t now,uint32_t& clock) {
  RxResult result=RxResult::Pending;
  for(auto c:wire) result=b.push(c,now,[&](uint32_t epoch){clock=epoch;return true;});
  return result;
}
int main() {
  Counter bs1,bs2,gs,mi1,mi2; Bytes qd1,qd2,gd;
  const marineCrypto::Key b2key={31,32,33},g2key={41,42,43};
  const marineSecure::Route toG2={123,2,99,1},toB2={123,99,2,2};
  const Peer peers[2]={{toShore,toBuoy,&buoyKey,&shoreKey},{toG2,toB2,&b2key,&g2key}};
  uint32_t clock1=0,clock2=0; Frame w1,w2,reply,oldData;
  auto send1=[&](const uint8_t* p,size_t n){w1.assign(p,p+n);return true;};
  auto send2=[&](const uint8_t* p,size_t n){w2.assign(p,p+n);return true;};
  {
    marineCounter::SequenceAllocator b1(bs1),b2(bs2),gseq(gs);
    marineCounter::MeasurementAllocator ids1(mi1),ids2(mi2);
    assert(b1.begin()&&b2.begin()&&gseq.begin()&&ids1.begin()&&ids2.begin());
    marineQueue::OfflineQueue q1(qd1,32),q2(qd2,32); assert(q1.begin()&&q2.begin());
    marineLog::Journal j(gd,100); assert(j.begin());
    BuoyService a(q1,ids1,b1,toShore,buoyKey,toBuoy,shoreKey), b(q2,ids2,b2,toG2,b2key,toB2,g2key);
    GatewayService<2> gateway(j,gseq,peers); assert(a.ready()&&b.ready()&&gateway.ready());
    assert(a.enqueueSample(measurement(999))&&b.enqueueSample(measurement(999)));
    // First poll synchronizes both nodes; identical local ID is legal per source.
    assert(a.poll(0,0,send1)==TxResult::Sent && w1.size()==33);
    assert(toGateway(gateway,w1,0,reply)==RxResult::Accepted && toNode(a,reply,10,clock1)==RxResult::Accepted);
    assert(toGateway(gateway,w1,1,reply)==RxResult::Ignored && reply.empty());
    assert(b.poll(10,0,send2)==TxResult::Sent && w2.size()==33);
    assert(toGateway(gateway,w2,10,reply)==RxResult::Accepted && toNode(b,reply,20,clock2)==RxResult::Accepted);
    assert(clock1==1704067300&&clock2==clock1);
    assert(a.poll(100,0,send1)==TxResult::Sent && w1.size()==56); oldData=w1;
    assert(toGateway(gateway,w1,110,reply)==RxResult::Accepted && j.count()==1);
    // Drop ACK; other buoy succeeds, then first buoy retries exact frame.
    assert(b.poll(200,0,send2)==TxResult::Sent && toGateway(gateway,w2,210,reply)==RxResult::Accepted);
    assert(toNode(b,reply,220,clock2)==RxResult::Accepted && q2.pending()==0 && j.count()==2);
    assert(toNode(a,reply,220,clock1)==RxResult::Rejected && q1.pending()==1);
    assert(a.poll(2100,0,send1)==TxResult::Sent && w1==oldData);
    assert(toGateway(gateway,w1,2110,reply)==RxResult::Accepted && j.count()==2);
    // Lost ACK again, then all nodes reboot. The queue item must survive.
    assert(q1.pending()==1);
  }
  {
    marineCounter::SequenceAllocator b1(bs1),b2(bs2),gseq(gs);
    marineCounter::MeasurementAllocator ids1(mi1),ids2(mi2); assert(b1.begin()&&b2.begin()&&gseq.begin()&&ids1.begin()&&ids2.begin());
    marineQueue::OfflineQueue q1(qd1,32),q2(qd2,32); assert(q1.begin()&&q2.begin()&&q1.pending()==1&&q2.pending()==0);
    marineLog::Journal j(gd,100); assert(j.begin()&&j.count()==2);
    BuoyService a(q1,ids1,b1,toShore,buoyKey,toBuoy,shoreKey), b(q2,ids2,b2,toG2,b2key,toB2,g2key);
    GatewayService<2> gateway(j,gseq,peers);
    assert(a.poll(0,0,send1)==TxResult::Sent && toGateway(gateway,w1,0,reply)==RxResult::Accepted && toNode(a,reply,10,clock1)==RxResult::Accepted);
    assert(a.poll(100,0,send1)==TxResult::Sent && w1!=oldData);
    assert(toGateway(gateway,w1,110,reply)==RxResult::Accepted && j.count()==3);
    assert(toNode(a,reply,120,clock1)==RxResult::Accepted && q1.pending()==0);
    // Old exact DATA is now outside the 128-sequence window.
    assert(toGateway(gateway,oldData,121,reply)==RxResult::Rejected&&reply.empty());
    assert(a.enqueueSample(measurement(0)) && a.poll(200,0,send1)==TxResult::Sent);
    // Simulate failure to append a full record; no ACK; on recovery retry.
    gd.failure=Bytes::Before;
    assert(toGateway(gateway,w1,210,reply)==RxResult::StorageError&&reply.empty()&&q1.pending()==1&&!j.ready());
    gd.failure=Bytes::None;
    marineLog::Journal recovered(gd,100); assert(recovered.begin()); GatewayService<2> newGateway(recovered,gseq,peers);
    assert(a.poll(2200,0,send1)==TxResult::Sent&&toGateway(newGateway,w1,2210,reply)==RxResult::Accepted);
    assert(toNode(a,reply,2220,clock1)==RxResult::Accepted && q1.pending()==0);
    Sink sink; assert(newGateway.exportCsv(sink) && std::count(sink.s.begin(),sink.s.end(),'\n')==4);
    assert(recovered.count()==4); // 3 logical measurements, 4 sequence receipts
    // Reject unknown node / wrong directional key.
    auto unknown=w1; auto rawUnknown=raw(unknown); rawUnknown[2]=3;
    uint8_t wire[marinePacket::maxWireSize]; size_t len=0; assert(marineCobs::encode(rawUnknown.data(),rawUnknown.size(),wire,sizeof(wire),len));
    assert(toGateway(newGateway,Frame(wire,wire+len),2300,reply)==RxResult::Rejected && reply.empty());
  }
  puts("Two-buoy integration tests: PASS (lost ACK, retry, reboot, dedup, storage failure, clock, export)");
}
