#include "Storage.h"
#include <LittleFS.h>

namespace {

constexpr char logPath[] = "/buoy-packets.log";
bool loggingReady = false;

}

namespace storage {

bool begin() {
  loggingReady = LittleFS.begin(false);
  return loggingReady;
}

bool ready() {
  return loggingReady;
}

bool append(const uint8_t* data, size_t length) {
  if (!loggingReady) {
    return false;
  }

  File file = LittleFS.open(logPath, FILE_APPEND);

  if (!file || file.write(data, length) != length) {
    loggingReady = false;
  }

  if (file) {
    file.close();
  }

  return loggingReady;
}

void dump(Print& output) {
  if (!loggingReady) {
    output.println("LittleFS logu kullanilamiyor.");
    return;
  }

  File file = LittleFS.open(logPath, FILE_READ);

  if (!file) {
    output.println("Henuz paket kaydi yok.");
    return;
  }

  uint8_t buffer[128];
  size_t bytesRead;

  while ((bytesRead = file.read(buffer, sizeof(buffer))) > 0) {
    output.write(buffer, bytesRead);
  }

  file.close();
}

}
