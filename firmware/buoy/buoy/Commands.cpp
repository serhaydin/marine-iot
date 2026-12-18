#include <Arduino.h>
#include <stdlib.h>

#include "Commands.h"
#include "Storage.h"
#include "Clock.h"

namespace commands {

void poll() {
  if (!Serial.available()) {
    return;
  }

  String command = Serial.readStringUntil('\n');
  command.trim();

  if (command == "DUMP") {
    storage::dump(Serial);
    return;
  }

  if (command.startsWith("TIME ")) {
    const char* value = command.c_str() + 5;
    char* end = nullptr;
    const unsigned long long epoch = strtoull(value, &end, 10);

    if (*value < '0' || *value > '9' || *end != '\0' ||
        !buoyClock::isValidEpoch(epoch)) {
      Serial.println("Kullanim: TIME <Unix saniyesi>");
      return;
    }

    const bool success = buoyClock::setEpoch(epoch);
    Serial.println(success ? "Saat ayarlandi." : "Saat ayarlanamadi.");
  }
}

}
