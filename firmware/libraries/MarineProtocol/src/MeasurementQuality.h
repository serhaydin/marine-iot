#pragma once

#include <math.h>
#include "MeasurementPayload.h"

namespace marinePayload {

enum SensorStatus : uint8_t {
  Valid = 0,
  Disconnected = 1,
  OutOfRange = 2,
  Timeout = 3,
  NotCalibrated = 4,
  InvalidReading = 5
};

enum SensorIndex : uint8_t {
  Temperature = 0,
  WaterLevel = 1,
  Ph = 2,
  Turbidity = 3
};

inline void setTemperature(Measurement& m, float celsius) {
  m.temperatureCentiC = 0;

  if (!isfinite(celsius)) {
    m.status[Temperature] = InvalidReading;
  } else if (celsius == -127.0f) {
    m.status[Temperature] = Disconnected;
  } else if (celsius < -55.0f || celsius > 125.0f) {
    m.status[Temperature] = OutOfRange;
  } else {
    m.temperatureCentiC =
        static_cast<int16_t>(lroundf(celsius * 100.0f));
    m.status[Temperature] = Valid;
  }
}

inline void setWaterLevel(Measurement& m, int adc) {
  m.waterLevelAdc = 0;

  if (adc < 0 || adc > 4095) {
    m.status[WaterLevel] = OutOfRange;
  } else {
    m.waterLevelAdc = static_cast<uint16_t>(adc);
    m.status[WaterLevel] = Valid;
  }
}

inline void setRawVoltage(uint32_t mv, uint16_t& value,
                          uint8_t& status) {
  value = 0;

  if (mv > UINT16_MAX) {
    status = OutOfRange;
  } else {
    value = static_cast<uint16_t>(mv);
    status = NotCalibrated;
  }
}

inline void setSensorRecords(Measurement& m, float temperatureC,
                             int waterLevelAdc, uint32_t phMv,
                             uint32_t turbidityMv) {
  setTemperature(m, temperatureC);
  setWaterLevel(m, waterLevelAdc);
  setRawVoltage(phMv, m.phMv, m.status[Ph]);
  setRawVoltage(turbidityMv, m.turbidityMv, m.status[Turbidity]);
}

}
