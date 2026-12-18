# Secure communication hardware checkpoint

- **Hardware validation date:** 2026-12-17
- **Protocol baseline:** `8dc5a0ca10608ae99de2169d9ffaa5c46a7f9d82`
- **Branch:** `firmware/secure-communication`
- **Scope:** One ESP32 buoy and one ESP32 gateway, with two E220 LoRa modules.

## Integration delivered

- Dedicated ESP32 bench sketches use the existing MarineProtocol Ascon
  authenticated packet transport, persistent sequence and measurement
  allocation, offline queue, reception ledger, duplicate handling,
  authenticated ACK/retry and time synchronization services.
- The buoy keeps its validated sensor acquisition and raw measurement
  representation. The gateway persists accepted data before acknowledging
  it and supports unique logical-measurement CSV export.
- LittleFS is mounted without automatic recovery on normal startup. Virgin
  state requires explicit provisioning. Gateway-only initial filesystem
  preparation checks the entire target partition is blank before allowing
  the initial format and refuses an existing secure NVS namespace.
- Separate build output and private directional keys are kept outside the
  repository. The original legacy buoy and gateway sketches are retained.
- A Windows serial suite supports controlled packet loss, lost ACK, replay,
  tag mutation, queuing, restart and CSV checks.

## Build and initialization

Arduino CLI 1.4.1 and ESP32 Arduino core 3.3.12 were used, targeting
`esp32:esp32:esp32`.

| Final hardware-tested firmware | Program storage | Static RAM |
|---|---:|---:|
| Gateway, including guarded initial filesystem preparation | 330,600 bytes (25%) | 22,964 bytes (7%) |
| Buoy | 346,408 bytes (26%) | 23,644 bytes (7%) |

Both devices compiled and were uploaded. The gateway initially reported a
LittleFS mount failure. Its target partition subsequently passed the blank
check, was initialized and mounted, and reported UNPROVISIONED. Both devices
returned PROVISION_OK_RESTART and later READY. The gateway's normal startup did
not format existing storage. The provisioning VFS check completed before
the journals and persistent counters were initialized.

## Observed hardware results

The initial hardware suite began with three existing gateway receipts.
The first seven checks passed. Windows had enumerated only one serial port
at the first reconnection attempt after the requested USB power cut, so
the original run stopped at its connectivity prerequisite. After both
ports were visible, the remaining tests resumed against the same stored
pre-cut CSV evidence, without repeating earlier tests or provisioning.

| Test | Result | Observed evidence |
|---|---|---|
| Device detection | PASS | Both roles reported READY; baseline gateway receipts = 3 |
| Authenticated DATA and ACK | PASS | 56-byte DATA, seq 515; ACK committed; receipts = 4 |
| DATA loss/retry | PASS | Intentional first DATA drop; retry seq 516; ACK; receipts = 5 |
| ACK loss/deduplication | PASS | DATA seq 517 sent twice; one additional durable receipt |
| Recent exact replay | PASS | Previously delivered DATA re-ACKed; no additional receipt; ACK seq 517 |
| Authentication-tag mutation | PASS | Frame rejected; no ACK or journal append |
| Offline queue | PASS | Two unsent measurements queued with TX paused; six existing unique CSV rows unchanged |
| Power-loss recovery | PASS | Both USB ports disappeared; prior CSV rows retained; two queued measurements recovered; DATA sequence at least 769; receipts = 8 |
| Time synchronization | PASS | Buoy clock accepted gateway time and was within the 10-second PC UTC test tolerance |
| Counter persistence and CSV | PASS | Post-restart gateway ACK seq 772; measurement ID 769; nine unique CSV rows, nine receipts and no pending measurements |

The recovery run ended with SUITE_PASS. The final buoy had sampling stopped
and TX paused; pending count was zero. One observed measurement reported
temperature status 0 and a raw temperature of 2,131 centi-degrees Celsius
(21.31 degrees Celsius), water ADC 0, pH module voltage 3,958 mV and
turbidity module voltage 2,973 mV. These observations are not a calibration
or water-quality accuracy assessment.

The automated runner in this checkpoint includes a small serial-port
enumeration wait to avoid the observed reconnection race. The original
runner and the continuation executed the reported hardware checks; the
added enumeration wait and repository build helper have not independently
been rerun against the physical boards.

## Evidence and limitations

The results above were transcribed from actual Arduino/PowerShell outputs
and the two hardware suite result blocks. The private raw logs and CSV
remain on the test PC; they are intentionally not committed. Earlier
GitHub Actions host tests at the protocol baseline also passed both the
sanitizer and optimized suites, including the Ascon known-answer tests
and host multi-node simulation.

The checkpoint establishes the tested one-buoy/one-gateway bench transport
and persistence behaviors. It is not evidence of field reliability,
sensor calibration, sustained RF range or channel performance. Multiple
physical buoys, late replay outside the replay window, full flash, more
power-loss boundaries and long-duration operation remain hardware tests.
Relay, cloud/MQTT and production deployment are separate work.
