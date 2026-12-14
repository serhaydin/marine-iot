# Durable sequence allocation

## Implementation scope

`SequenceAllocator.h` implements the platform-independent reservation logic.
The persistent ESP32 NVS store and key provisioning are not yet implemented.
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
ESP32 NVS integration, provisioning and physical power-loss testing remain
pending. No production keys are included.
