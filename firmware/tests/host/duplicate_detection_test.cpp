#include "DuplicateDetection.h"
#include "ReliabilityTestSupport.h"
#include <stdio.h>
using namespace marineTest;
using namespace marineReliability;
int main() {
  Bytes store; marineLog::Journal j(store, 16); assert(j.begin());
  auto r = record(1,1);
  assert(validMeasurement(r.measurement));
  assert(findMeasurement(j,r,j.count()) == Duplicate::New && j.append(r));
  assert(findMeasurement(j,record(5,1),j.count()) == Duplicate::Identical);
  assert(findMeasurement(j,record(5,1,2),j.count()) == Duplicate::New);
  assert(findMeasurement(j,record(5,1,1,2),j.count()) == Duplicate::Identical);
  auto changed = r; changed.measurement.temperatureCentiC++;
  assert(findMeasurement(j,changed,j.count()) == Duplicate::Conflict);
  changed = r; changed.networkId++;
  assert(findMeasurement(j,changed,j.count()) == Duplicate::New);
  assert(findMeasurement(j,r,2) == Duplicate::StorageError);
  auto m = r.measurement; m.measurementId = 0; assert(!marinePayload::validMeasurement(m));
  m = r.measurement; m.timeStatus = 0; assert(!marinePayload::validMeasurement(m)); m.timestamp = 0; assert(marinePayload::validMeasurement(m));
  m = r.measurement; m.status[0] = marinePayload::Disconnected; assert(!marinePayload::validMeasurement(m)); m.temperatureCentiC = 0; assert(marinePayload::validMeasurement(m));
  m = r.measurement; m.status[2] = marinePayload::Valid; assert(!marinePayload::validMeasurement(m));
  m = r.measurement; m.waterLevelAdc = 4096; assert(!marinePayload::validMeasurement(m));
  store.failRead = true; assert(findMeasurement(j,r,1) == Duplicate::StorageError);
  puts("Duplicate and semantic validation tests: PASS");
}
