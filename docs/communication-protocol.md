# Marine IoT Communication Protocol v1

**Current software status:** stages 7-14 are implemented in the portable
service layer. See [reliable transport](reliable-transport.md) for the detailed
recovery, ACK, retry, time and export contracts and [device handoff](secure-device-integration.md)
for the still-pending physical integration. The wire DATA format is unchanged.

## 1. Scope and implementation status

This document describes the protocol for the freshwater demonstration with
buoy nodes and a shore gateway. The binary payload codec, measurement quality
helpers, outer header codec, bounded COBS codec and UART stream parser are
implemented in `firmware/libraries/MarineProtocol/src/` at revision `5252e45`.
Host test sources are in `firmware/tests/host/`.

The active buoy and gateway sketches still use the legacy plaintext format.
Binary transport, authenticated encryption, durable identifiers, replay
protection and the reliability mechanisms described below are not deployed.
Passing structural validation does not establish message authenticity.

## 2. Transport format

All multi-byte integer fields in the wire protocol use big-endian byte order.
Fields are serialized explicitly; native C++ structure layout is not transmitted.

Before COBS framing, an envelope consists of:

| Component | Length (bytes) |
|---|---:|
| Outer header | 15 |
| Ciphertext payload | 0-159 |
| Authentication tag | 16 |

The header layout is implemented in `PacketHeader.h`.

| Offset | Length | Field | Meaning |
|---:|---:|---|---|
| 0 | 1 | Version and packet type | High nibble: version (1); low nibble: type |
| 1 | 2 | Source ID | Originating node identifier |
| 3 | 2 | Destination ID | Intended receiving node identifier |
| 5 | 1 | Key ID | Key selection identifier |
| 6 | 8 | Sequence number | Unsigned 64-bit packet sequence |
| 14 | 1 | Payload length | Ciphertext length, excluding header and tag |

| Type | Value | Intended purpose |
|---|---:|---|
| DATA | 1 | Measurement payload |
| ACK | 2 | Authenticated delivery acknowledgment |
| TIME_REQUEST | 3 | Time synchronization request |
| TIME_RESPONSE | 4 | Time synchronization response |

Other type values and protocol versions are rejected by the current header
codec. Control payload layouts are defined in `ControlPayload.h`; node ID allocation
and actual key provisioning remain device integration tasks. The parser accepts structurally valid
lengths regardless of packet type; semantic checks must follow authentication.

## 3. Freshwater measurement payload (profile 1)

`MeasurementPayload.h` implements a fixed 23-byte payload with no extensions.
It is intended to become the plaintext input to authenticated encryption.

| Offset | Length | Field | Representation |
|---:|---:|---|---|
| 0 | 4 | Timestamp | Unsigned Unix seconds; zero if unknown |
| 4 | 4 | Measurement ID | Unsigned 32-bit identifier |
| 8 | 1 | Sensor profile ID | 1 (freshwater demonstration) |
| 9 | 1 | Time status | 0 unknown, 1 manual, 2 synchronized |
| 10 | 1 | Temperature status | Sensor status code |
| 11 | 2 | Temperature | Signed integer, degrees Celsius x 100 |
| 13 | 1 | Water level status | Sensor status code |
| 14 | 2 | Water level | Unsigned raw ADC count |
| 16 | 1 | pH status | Sensor status code |
| 17 | 2 | pH | Unsigned raw module output in mV |
| 19 | 1 | Turbidity status | Sensor status code |
| 20 | 2 | Turbidity | Unsigned raw module output in mV |
| 22 | 1 | Extension length | Zero in the current implementation |

Unknown profiles, nonzero extension lengths and incorrect payload sizes are
rejected. The structural codec does not validate the semantics of status codes,
timestamp combinations or sensor values. `MeasurementValidation.h` performs
these checks in the service layer. Future TLV extensions are reserved
in the design but are not supported by this version of the codec.

### Sensor status codes

`MeasurementQuality.h` defines the following codes.

| Value | Name | Meaning |
|---:|---|---|
| 0 | Valid | Reading passes the implemented basic checks |
| 1 | Disconnected | DS18B20 disconnected/read-error sentinel (-127 C) |
| 2 | OutOfRange | Reading outside the checked range |
| 3 | Timeout | Reserved for future timeout detection |
| 4 | NotCalibrated | Raw voltage available; no calibrated quantity |
| 5 | InvalidReading | Non-finite temperature reading |

Failed readings are represented by a zero placeholder and a non-valid status.
A zero raw measurement with Valid or NotCalibrated status is not itself an
error. NotCalibrated preserves the raw value. The temperature range check is
-55 to +125 C, the ADC count check is 0-4095, and the raw voltage check only
ensures the value fits uint16_t. These checks do not establish calibration or
reliably detect disconnected analog sensors. The quality helpers preserve the
other sensor records when one reading fails; the live legacy buoy loop still
needs to be updated to use them.

## 4. UART framing and recovery

The complete raw envelope is encoded using COBS followed by one zero byte.
The COBS implementation is deliberately bounded to raw lengths <= 190 bytes.
Within that limit, each frame has exactly two bytes of framing overhead,
including the delimiter. Encoded data contains no zero bytes before the
final delimiter. Input and output buffers must not overlap during encoding.

| Quantity | Bytes |
|---|---:|
| Standard DATA raw envelope (15 + 23 + 16) | 54 |
| Standard DATA wire frame (54 + 2) | 56 |
| Maximum ciphertext payload | 159 |
| Maximum raw envelope | 190 |
| Maximum wire frame | 192 |

The size limits are software limits; compatibility with the actual E220 radio
configuration and packet delivery under real link conditions remain unverified.
The baseline uses 9600 baud, 8N1 for the radio UART and 115200 baud for USB serial.

`StreamParser.h` accumulates nonzero bytes until a delimiter arrives. It
rejects malformed COBS frames, invalid headers and inconsistent lengths.
Oversized frames enter discard mode until the next delimiter. Empty delimiter
sequences are ignored. `abortPartial()` supports caller-driven timeout recovery
and discards a partial frame's suffix through the next delimiter; a subsequent
complete frame can then be parsed. If a delimiter is lost, the following frame
may also be lost. Automatic timeout timing is not yet implemented.

A `Frame` result means structural validity only. The parser's data, length
and header are to be consumed before the next `push()` call. The data buffer
must not be retained as durable storage. Do not interpret measurement contents
or update trusted receiver state until authentication succeeds.

## 5. Authenticated transport

The algorithm is standardized Ascon-AEAD128 (NIST SP 800-232), with a
128-bit key, 128-bit nonce and 128-bit authentication tag. The pinned
reference implementation and bounded `AsconAead.h` wrapper are implemented
and covered by host CI. `SecurePacket.h` combines the wrapper, context
builder, header codec, sequence allocator and COBS codec. The live sketches
still use legacy plaintext; device provisioning and integration remain pending.

The intended nonce layout is 16 bytes:

| Offset | Length | Field |
|---:|---:|---|
| 0 | 4 | Network ID |
| 4 | 2 | Source ID |
| 6 | 2 | Destination ID |
| 8 | 8 | Sequence number |

Multi-byte nonce fields use big-endian encoding. `PacketContext.h` derives
this nonce from the configured Network ID and the serialized outer header.
The AAD is exactly 19 bytes: the 4-byte big-endian Network ID followed by the
15-byte serialized outer header, without COBS framing. Neither the nonce nor
AAD is separately transmitted. The context builder does not allocate sequence
numbers, establish authenticity or enforce nonce uniqueness.
Keys will be provisioned outside source control with separation by sender/direction
as required. No real key material belongs in this public repository.

Sequence numbers must not repeat under the same key and nonce context, including
across resets and power loss. Durable range reservation and the NVS adapter are implemented; hardware validation remains pending. Missing,
corrupt or rolled-back state requires a safe recovery or rekeying procedure;
no automatic counter reset under the same key is permitted. Retries may resend
identical authenticated bytes, but changed plaintext must use a fresh nonce.
Counter durability, rollback limitations and provisioning must be tested.

### Authenticated envelope interface

`sealFrame()` takes a locally configured route and directional key, reserves
one sequence from the outgoing allocator and emits a complete COBS frame.
Invalid arguments are rejected before allocation. Once allocated, a sequence
is never returned to the pool. Resend the same frame for a retry.
`openEnvelope()` takes a raw envelope and a trusted expected route and key.
It rejects mismatched source, destination and key identifiers, reserved
sequence values, invalid envelope lengths and authentication failures.
It releases the header and plaintext only after successful authentication.
For DATA it enforces the current 23-byte payload length; measurement semantics
and control-message payload layouts are checked by the service layer.
An authenticated duplicate can still pass this layer: freshness, replay,
deduplication, durable storage and ACK handling must follow. Do not trust
unverified header fields when selecting keys or modifying receiver state.

## 6. Reliability and receiver processing

The measurement ID identifies a logical measurement independently of the outer
packet sequence. Retransmission or repackaging must preserve that measurement ID.
A persistent measurement ID allocator is implemented, with explicit handling of
exhaustion and node replacement. Source ID and measurement ID are the intended
basis for deduplication, subject to a defined provisioning lifecycle.

The portable receiver follows this order:

1. Extract a complete COBS frame and validate its outer structure.
2. Check routing/key context and verify the authentication tag.
3. Apply replay protection and packet-specific semantic validation.
4. Deduplicate and durably store a new measurement before acknowledging it.
5. Send an authenticated ACK for a durably accepted measurement; a recognized
   authenticated retransmission can receive another ACK without another insert.

The replay-window policy, ACK payload, retry/backoff, persistent offline queue,
clock synchronization and logical CSV export are implemented in the portable
service layer and specified in [reliable transport](reliable-transport.md).
Cloud export, physical channel coordination and relay routing remain outside
the current implementation.

## 7. Verification status

Host test sources cover the existing codecs, authentication, durable counters,
logging/recovery, duplicate and replay handling, offline delivery, ACK/retry,
time synchronization, export and integrated two-buoy service simulation. They can be built independently
of Arduino with a C++11 compiler and the library source include directory.
See `firmware/tests/host/` for the individual test programs.

Hardware observations for the legacy implementation are recorded in
`docs/baseline-test.md` and `docs/modularization-test.md`. The latter leaves DUMP
and TIME command verification pending. No binary LoRa hardware, on-device cryptographic,
power-loss, long-duration or calibrated sensor acceptance test is claimed here.
