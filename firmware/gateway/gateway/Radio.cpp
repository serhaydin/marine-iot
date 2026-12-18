#include <Arduino.h>
#include "HardwareConfig.h"
#include "Radio.h"

namespace radio {

void begin() {
  Serial2.begin(hw::radioBaud, SERIAL_8N1,
                hw::radioRxPin, hw::radioTxPin);
}

int available() {
  return Serial2.available();
}

int readByte() {
  return Serial2.read();
}

}
