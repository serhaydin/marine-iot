# Durable measurement identifiers

`MeasurementAllocator.h` allocates a node-wide uint32 measurement ID for each
new logical measurement. The identifier is assigned once, before durable queue
storage, and must be retained across retries and repackaging. It is independent
of the outer packet sequence. ID 0 is reserved and never allocated.

The allocator shares the range reservation algorithm used for packet sequences.
The measurement range is 1 through UINT32_MAX inclusive. Its persisted exclusive
high-water mark is uint64 so that the exhausted boundary (4294967296) is
representable without wraparound. Normal reservations contain 256 identifiers;
unused reserved identifiers are abandoned after restart. Gaps are expected.

`NvsMeasurementStore.h` uses the initialized default NVS partition, namespace
`marine-sec`, key `meas_hi` (uint64). The sequence key `seq_hi` is independent.
Both adapters share `NvsCounterStore.h` and require one serialized allocator
owner per key. Missing, zero, invalid or exhausted state prevents allocation;
failed reservations disable the current allocator. Neither adapter provisions
or resets counters automatically.

Explicit initial provisioning may set `meas_hi` to 1 only for a previously
unused logical source identity. Resetting the measurement counter for an
existing source can cause valid new readings to be mistaken for duplicates.
Rekeying alone does not create a new measurement identity. Node replacement,
state loss or known rollback requires a new logical source identity or a
verified non-repeating measurement range coordinated with receiver state.
Do not restore old NVS snapshots. Ordinary NVS cannot detect valid old snapshots.

Host tests use a fake NVS backend to check independent sequence/measurement
keys, reboot gaps, missing and corrupt state, ambiguous commits and the final
uint32 identifier without wraparound. The existing sequence allocator and NVS
adapter tests remain unchanged. ESP32 compilation, provisioning, real power-loss
validation, queue integration and gateway deduplication are still pending.
