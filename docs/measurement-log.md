# Measurement journal record v1

**Implementation update:** `MeasurementJournal.h` and `DurableJournal.h` now
provide a portable durable journal; `ReceptionLedger.h` uses records as
sequence receipts and logical CSV export suppresses duplicate measurements.
See [reliable transport](reliable-transport.md) for the current software
contract and [device handoff](secure-device-integration.md) for pending
physical integration. The record format below is unchanged.

## Scope

`MeasurementLogRecord.h` defines a fixed-size binary record for the gateway's
accepted freshwater DATA measurements. The codec does not write files. The
active buoy and gateway sketches are unchanged. The buoy's offline
queue is a separate lifecycle: it can contain measurements before a sequence
number is assigned. This record is not intended to replace that queue.

Only DATA that has passed authentication, routing checks, semantic validation
and the receiver's freshness/deduplication policy may be appended. These
policies and durable append are implemented in the portable service layer.
The codec checks structural fields only; it cannot prove that the caller
performed authentication.

## Binary layout

All multi-byte integers are big-endian. No native structure padding is stored.

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 2 | Magic, ASCII ML (4D 4C) |
| 2 | 1 | Journal version, 1 |
| 3 | 4 | Configured network ID |
| 7 | 15 | Authenticated outer DATA header |
| 22 | 23 | Decoded profile-1 measurement payload, serialized again |
| 45 | 4 | CRC-32/ISO-HDLC of bytes 0 through 44 |

Total: 49 bytes. The record retains source, destination, key ID, sequence,
measurement ID, timestamp, time status and sensor values/statuses. The tag
and ciphertext are not retained. Measurements are plaintext at rest; no
storage confidentiality or cryptographic tamper protection is claimed.
CRC-32 detects accidental corruption, not deliberate modification. It uses
reflected polynomial 0xEDB88320, initial and final XOR 0xFFFFFFFF; the check
value for ASCII 123456789 is 0xCBF43926.

## Recovery and durability requirements

A file reader must accept only complete, validated records and distinguish
end-of-file from I/O errors. A partial or corrupt tail must not be treated as
a committed record or silently skipped. Before appending after an interrupted
write, recovery must establish a safe valid boundary or fail closed. Do not
format, truncate or erase automatically on an unexpected corruption or
mount error. Portable recovery and capacity checks are implemented. Actual ESP32 filesystem
validation, retention and power-loss tests remain pending. A successful record encode or CRC check is
not evidence of durable storage. The ACK path waits for durable acceptance. Fresh sequences for repackaged
measurements can add receipt records, but not additional logical CSV rows.

At one measurement per buoy every 15 minutes, two buoys generate 192 records
per day (9,408 bytes/day before filesystem overhead). At the demo interval of
2 seconds, two buoys generate 86,400 records/day (4,233,600 bytes/day). Storage
capacity and retention must therefore be specified before continuous logging.

## Verification

Host tests use a fixed golden record independently calculated with standard
CRC32, round-trip serialization, invalid lengths and structural fields,
identifier boundaries, unchanged outputs on failure and all 392 single-bit
corruptions of a 49-byte record. They do not test real flash, filesystem
atomicity, replay prevention, malicious storage edits or sensor calibration.
