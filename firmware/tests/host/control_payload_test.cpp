#include "ControlPayload.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main() {
  using namespace marineControl;
  uint8_t bytes[12]; const uint8_t golden[]={1,2,3,4,5,6,7,8,0x11,0x22,0x33,0x44};
  assert(encodeAck({UINT64_C(0x0102030405060708),0x11223344},bytes,sizeof(bytes)) && memcmp(bytes,golden,12)==0);
  Ack a={}; assert(decodeAck(bytes,12,a) && a.sequence==UINT64_C(0x0102030405060708) && a.measurementId==0x11223344);
  assert(!decodeAck(bytes,11,a) && !encodeAck({0,1},bytes,12) && !encodeAck({UINT64_MAX,1},bytes,12) && !encodeAck({1,0},bytes,12));
  TimeResponse t={}; assert(encodeTimeResponse({42,1704067200},bytes,12) && decodeTimeResponse(bytes,12,t) && t.requestSequence==42 && t.epoch==1704067200);
  assert(!encodeTimeResponse({42,0},bytes,12) && !decodeTimeResponse(bytes,13,t));
  assert(validLength(marinePacket::PacketType::TimeRequest,0) && !validLength(marinePacket::PacketType::TimeRequest,1));
  assert(validLength(marinePacket::PacketType::Ack,12) && !validLength(marinePacket::PacketType::Ack,0));
  puts("Control payload tests: PASS");
}
