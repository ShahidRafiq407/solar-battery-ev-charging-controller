# Solar and Battery EV Charging Controller

ESP32 charging-station firmware that uses solar and battery readings to make relay decisions and reports status to Blynk.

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
