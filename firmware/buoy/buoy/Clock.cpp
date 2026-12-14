#include "Clock.h"
#include <sys/time.h>
#include <time.h>

namespace {

bool clockReady = false;
constexpr uint64_t minimumEpoch = 1704067200ULL;

}

namespace buoyClock {

bool isValidEpoch(uint64_t epoch) {
  return epoch >= minimumEpoch && epoch <= UINT32_MAX;
}

bool setEpoch(uint64_t epoch) {
  if (!isValidEpoch(epoch)) {
    return false;
  }

  timeval current = {};
  current.tv_sec = static_cast<time_t>(epoch);

  clockReady = settimeofday(&current, nullptr) == 0;
  return clockReady;
}

bool ready() {
  return clockReady;
}

unsigned long now() {
  return clockReady
      ? static_cast<unsigned long>(time(nullptr))
      : 0UL;
}

}
