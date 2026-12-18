#pragma once
#include "MeasurementQuality.h"

namespace marinePayload {
// v1 policy: zero means unknown; manual and gateway-synchronized time are
// distinguished. A valid epoch does not prove wall-clock accuracy.
enum TimeStatus : uint8_t { TimeUnknown = 0, TimeManual = 1, TimeSynchronized = 2 };
constexpr uint32_t minEpoch = UINT32_C(1704067200);
inline bool validEpoch(uint32_t epoch) { return epoch >= minEpoch; }
inline bool validMeasurement(const Measurement& m) {
  if (!m.measurementId || (m.timeStatus == TimeUnknown ? m.timestamp != 0 :
      (m.timeStatus != TimeManual && m.timeStatus != TimeSynchronized) || !validEpoch(m.timestamp))) return false;
  const int32_t values[] = {m.temperatureCentiC, m.waterLevelAdc, m.phMv, m.turbidityMv};
  for (size_t i = 0; i < 4; ++i) {
    const uint8_t s = m.status[i];
    if (s > InvalidReading) return false;
    if (s == Valid) {
      if (i == Temperature && (values[i] < -5500 || values[i] > 12500)) return false;
      if (i == WaterLevel && values[i] > 4095) return false;
      if (i == Ph || i == Turbidity) return false; // raw profile, not calibrated
    } else if (s == NotCalibrated) {
      if (i != Ph && i != Turbidity) return false;
    } else if (values[i] != 0) return false;
  }
  return true;
}
inline bool sameMeasurement(const Measurement& a, const Measurement& b) {
  uint8_t x[size], y[size];
  if (!encode(a, x, sizeof(x)) || !encode(b, y, sizeof(y))) return false;
  for (size_t i = 0; i < size; ++i) if (x[i] != y[i]) return false;
  return true;
}
}
