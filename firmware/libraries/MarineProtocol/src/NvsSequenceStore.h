#pragma once
#include "NvsCounterStore.h"

namespace marineCounter {

class NvsSequenceStore final : public NvsCounterStore {
public:
  NvsSequenceStore() : NvsCounterStore("seq_hi", UINT64_MAX) {}
};

}
