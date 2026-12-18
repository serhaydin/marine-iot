#pragma once

#include <Arduino.h>

namespace hw {

constexpr int waterTemperaturePin = 25;
constexpr int waterLevelPin = 34;
constexpr int phPin = 33;
constexpr int turbidityPin = 32;

constexpr int radioRxPin = 16;
constexpr int radioTxPin = 17;

constexpr uint32_t usbBaud = 115200;
constexpr uint32_t radioBaud = 9600;
constexpr uint32_t sampleIntervalMs = 2000;

}
