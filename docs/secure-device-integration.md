# Secure firmware integration handoff

## Hardware checkpoint (2026-12-17)

The dedicated one-buoy/one-gateway ESP32 bench integration has now passed
the planned hardware regression scenarios. See
[secure-hardware-bench-checkpoint.md](secure-hardware-bench-checkpoint.md)
for measured results and scope, and
[firmware/bench](../firmware/bench/README.md) for the bench build and test
workflow. The legacy sketches remain unchanged. The checklist below is
retained as the integration handoff and remaining field-validation context.

The current `firmware/buoy/buoy` and `firmware/gateway/gateway` sketches still
implement the validated legacy demo. Do not assume the newly added host-tested
service layer is flashed or that the ESP32 storage backend is proven. Stage 15
will connect these service classes to the existing hardware in controlled
steps. Do not commit actual keys, reset durable counters or erase existing logs.

## Integration checklist

1. Build the shared `MarineProtocol` library with the installed ESP32 Arduino
   core. Use the repository library via Arduino CLI `--library` or install it in
   the sketchbook deliberately; do not include files from unrelated sketches.
   Confirm POSIX VFS `open`, `fstat`, `lseek`, `read`, `write`, `fsync` and
   `ftruncate` work with the chosen LittleFS mount and partition. Test full
   filesystem and interrupted writes. Do not use destructive mount recovery.
2. Assign one network ID and distinct node IDs, including the gateway. Generate
   distinct 128-bit directional keys out of source control and install a trusted
   route table. Never reuse the deterministic host-test keys. Establish a
   separate explicit provisioning procedure for `marine-sec/seq_hi` and
   `marine-sec/meas_hi` (the latter on each buoy only) and journal files. Verify
   persistence and readback; never auto-initialize missing provisioned state.
   If a counter or ledger is erased or rolled back, stop and re-provision with
   safe fresh domains/identities; no automatic recovery with the old keys.
3. On buoy, mount without formatting, open existing queue file, recover the
   queue, begin sequence and measurement allocators, and create `BuoyService`.
   Collect every sensor independently through the existing sensor module,
   construct `Measurement` with time status, use `setSensorRecords`, then
   `enqueueSample` before sending. DS18B20 acquisition must pass real read
   status (not an uninitialized float) to the quality helper. Preserve raw
   analog units. Handle queue-full and storage failure explicitly on serial.
4. On gateway, open existing measurement ledger, initialize the outgoing
   sequence allocator, configure trusted peer routes and instantiate
   `GatewayService<N>`. Add UART transmit capability, a trusted epoch source
   and a CSV sink writing to serial. Feed each UART byte to the service and
   handle the returned status. Do not treat rejected bytes as measurements.
5. Connect radio scheduling to actual E220 settings. Use measured busy/ready
   timing (AUX if available); the portable callbacks do not arbitrate the
   physical channel. Verify transparent-mode binary data, no appended RSSI,
   subpacket setting, byte fragmentation, turnaround and regulatory airtime
   requirements. Retune backoff with real measurements before multi-node runs.
6. Start with one buoy and gateway. Verify DATA=56 bytes, ACK=45 bytes,
   encrypted contents, authenticated rejects, sensor status, timestamps, queue
   depth, CSV and durable sequence gaps after reset. Repeat with two buoys.
7. Perform power-loss and connection-loss scenarios: lost DATA, lost ACK,
   duplicate retransmission, full storage, partial records, reboot at each
   commit/ACK boundary, stale replay and repackage. Check that no measurement
   is acknowledged before durable store and that CSV has one row per logical
   ID. Verify TIME commands and DUMP regression separately for legacy sketches.
8. Record actual results (including failures) in a new hardware verification
   document. Only then consider switching the active sketches and proceeding
   to MQTT/cloud, relay or production retention. No deployment is implied by
   the host CI result.

## Capacity and operational limits

Choose real capacity from the measured partition free space and expected
retention. A journal full condition is fail-closed; never silently delete
security records. The queue can reclaim only after all pending items are
acknowledged. Use serial diagnostics to expose failures, not success messages
for unsuccessful writes. Host tests use memory-backed simulated storage and
Linux POSIX files, not actual ESP32 flash. A missing/corrupt state or unknown
snapshot restoration must stop secure operation until explicit recovery.

References:
- ESP-IDF VFS: https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/storage/vfs.html
- ESP-IDF LittleFS example: https://github.com/espressif/esp-idf/tree/master/examples/storage/littlefs
