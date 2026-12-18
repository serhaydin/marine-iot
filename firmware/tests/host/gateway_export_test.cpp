#include "GatewayExport.h"
#include "ReceptionLedger.h"
#include "ReliabilityTestSupport.h"
#include <string>
#include <stdio.h>
using namespace marineTest;
struct Sink { std::string text; size_t calls=0, failAt=0; bool write(const char* p,size_t n) { if(++calls==failAt)return false; text.append(p,n); return true; } };
int main() {
  Bytes b; marineLog::Journal j(b,20); assert(j.begin());
  assert(marineReliability::shouldAck(marineReliability::accept(j,record(1,1))));
  assert(marineReliability::shouldAck(marineReliability::accept(j,record(2,1))));
  assert(marineReliability::shouldAck(marineReliability::accept(j,record(1,1,2))));
  auto r=record(3,2); r.measurement.temperatureCentiC=-123; assert(marineReliability::shouldAck(marineReliability::accept(j,r)));
  Sink s; assert(marineGateway::exportCsv(j,s) && s.calls==4);
  assert(s.text.find("123,1,99,1,1,1,1704067200,1,0,2550,0,123,4,3300,4,2850\n")!=std::string::npos);
  assert(s.text.find("123,1,99,1,2,1,")==std::string::npos);
  assert(s.text.find(",-123,")!=std::string::npos);
  Sink fail; fail.failAt=3; assert(!marineGateway::exportCsv(j,fail));
  puts("Gateway CSV export tests: PASS (logical deduplication, sink failure)");
}
