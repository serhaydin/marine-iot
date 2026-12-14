#pragma once

#include <Arduino.h>

namespace hw {

constexpr int radioRxPin = 16;
constexpr int radioTxPin = 17;

constexpr uint32_t usbBaud = 115200;
constexpr uint32_t radioBaud = 9600;
constexpr uint32_t heartbeatIntervalMs = 2000;

}
