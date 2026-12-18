# Solar and Battery EV Charging Controller

ESP32 charging-station firmware that uses solar and battery readings to make relay decisions and reports status to Blynk.

**Full build guide:** wiring, parts list, firmware notes and bench photos are in the [complete Solar and Battery EV Charging Controller guide on SMB Robotics](https://smbrobotic.com/robotics-build-guides/solar-and-battery-ev-charging-controller/).

**Stage** · Firmware prototype

## System overview

```mermaid
flowchart TD
    n0["Solar and battery measurements"] --> n1["ESP32 filtering and charge state"]
    n1["ESP32 filtering and charge state"] --> n2["Relay command"]
    n2["Relay command"] --> n3["LCD and Blynk status"]
```

## Project notes

- The firmware filters electrical measurements and keeps charging states and cutoff logic separate.
- A local LCD and Blynk report the controller state.

## Components

| Component | Use | Verified model or detail |
| --- | --- | --- |
| ESP32 Dev Module | Runs the monitoring and charging-state logic | PlatformIO esp32dev target |
| Solar and battery measurement channels | Provide conditioned voltage and current readings | Three analog input channels |
| DHT11 | Measures local temperature and humidity | Single-wire digital interface |
| I2C character LCD | Displays controller and charge status | 20 by 4, address 0x27 |
| Relay command channel | Represents the firmware charge request | GPIO27 logic output |
| Blynk dashboard | Reports measurements and estimated battery state | Optional network telemetry |

## Pin assignments

| Board | Signal | Pin | Notes |
| --- | --- | --- | --- |
| ESP32 Dev Module | Conditioned solar-voltage input | GPIO34 | Expected at the controller ADC. |
| ESP32 Dev Module | Conditioned battery-voltage input | GPIO32 | Expected at the controller ADC. |
| ESP32 Dev Module | Conditioned current input | GPIO35 | Expected at the controller ADC. |
| ESP32 Dev Module | DHT11 data | GPIO4 | Environmental sensor data. |
| ESP32 Dev Module | Relay command | GPIO27 | Controller logic output. |
| ESP32 Dev Module | I2C LCD SDA | GPIO21 | Explicit Wire initialization. |
| ESP32 Dev Module | I2C LCD SCL | GPIO22 | Explicit Wire initialization. |

## Setup and verification

1. Trace the solar and battery measurements through the firmware filters and charge state.
2. Use simulated or isolated low-voltage inputs with the power stage disconnected, and observe the displayed state and logic command.
3. Review Blynk telemetry using a separate test configuration owned by the operator.

## Configuration notes

- Pin source: src/main.cpp, SHA-256 prefix cc0aedb17768. The reference describes controller-level signals.

## Release notes

- The ESP32 code publishes its charge decision as a logic trace. Wi-Fi and Blynk default to offline. Set the local Wi-Fi and Blynk placeholders for a test account before enabling PORTFOLIO_ENABLE_NETWORK.

## Source files

- [source/firmware/platformio.ini](source/firmware/platformio.ini)
- [source/firmware/src/main.cpp](source/firmware/src/main.cpp)

## Built by SMB Robotics

This project was built and tested by [SMB Robotics](https://smbrobotic.com/), an engineering team in Pakistan. Browse more open builds in our [ESP32 project ideas we have actually built](https://smbrobotic.com/esp32-project-ideas/). Need a custom version? See our [custom robotics services](https://smbrobotic.com/custom-robotics-services/) and [custom PCB design services](https://smbrobotic.com/custom-pcb-design-services/).
