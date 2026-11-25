#include <Arduino.h>
#include <DHT.h>
#include <LittleFS.h>

//test satırı
volatile uint32_t rxEdgeCount = 0;

constexpr int waterSensorPin = 34;
constexpr int dhtPin = 27;

constexpr unsigned long nodeId = 1;
constexpr unsigned long waterIntervalMs = 500;
constexpr unsigned long recordIntervalMs = 2000;
constexpr size_t maxPacketBytes = 48;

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

  // Avoid joining a new measurement to an incomplete previous row.
  if (!file.seek(fileSize - 1) || file.read() != '\n' || !file.seek(0)) {
    Serial.println("ERROR: CSV tail is incomplete. Use DUMP to inspect it.");
    file.close();
    return false;
  }

  // Recover this node's last saved sequence after a restart.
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

  //alttaki test bloğu
  if (command == "SYNC") {
  const uint8_t syncRequest[] = {0x30, 0x20};
  Serial2.write(syncRequest, sizeof(syncRequest));
  return;
  }

  //alttaki blok test bloğu
  if (command == "EDGES") {
  Serial.printf("RX2 edges: %lu\n", static_cast<unsigned long>(rxEdgeCount));
  return;
  }

  //alttaki blok test bloğu RX2 receiveliyor mu testi
  if (command == "TEST") {
  Serial.println("TEST komutu alindi");
  Serial2.println("RX2_TEST_OK");
  return;
  }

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

  // snprintf reports the required length even if it truncates the text.
  if (length <= 0 || static_cast<size_t>(length) >= capacity) {
    return 0;
  }

  return static_cast<size_t>(length);
}

//test bloğu alttaki
void IRAM_ATTR countRxEdge() {
  ++rxEdgeCount;
}

void setup() {
  Serial.begin(115200);
  //16 is RX2 pin, 17 is TX2 pin on ESP32
  Serial2.begin(57600, SERIAL_8N1, 16, 17);

  //test satırı alttaki
  attachInterrupt(digitalPinToInterrupt(16), countRxEdge, CHANGE);

  Serial.setTimeout(100);
  dht.begin();

  // Normal boot preserves the existing filesystem.
  startLogging(false);
}

void loop() {
  handleSerialCommand();

  while (Serial2.available() > 0) {
  Serial.printf("[RX2] 0x%02X\n", static_cast<unsigned>(Serial2.read()));
  }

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

  // One extra byte holds the C string terminator during formatting.
  char packet[maxPacketBytes + 1];
  const size_t packetBytes = formatMeasurementPacket(
      packet, sizeof(packet), nextSequence, now,
      waterAdc, temperature, humidity);

  if (packetBytes == 0) {
    Serial.println("ERROR: Could not format measurement within 48 bytes.");
    return;
  }

  // In the CSV file each payload is followed by one newline.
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
}
