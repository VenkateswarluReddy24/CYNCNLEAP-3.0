# CYNCNLEAP 3.0 — Smart Information Hub

An offline, self-contained information dashboard hosted directly on a NodeMCU ESP8266. Designed for STEM exhibitions, embedded-system demonstrations and learning local networking without an internet connection.

**Version 3.0.1 (publication hardening)** · **Target: NodeMCU 1.0 (ESP-12E)** · **Status: static review completed; device build and hardware verification pending.**

## Features

- Password-protected ESP8266 access point and DNS captive portal.
- Embedded responsive HTML/CSS/JavaScript dashboard with eight themes and ten country views.
- Country-local clocks, indicative weekday market windows and countdowns.
- Offline historical USD exchange-rate and gold-price examples, plus a currency calculator.
- Local heap, CPU, flash, uptime and connected-client diagnostics; read-only diagnostics page.
- No external web service or internet connection required for the dashboard.

## Architecture

```mermaid
graph LR
  A[Phone or laptop] -->|Local Wi-Fi| B[NodeMCU ESP8266]
  B --> C[DNS captive portal]
  B --> D[HTTP server]
  D --> E[Embedded dashboard]
  D --> F[Read-only JSON APIs]
  F --> G[Static country data and device metrics]
```

## Hardware and software

| Requirement | Details |
|---|---|
| Board | NodeMCU ESP8266 development board (ESP-12E target) |
| Power and programming | Suitable USB data cable and computer; regulated USB power |
| Development | Arduino IDE; ESP8266 Arduino core 3.1.2 target |
| Libraries | Arduino.h, ESP8266WiFi, ESP8266WebServer, DNSServer — included with ESP8266 core |
| Extra components | None required for this firmware; no external GPIO wiring |

## Setup and upload

1. Install Arduino IDE and add ESP8266 board support using the official [ESP8266 Arduino core documentation](https://arduino-esp8266.readthedocs.io/).
2. Install core version 3.1.2 and select **NodeMCU 1.0 (ESP-12E Module)** and the correct serial port.
3. Copy `firmware/CYNCNLEAP/config.example.h` to `firmware/CYNCNLEAP/config.h`. Set your own unique 12–63-byte Wi-Fi passphrase (ASCII recommended). The example deliberately contains no password; compilation rejects an empty or short password. Keep `config.h` private.
4. Open `firmware/CYNCNLEAP/CYNCNLEAP.ino` in Arduino IDE, Verify, then Upload.
5. Open Serial Monitor at 115200 baud. Connect your phone or laptop to the configured hotspot using your chosen password.
6. Open `http://192.168.4.1/` if the captive portal does not appear automatically. An internet-unavailable warning is expected; stay connected to the hotspot.

## HTTP endpoints

| Method/path | Purpose |
|---|---|
| GET `/` | Embedded dashboard |
| GET `/api/status` | Read-only device metrics |
| GET `/api/wifi` | Access-point metadata (no password) |
| GET `/api/dashboard?country=IN` | Country examples and market metadata; unknown codes fall back to India |
| GET `/admin` | Read-only diagnostics, retained for compatibility; no privileged controls |

Captive-portal probe endpoints redirect to the local dashboard. No remote reset or credentials API is provided.

## Data and security limitations

This project serves a **historical demonstration snapshot**, not a live financial-data service. Original labels refer to FX on 9 Dec 2026 and gold on 8 Dec 2026, with ECB and gold-api.com via Quick Trend Insights cited in the supplied firmware; values and provenance were not independently verified. Fixed UTC offsets and indicative weekday market windows omit daylight saving, exchange holidays and breaks. Do not use for trading or investment decisions.

The AP is intended for a trusted, local exhibition network only. HTTP is unencrypted at the application layer, and read-only diagnostics are available to connected clients. Do not expose the device to the internet or process sensitive data. Change the original firmware's passphrase if previously used. See [security notes](SECURITY.md) and [review and test plan](docs/REVIEW_AND_TEST_PLAN.md).

## Repository structure

```text
firmware/CYNCNLEAP/        Arduino sketch and example configuration
  CYNCNLEAP.ino
  config.example.h
docs/                     Review notes and hardware test plan
tests/                    Reproducible static checks
CHANGELOG.md              Version changes
SECURITY.md               Security model and reporting
```

## Validation

Run `python3 tests/static_check.py` with Python 3 and Node.js installed. It checks the public source for known credential-exposure patterns and validates the embedded JavaScript syntax. Device compilation and physical performance are separate and remain to be verified.

## Attribution

Project supplied by Robotics Lab / VenkateswarluReddy24. ESP8266 Arduino core and its included libraries are separate dependencies governed by their own licenses. No new redistribution license is granted here; repository licensing is pending owner selection.
