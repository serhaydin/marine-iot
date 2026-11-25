#include <DHT.h>
#include <LittleFS.h>

constexpr int waterSensorPin = 34;
constexpr int dhtPin = 27;
constexpr unsigned long waterIntervalMs = 500;
constexpr unsigned long recordIntervalMs = 2000;
constexpr unsigned long nodeId = 1;

constexpr char logPath[] = "/measurements.csv";
constexpr char csvHeader[] =
    "node_id,seq,elapsed_ms,water_adc,temperature_c,humidity_pct\n";

DHT dht(dhtPin, DHT11);

unsigned long lastWaterReadMs = 0;
unsigned long lastRecordMs = 0;
unsigned long lastSequence = 0;
int waterAdc = 0;
bool fsMounted = false;
bool loggingReady = false;

bool appendToLog(const char *line) {
  File file = LittleFS.open(logPath, FILE_APPEND);
  if (!file) {
    return false;
  }

  const size_t written = file.print(line);
  file.close();
  return written == strlen(line);
}

bool prepareLog() {
  if (!LittleFS.exists(logPath)) {
    return appendToLog(csvHeader);
  }

  File file = LittleFS.open(logPath, FILE_READ);
  if (!file) {
    return false;
  }

  const size_t fileSize = file.size();
  if (fileSize == 0) {
    file.close();
    return appendToLog(csvHeader);
  }

  if (!file.seek(fileSize - 1) || file.read() != '\n' || !file.seek(0)) {
    Serial.println("ERROR: CSV tail is incomplete. Use DUMP to read the file.");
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
    Serial.println("ERROR: Could not prepare the CSV log.");
    return;
  }

  lastRecordMs = millis();
  Serial.printf("Logging ready. Last saved sequence: %lu\n", lastSequence);
}

void handleSerialCommand() {
  if (!Serial.available()) {
    return;
  }

  String command = Serial.readStringUntil('\n');
  command.trim();

  if (command == "INIT" && !fsMounted) {
    startLogging(true);
  }

  if (command == "DUMP") {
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
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  dht.begin();
  startLogging(false);
}

void loop() {
  handleSerialCommand();
  const unsigned long now = millis();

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
  char row[96];

  if (isnan(temperature) || isnan(humidity)) {
    snprintf(row, sizeof(row), "%lu,%lu,%lu,%d,,\n",
             nodeId, nextSequence, now, waterAdc);
  } else {
    snprintf(row, sizeof(row), "%lu,%lu,%lu,%d,%.1f,%.1f\n",
             nodeId, nextSequence, now, waterAdc, temperature, humidity);
  }

  if (appendToLog(row)) {
    lastSequence = nextSequence;
  } else {
    loggingReady = false;
    Serial.println("ERROR: CSV write failed. Logging stopped.");
  }
}