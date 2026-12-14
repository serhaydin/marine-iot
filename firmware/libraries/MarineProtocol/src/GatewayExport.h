#pragma once
#include "DuplicateDetection.h"
#include <stdio.h>
#include <inttypes.h>

namespace marineGateway {
// Export a fixed snapshot of the journal under a serialized owner. Each
// logical identity appears once, in its first accepted order. Receipt scan
// is O(N^2), intended for a bounded demo journal, not production analytics.
// Sink must report failures; partial external exports may need restarting.
template<class Sink>
bool exportCsv(marineLog::Journal& journal, Sink& sink) {
  if (!journal.ready()) return false;
  const char columns[] = "network_id,source_id,destination_id,key_id,sequence,measurement_id,timestamp,time_status,temperature_status,temperature_centi_c,water_level_status,water_level_adc,ph_status,ph_mv,turbidity_status,turbidity_mv\n";
  if (!sink.write(columns, sizeof(columns) - 1)) return false;
  const size_t count = journal.count();
  for (size_t i = 0; i < count; ++i) {
    marineLog::Record r = {};
    if (!journal.get(i, r) || !marinePayload::validMeasurement(r.measurement)) return false;
    const auto duplicate = marineReliability::findMeasurement(journal, r, i);
    if (duplicate == marineReliability::Duplicate::Identical) continue;
    if (duplicate != marineReliability::Duplicate::New) return false;
    const auto& h = r.header; const auto& m = r.measurement;
    char row[256];
    const int n = snprintf(row, sizeof(row), "%" PRIu32 ",%u,%u,%u,%" PRIu64 ",%" PRIu32 ",%" PRIu32 ",%u,%u,%d,%u,%u,%u,%u,%u,%u\n",
        r.networkId, unsigned(h.sourceId), unsigned(h.destinationId), unsigned(h.keyId), h.sequence,
        m.measurementId, m.timestamp, unsigned(m.timeStatus), unsigned(m.status[0]), int(m.temperatureCentiC),
        unsigned(m.status[1]), unsigned(m.waterLevelAdc), unsigned(m.status[2]), unsigned(m.phMv),
        unsigned(m.status[3]), unsigned(m.turbidityMv));
    if (n < 0 || size_t(n) >= sizeof(row) || !sink.write(row, size_t(n))) return false;
  }
  return true;
}
}
