# Baseline Hardware Test

Date: 2026-12-14

## Configuration

- Two ESP32 boards
- Two E220-900T22D LoRa modules
- UART: 9600 baud, 8N1
- USB serial: 115200 baud
- Sampling interval: 2000 ms

## Results

- ESP32 programming and serial communication: PASS
- DS18B20 detection and temperature response: PASS
- Four-sensor raw data acquisition: PASS
- LittleFS log retrieval: PASS
- End-to-end LoRa communication: PASS

## Observed packet

0;4;0,1,2463;1,2,0;2,3,3966;3,4,2847

## Issue resolved

A disconnected DS18B20 ground wire prevented
temperature readings and stopped packet transmission.
Communication resumed after reconnecting the wire.

## Pending verification

- Sensor calibration
- Packet delivery ratio
- Long-duration operation
- Power-loss storage recovery
- Security and reliability mechanisms
