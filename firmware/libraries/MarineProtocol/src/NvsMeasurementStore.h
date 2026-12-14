#pragma once
#include "NvsCounterStore.h"
#include "MeasurementAllocator.h"

namespace marineCounter {

class NvsMeasurementStore final : public NvsCounterStore {
public:
  NvsMeasurementStore() : NvsCounterStore("meas_hi", measurementMaxExclusive) {}
};

}
