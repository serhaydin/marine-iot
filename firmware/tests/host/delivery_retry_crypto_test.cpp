#include "DeliveryRetry.h"
#include "ReliabilityCryptoSupport.h"
#include <stdio.h>
using namespace marineTest;
using namespace marineDelivery;
int main() {
  Bytes storage; marineQueue::OfflineQueue queue(storage,20); assert(queue.begin()); assert(queue.enqueue(measurement(1)) && queue.enqueue(measurement(2)));
  Counter bs,gs; marineCounter::SequenceAllocator b(bs),g(gs); assert(b.begin() && g.begin());
  Delivery delivery; uint32_t now=UINT32_MAX-100;
  assert(delivery.poll(now,0,queue,b,toShore,buoyKey)==Poll::Send);
  Frame first(delivery.data(),delivery.data()+delivery.length()); const auto firstSequence=delivery.sequence(); assert(first.size()==56 && firstSequence==1);
  // Unsigned millis wrap and exact retransmission at every backoff boundary.
  for(unsigned i=1;i<=4;++i) {
    assert(delivery.poll(now+waitMs(i,0)-1,0,queue,b,toShore,buoyKey)==Poll::Waiting);
    now+=waitMs(i,0);
    const auto p=delivery.poll(now,0,queue,b,toShore,buoyKey);
    if(i<4) { assert(p==Poll::Send && Frame(delivery.data(),delivery.data()+delivery.length())==first); }
    else assert(p==Poll::CoolingDown && queue.pending()==2 && !delivery.length());
  }
  auto oldAck=raw(ackFrame(g,firstSequence,1));
  assert(!delivery.receiveAck(queue,toBuoy,shoreKey,oldAck.data(),oldAck.size()));
  assert(delivery.poll(now+cooldownMs-1,0,queue,b,toShore,buoyKey)==Poll::CoolingDown);
  now+=cooldownMs; assert(delivery.poll(now,0,queue,b,toShore,buoyKey)==Poll::Send && delivery.sequence()==2);
  Frame second(delivery.data(),delivery.data()+delivery.length()); assert(second!=first);
  assert(!delivery.receiveAck(queue,toBuoy,shoreKey,oldAck.data(),oldAck.size()));
  auto wrongId=raw(ackFrame(g,delivery.sequence(),2)); assert(!delivery.receiveAck(queue,toBuoy,shoreKey,wrongId.data(),wrongId.size()));
  auto right=raw(ackFrame(g,delivery.sequence(),1)); auto corrupt=right; corrupt.at(marinePacket::headerSize + marineControl::ackSize)^=1;
  assert(!delivery.receiveAck(queue,toBuoy,shoreKey,corrupt.data(),corrupt.size()));
  assert(!delivery.receiveAck(queue,toBuoy,otherKey,right.data(),right.size()));
  assert(delivery.receiveAck(queue,toBuoy,shoreKey,right.data(),right.size()) && queue.pending()==1);
  assert(!delivery.receiveAck(queue,toBuoy,shoreKey,right.data(),right.size()));
  assert(delivery.poll(now,500,queue,b,toShore,buoyKey)==Poll::Send && delivery.sequence()==3);
  assert(delivery.poll(now+2499,500,queue,b,toShore,buoyKey)==Poll::Waiting);
  assert(delivery.poll(now+2500,500,queue,b,toShore,buoyKey)==Poll::Send);
  auto secondAck=raw(ackFrame(g,3,2)); storage.failure=Bytes::Partial;
  assert(!delivery.receiveAck(queue,toBuoy,shoreKey,secondAck.data(),secondAck.size()) && !queue.ready());
  storage.failure=Bytes::None;
  marineQueue::OfflineQueue rebooted(storage,20); assert(rebooted.begin(marineStorage::Recovery::TrimPartialTail) && rebooted.pending()==1);
  marineCounter::SequenceAllocator restarted(bs); assert(restarted.begin()); Delivery d2;
  assert(d2.poll(now,0,rebooted,restarted,toShore,buoyKey)==Poll::Send && d2.sequence()==257);
  assert(!d2.receiveAck(rebooted,toBuoy,shoreKey,secondAck.data(),secondAck.size()));
  auto fresh=raw(ackFrame(g,257,2)); assert(d2.receiveAck(rebooted,toBuoy,shoreKey,fresh.data(),fresh.size()) && !rebooted.pending());
  puts("Delivery retry tests: PASS (wraparound, identical retries, cooldown, stale ACK, torn queue write)");
}
