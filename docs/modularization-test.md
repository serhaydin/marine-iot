# Modular Firmware Regression Test

Date: 2026-12-14
Firmware revision: f3d5803

## Observed results

- Gateway USB serial communication: PASS
- End-to-end LoRa packet reception: PASS
- Four-sensor raw data reception: PASS
- Existing plaintext packet format: PASS

## Observed packet

0;4;0,1,2469;1,2,0;2,3,3957;3,4,2921

## Pending verification

- DUMP command on the latest buoy firmware
- TIME command on the latest buoy firmware
- Long-duration operation
- Sensor calibration

The modular firmware retains the existing communication behavior.
Unverified tests will be revisited during integration testing.
