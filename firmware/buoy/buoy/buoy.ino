#include <Arduino.h>
#include <DHT.h>
#include <LittleFS.h>
#include <OneWire.h>
#include <DallasTemperature.h>

constexpr int waterSensorPin = 34;
constexpr int dhtPin = 27;
constexpr int waterTemperaturePin = 25;
constexpr int tdsPin = 35;
constexpr int radioRxPin = 16;
constexpr int radioTxPin = 17;

constexpr unsigned long nodeId = 1;
constexpr unsigned long waterIntervalMs = 500;
constexpr unsigned long recordIntervalMs = 2000;
constexpr size_t maxPacketBytes = 48;

constexpr char logPath[] = "/measurements.csv";
constexpr char csvHeader[] =
    "node_id,seq,elapsed_ms,water_adc,temperature_c,humidity_pct\n";

DHT dht(dhtPin, DHT11);
OneWire waterTemperatureBus(waterTemperaturePin);
DallasTemperature waterTemperatureSensor(&waterTemperatureBus);
unsigned long lastNewSensorReadMs = 0;

unsigned long lastWaterReadMs = 0;
unsigned long lastRecordMs = 0;
unsigned long lastSequence = 0;

int waterAdc = 0;
bool fsMounted = false;
bool loggingReady = false;

bool appendToLog(const char *data, size_t length) {
  File file = LittleFS.open(logPath, FILE_APPEND);
  if (!file) {
    return false;
  }

  const size_t written = file.write(
      reinterpret_cast<const uint8_t *>(data), length);
  file.close();

  return written == length;
}

bool prepareLog() {
  if (!LittleFS.exists(logPath)) {
    return appendToLog(csvHeader, sizeof(csvHeader) - 1);
  }

  File file = LittleFS.open(logPath, FILE_READ);
  if (!file) {
    return false;
  }

  const size_t fileSize = file.size();
  if (fileSize == 0) {
    file.close();
    return appendToLog(csvHeader, sizeof(csvHeader) - 1);
  }

  // Avoid appending a measurement to an incomplete previous row.
  if (!file.seek(fileSize - 1) || file.read() != '\n' || !file.seek(0)) {
    Serial.println("ERROR: CSV tail is incomplete. Use DUMP to inspect it.");
    file.close();
    return false;
  }

  while (file.available()) {
    const String line = file.readStringUntil('\n');
    unsigned long savedNode = 0;
    unsigned long savedSequence = 0;
    char elapsedStart = '\0';

    if (sscanf(line.c_str(), "%lu,%lu,%c",
               &savedNode, &savedSequence, &elapsedStart) == 3 &&
        savedNode == nodeId &&
        elapsedStart >= '0' && elapsedStart <= '9') {
      lastSequence = savedSequence;
    }
  }

  file.close();
  return true;
}

void startLogging(bool formatOnMountFailure) {
  fsMounted = LittleFS.begin(formatOnMountFailure);

  if (!fsMounted) {
    Serial.println("ERROR: LittleFS mount failed.");
    Serial.println("For first-time setup on an empty partition, send INIT.");
    return;
  }

  loggingReady = prepareLog();
  if (!loggingReady) {
    Serial.println("ERROR: Could not prepare measurements.csv.");
    return;
  }

  lastRecordMs = millis();
  Serial.printf("Logging ready. Last saved sequence: %lu\n", lastSequence);
}

void dumpLog() {
  if (!fsMounted) {
    Serial.println("ERROR: LittleFS is unavailable.");
    return;
  }

  File file = LittleFS.open(logPath, FILE_READ);
  if (!file) {
    Serial.println("ERROR: Could not open measurements.csv.");
    return;
  }

  uint8_t buffer[128];
  while (file.available()) {
    const size_t count = file.read(buffer, sizeof(buffer));
    if (count == 0) {
      break;
    }

    Serial.write(buffer, count);
  }

  file.close();
}

void handleSerialCommand() {
  if (!Serial.available()) {
    return;
  }

  String command = Serial.readStringUntil('\n');
  command.trim();

  if (command == "DUMP") {
    dumpLog();
  } else if (command == "INIT" && !fsMounted) {
    startLogging(true);
  }
}

size_t formatMeasurementPacket(char *packet, size_t capacity,
                               unsigned long sequence,
                               unsigned long elapsedMs,
                               int waterValue,
                               float temperature,
                               float humidity) {
  int length;

  if (isnan(temperature) || isnan(humidity)) {
    length = snprintf(packet, capacity, "%lu,%lu,%lu,%d,,",
                      nodeId, sequence, elapsedMs, waterValue);
  } else {
    length = snprintf(packet, capacity, "%lu,%lu,%lu,%d,%.1f,%.1f",
                      nodeId, sequence, elapsedMs, waterValue,
                      temperature, humidity);
  }

  if (length <= 0 || static_cast<size_t>(length) >= capacity) {
    return 0;
  }

  return static_cast<size_t>(length);
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);

  Serial2.begin(57600, SERIAL_8N1, radioRxPin, radioTxPin);

  dht.begin();
  startLogging(false);
  waterTemperatureSensor.begin();
  waterTemperatureSensor.setWaitForConversion(false);
  analogSetPinAttenuation(tdsPin, ADC_11db);

  waterTemperatureSensor.requestTemperatures();
  lastNewSensorReadMs = millis();
}

void loop() {
  handleSerialCommand();

  // Forward the red board's text responses to the USB Serial Monitor.
  while (Serial2.available() > 0) {
    Serial.write(static_cast<uint8_t>(Serial2.read()));
  }

  const unsigned long now = millis();

  if (now - lastNewSensorReadMs >= recordIntervalMs) {
    const float waterTemperature = waterTemperatureSensor.getTempCByIndex(0);
    const uint32_t tdsMillivolts = analogReadMilliVolts(tdsPin);

    waterTemperatureSensor.requestTemperatures();
    lastNewSensorReadMs = millis();

    if (waterTemperature == DEVICE_DISCONNECTED_C) {
      Serial.println("DS18B20 okunamadi");
    } else {
      Serial.printf("Su sicakligi: %.2f C\n", waterTemperature);
    }

    Serial.printf("TDS cikisi: %lu mV\n",
                  static_cast<unsigned long>(tdsMillivolts));
  }

  if (now - lastWaterReadMs >= waterIntervalMs) {
    lastWaterReadMs = now;
    waterAdc = analogRead(waterSensorPin);
  }

  if (!loggingReady || now - lastRecordMs < recordIntervalMs) {
    return;
  }

  lastRecordMs = now;

  const float humidity = dht.readHumidity();
  const float temperature = dht.readTemperature();
  const unsigned long nextSequence = lastSequence + 1;

  char packet[maxPacketBytes + 1];
  const size_t packetBytes = formatMeasurementPacket(
      packet, sizeof(packet), nextSequence, now,
      waterAdc, temperature, humidity);

  if (packetBytes == 0) {
    Serial.println("ERROR: Could not format measurement within 48 bytes.");
    return;
  }

  // The newline terminates the CSV row and frames the UART message.
  packet[packetBytes] = '\n';

  if (!appendToLog(packet, packetBytes + 1)) {
    loggingReady = false;
    Serial.println("ERROR: CSV write failed. Logging stopped.");
    return;
  }

  lastSequence = nextSequence;

  Serial.printf("Paket (%u bayt): ", static_cast<unsigned>(packetBytes));
  Serial.write(reinterpret_cast<const uint8_t *>(packet), packetBytes);
  Serial.println();

  Serial2.write(reinterpret_cast<const uint8_t *>(packet), packetBytes + 1);
}