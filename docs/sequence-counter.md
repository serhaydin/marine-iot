# Durable sequence allocation

## Implementation scope

`SequenceAllocator.h` implements the platform-independent reservation logic.
The ESP32 NVS adapter is implemented; key provisioning and hardware validation remain pending.
The active sketches still use legacy plaintext communication.

## Counter contract

The persisted unsigned 64-bit value is an exclusive high-water mark, not the
last transmitted sequence. Explicit provisioning with a fresh key/context
sets the initial mark to 1. Ordinary startup must never initialize missing
state. Sequence 0 and UINT64_MAX are not issued; UINT64_MAX is the exhausted
exclusive boundary. Each reservation normally contains 256 numbers. Near
exhaustion the last reservation may be smaller.

At startup the allocator loads the existing mark, durably reserves the next
range, verifies the stored mark, and only then issues numbers. A reset abandons
all unused numbers from the previous reservation. Gaps are expected and are
not evidence of packet loss. Every new encryption consumes a fresh sequence;
retries of identical authenticated bytes do not consume another sequence.

The backend must verify the expected old mark, reject non-increasing writes,
and report success only after durable commit. A single allocator owner and
serialized calls are required for each persistent sequence namespace. Use a
node-wide outgoing sequence stream, shared across destination, key ID and
packet type, rather than independent counters for each packet type.

Storage or readback errors disable the allocator instance. There is no
fallback to a RAM-only counter. After ambiguous commit failures, a new
instance must read the durable mark and abandon any unused reservation.
An erased, missing, corrupt or known rolled-back state requires explicit
recovery with fresh key material or another demonstrably unused nonce domain.
Ordinary NVS and this algorithm cannot detect restoration of an older but
otherwise valid snapshot. Protection against malicious rollback requires an
external trusted monotonic state or rekeying procedure. Never restore old
counter backups while keeping the same key and nonce context.

## Verification

Host tests cover reservation boundaries, restart gaps, failed writes before
and after simulated persistence, missing state, readback failure, exhaustion
and 500 deterministic simulated boots. The model assumes a durable backend
and does not establish real flash atomicity, endurance or rollback resistance.
ESP32 NVS hardware validation, provisioning and physical power-loss testing remain
pending. No production keys are included.

## ESP32 storage adapter

`NvsSequenceStore.h` uses the default initialized NVS partition, namespace
`marine-sec`, and the uint64 key `seq_hi`. Ordinary reads use a read-only
handle. Reservation checks the existing mark before opening a writable
handle, checks it again, writes the increasing value, commits, closes and
reopens to verify the value. The allocator performs a further readback.
The adapter never initializes NVS, erases a partition, or provisions a missing
counter. Provisioning must establish the initial mark only with fresh keys
or a provably unused nonce domain. One outgoing allocator per node is required;
the check and update are not an atomic compare-and-swap across writers.

Host tests use a fake NVS API to exercise missing records, invalid marks,
open/read/write errors, ambiguous commit failures, readback failure, restart
and exhaustion. These tests do not validate real NVS durability or the ESP32
Arduino build. Do not erase, clone or roll back the NVS partition while retaining
an old encryption key. Real device testing and provisioning remain pending.

Espressif API reference:
https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/storage/nvs_flash.html
