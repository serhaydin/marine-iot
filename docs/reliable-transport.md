# Reliable secure transport, stages 7-14

## Status and scope

The software layers in this document extend the existing 56-byte secure DATA
frame and 49-byte measurement journal record. The active buoy/gateway Arduino
sketches are deliberately unchanged. The portable service classes connect
packet authentication, persistent counters, durable journals, queue, replay,
ACK, retry, time synchronization and CSV export. ESP32-specific wiring,
provisioning, compilation and physical tests are the next integration stage.
No new cryptographic primitive, real key, automatic partition erase or cloud
credential is introduced here. All processing is single-owner/serialized.

## 7. Durable logging

`ByteStore` is a storage contract. `append`, `truncate` and `sync` must report
success only after the operation is durable. `Journal<Codec>` checks the size
and every complete record at startup, syncs visible contents before accepting
them, verifies append size and contents, and disables itself after an I/O or
ambiguous mutation failure. Reopening must run recovery again. A full invalid
record, read error or unexpected capacity is a fault, not an empty journal.

Strict recovery is the default. The explicit `TrimPartialTail` policy may
truncate only an incomplete final record after all complete records pass
structural validation; use it only under the single append-writer failure model.
It never discards a full invalid record. The Linux-tested POSIX adapter opens
an existing regular file, uses explicit offset reads, `fsync`, and `ftruncate`.
It also provides a separate exclusive creation operation for provisioning;
creation and the parent directory entry must be proven durable before use.
Do not auto-create a missing provisioned file. ESP32 LittleFS/VFS support for
these operations, partition layout, full-disk behavior and power-loss recovery
must be tested on the installed Arduino core. Do not call `LittleFS.begin(true)`
or format a failed mount. A successful host fsync is not a hardware guarantee.

## 8. Semantic validation and logical deduplication

The profile-1 payload stays 23 bytes. `MeasurementValidation.h` defines
TimeUnknown=0 (timestamp must be zero), TimeManual=1 and TimeSynchronized=2
(both require Unix seconds >= 2024-01-01). Invalid status codes are rejected.
Temperature marked Valid must be in [-5500,12500] centi-degrees, water level
Valid must be in [0,4095], and pH/turbidity are raw mV with NotCalibrated status.
Failed statuses require a zero placeholder. This is structural/semantic
validation, not physical sensor calibration. The caller sets the correct
clock status and must not claim synchronization when the clock is not trusted.

Logical identity is (network ID, source ID, measurement ID), independent of
key ID and packet sequence. The same identity and same serialized payload is
an identical logical measurement; differing contents are a conflict and are
not acknowledged. Repackaging must never update the timestamp or sensor values.
Never reset a measurement counter under an existing identity. Replacement
requires preservation of the counter or a new provisioned node identity.

## 9. Replay and the durable reception ledger

Each trusted incoming (network, source, destination, key ID) DATA stream has
a 128-sequence sliding window. The window is reconstructed by scanning the
49-byte receipt journal in append order, not by maintaining a separate flash
bitmap that could become inconsistent with measurement storage. It advances
only after an authenticated, semantically valid, accepted DATA receipt is
committed. Reserved gaps are allowed; unseen out-of-order DATA within the
window is allowed. Sequence 0 and UINT64_MAX are rejected by the secure codec.

A fresh sequence and new logical ID adds one receipt; a fresh sequence with
an identical existing logical ID adds a receipt too, because its sequence
must become durable before an ACK. The logical export suppresses these extra
receipts. The exact same authenticated sequence inside the window can receive
another ACK without a new append. An old sequence beyond the window receives
no ACK, even if its measurement was delivered earlier. The sender can later
repackage the same immutable queued measurement with a fresh sequence.
A reused sequence with different measurement contents is rejected.

This scheme protects DATA only. ACK and TIME_RESPONSE are bound to a unique
outstanding request; TIME_REQUEST does not modify trusted measurement state.
The journal is security state: do not truncate or rotate it while its replay
or deduplication domain remains active. A CRC is not a MAC, and old snapshots
or malicious flash edits are not detectable by this code. Retention/checkpoint
migration must preserve replay and logical-ID history before records can be
retired. Reusing an old key ID with a reset counter is not supported.

## 10. Persistent offline queue

A separate 31-byte operation journal stores plaintext logical measurements
before packet allocation. Each entry has magic MQ (2 bytes), version (1),
operation (1: enqueue, 2: delivered), profile-1 payload (23), and CRC32 (4).
IDs increase strictly. A delivery tombstone records the immutable head payload
only after the service accepts a matching authenticated ACK. FIFO state is
reconstructed from operations, not a second mutable cursor. A full queue never
overwrites old measurements; reserve one tombstone slot per pending item.
Reclaim the file only when all entries are delivered; no compaction of a live
queue. With 2048 entries, a fresh queue can hold at most 1024 pending samples
(63,488 bytes total at full operation capacity). Sample admission can fail;
report failure and do not claim the sample was saved. Counter gaps are normal.

## 11. Authenticated ACK

The existing transport codec remains a general envelope codec; strict control
payload checks happen in the services. All integers are big endian.

| Packet | Plaintext payload | Payload bytes | Wire bytes |
|---|---|---:|---:|
| DATA | Existing measurement payload | 23 | 56 |
| ACK | Acknowledged DATA sequence (8), measurement ID (4) | 12 | 45 |
| TIME_REQUEST | Empty | 0 | 33 |
| TIME_RESPONSE | Request sequence (8), Unix seconds (4) | 12 | 45 |

ACK has its own outgoing sequence, reverse configured route and directional
key. It is generated only after successful receipt append or confirmed exact
receipt within the replay window; a fresh repackaged duplicate is also first
appended as a receipt. If durable append fails, no ACK is produced. The buoy
requires authentication and an exact match to both the active DATA sequence
and measurement ID. A stale, wrong-node or forged ACK cannot dequeue the item.
Only after the delivery tombstone commits does the buoy clear active delivery.
No actual key material is embedded in library files.

## 12. Retry/backoff

One outstanding FIFO DATA at a time. Four attempts including the first send;
wait 2, 4, 8, and 16 seconds plus 0-500 ms jitter, respectively. The caller
supplies entropy. Every retry of that active packet is byte-identical; a failed
UART send still consumes an attempt. After the fourth deadline, wait 30 seconds
and repackage the head measurement using a new durable sequence. ACK for the
abandoned sequence is ignored. Reboot abandons the active frame, but retains
the logical queue and allocates a new sequence. `millis()` comparisons use
unsigned elapsed durations and must be polled regularly (less than one wrap).
No arbitrary limit on total lifetime attempts is imposed; the queue remains
until delivery. Radio readiness, channel arbitration, duty-cycle limits and
actual round-trip latency require hardware-specific scheduling and validation.

## 13. Automatic time synchronization

Request at startup, on failure retry after 30 seconds, on success renew after
6 hours. Request is authenticated and has its own outgoing sequence. Gateway
responds only with a trusted valid epoch, echoing that request sequence in the
response. Client verifies the configured reverse route, tag, exact outstanding
request sequence, epoch range and 10-second deadline before applying the clock
callback. The callback must report actual success. No outstanding request
survives reset. The gateway applies a 5-second per-peer reply rate limit;
a replayed authenticated TIME_REQUEST may still cause a response after the
limit, but cannot set gateway state. Persistent request-flood defenses are
outside the current scope. No RTT compensation or precision bound beyond the
request deadline is claimed. System time can step; Measurement ID ordering is
independent of time. The caller is responsible for clock validity/expiry status.

## 14. Gateway data export and service glue

`BuoyService` takes initialized queue and counters, trusted directional route
pairs and keys. It allocates IDs for new samples, queues before send, handles
UART stream ACK/TIME_RESPONSE and drives retries/time synchronization. An ID
allocator failure stops new sample admission but existing queued measurements
can still be delivered while the sequence allocator and queue remain ready.
`GatewayService<N>` supports N configured distinct source nodes for one network
and gateway, routes by untrusted header only to a trusted local table, then
authenticates the selected message before any trusted effect. It emits ACK or
time response through a caller-provided send callback. Calls must be serialized;
callbacks must consume/copy bytes synchronously and must not reenter services.
The sender callback is not proof of LoRa reception. The caller must coordinate
radio readiness and transmission scheduling. No relay/MQTT/cloud transfer is
claimed. CSV export includes raw sensor values and statuses and returns failure
if a sink write fails. It emits the first accepted record per logical identity,
not every sequence receipt. It is a serialized snapshot; a failed partial
external export must be discarded or restarted, not treated as complete.

The demo uses bounded scans rather than an unbounded RAM map: DATA reception is
O(number of receipts) and full deduplicated CSV export is O(N^2). This trades
performance for simple durable recovery; measure real flash latency before
selecting capacity. As an initial demo configuration only, 4096 gateway
receipts occupy 200,704 bytes (plus filesystem overhead); at two buoys sending
every 15 minutes this is about 21 days without repackaged receipts, at 2 seconds
about 68 minutes. A full journal rejects new receipts rather than deleting
security state. Retention, checkpoints, index optimization, multi-gateway and
relay routing remain later work. CSV is not a cloud upload.

## Verification and remaining device work

The host test suite includes real pinned Ascon encryption/decryption, a POSIX
file reopen test, simulated torn writes and ambiguous commits, a 100,000-case
replay reference comparison, 300 queue restarts and 9,000 randomized queue
operations, ACK/retry/time tests, and a two-buoy gateway integration scenario.
CI builds the full suite twice: sanitized and optimized with assertions on.
The repository's full upstream KAT file remains unchanged and is exercised by
CI. Host simulations do not establish actual flash power-loss guarantees,
radio airtime, clock accuracy, calibrated measurement accuracy, provisioning
or target compiler behavior. See `docs/secure-device-integration.md` for the
physical handoff checklist.
