#include <Arduino.h>
#include "HardwareConfig.h"
#include "Radio.h"

namespace radio {

void begin() {
  Serial2.begin(hw::radioBaud, SERIAL_8N1,
                hw::radioRxPin, hw::radioTxPin);
}

size_t send(const uint8_t* data, size_t length) {
  return Serial2.write(data, length);
}

}
