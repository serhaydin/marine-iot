# Secure ESP32 hardware bench

These are dedicated, manually controlled bench sketches for one buoy and one
gateway. The existing legacy sketches in `firmware/buoy/buoy` and
`firmware/gateway/gateway` remain unchanged. The secure sketches use the
MarineProtocol library and the validated sensor and UART pin configuration
from protocol base `8dc5a0c`.

The recorded hardware checkpoint is in
[docs/secure-hardware-bench-checkpoint.md](../../docs/secure-hardware-bench-checkpoint.md).

## Build and provision

Requirements: ESP32 Arduino core, Arduino CLI, OneWire and DallasTemperature
for the buoy. The recorded build used Arduino CLI 1.4.1, ESP32 core 3.3.12,
and ESP32 Dev Module (`esp32:esp32:esp32`).

From the repository root in Windows PowerShell:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\firmware\bench\tools\build.ps1
```

The build helper reuses the existing external local bench key file by default.
For completely new and unprovisioned boards only, explicitly pass
`-InitializeFreshKeys` with a new, nonexistent state directory
(`-StateRoot`). It generates a random network identifier and two distinct
128-bit directional keys. Never regenerate keys or reset counters while
continuing an existing provisioned domain. Lost or rolled-back NVS/ledger
state requires deliberate recovery with a safe fresh domain.

The build helper copies only the intended files into a unique local run
directory outside Git, adds the private key header there, compiles both
sketches and saves a local `latest-build.json`. It does not flash hardware.
Never add `BenchKeys.h`, generated binaries, or private build directories
to source control.

Before uploading, identify the physical board and verify its flash size
and partition layout match the build. Use separate buoy/gateway builds and
do not perform a full flash erase. Serial commands use 115200 baud and newline.

- `STATUS`: report device role and durable state.
- On the gateway only, `INIT_FS` is permitted after a mount failure only
  when the expected data partition is entirely erased and the secure NVS
  namespace is absent. A nonblank partition or existing namespace is rejected.
- `PROVISION`: explicitly initialize a virgin bench journal and counters.
  The provisioner first exercises POSIX file write, sync, readback and
  truncation on a new disposable file. It refuses existing state and
  restarts only after initialization succeeds. Do not use it to reset an
  already-provisioned device.
- Gateway: `TIME <Unix seconds>`, `DROP_ACK`, `DUMP`.
- Buoy: `SAMPLE`, `START`, `STOP`, `PAUSE_TX`, `RESUME_TX`,
  `DROP_DATA`, `REPLAY`, `TAMPER`. Fault-injection commands are bench-only.
  REPLAY/TAMPER need paused transmission and a previously sent DATA frame.

## Automated hardware suite

Connect the two ESP32 USB data cables, close every serial monitor, then run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\firmware\bench\tools\run_marine_hardware_suite.ps1
```

The suite identifies each device from its firmware status rather than the
COM port number. It expects provisioned devices in READY state, reserves
journal capacity, performs transmission and fault-injection scenarios,
and checks the gateway's CSV before and after a manually requested power cut.
Disconnect all power sources during the requested power-loss step.
It waits for both prior serial ports to disappear; reconnect only when asked.
After reconnect, allow Windows time to enumerate both USB ports.

The runner saves local text and CSV evidence in Downloads. Do not publish
raw logs or credentials. It stops at a failed prerequisite and never
formats, resets counters, provisions, uploads, commits or pushes anything.
Successful runs leave the buoy stopped, TX paused and with no queued
measurements. Resume only when ready for another controlled test.

## Scope

This is a bench milestone, not a field deployment. The integration uses
the tested one-buoy route, manual trusted gateway time, bounded demo
journals and conservative UART turnaround delays. It does not establish
production-grade key management, calibrated sensor accuracy, RF coverage,
multi-buoy scheduling, relay, regulatory airtime compliance, or all possible
power interruption/storage corruption scenarios. See the checkpoint
document for what was actually observed.
