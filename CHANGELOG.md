# Changelog

## 3.0.1 — Publication hardening (2026-12-31)

- Moved the access-point SSID/passphrase into a local, Git-ignored config; no original password included.
- Dropped Wi-Fi password from the JSON API and dashboard; display security mode instead.
- Replaced unique chip ID with chip model, added reset reason, and clarified read-only diagnostics.
- Removed unused remote restart handler; stop network service when AP configuration fails.
- Added no-sniff and frame-denial response headers; disabled persistent Wi-Fi configuration writes.
- Guarded offline dashboard against missing status data, invalid rate strings, overlapping polls and blocked browser storage.
- Clarified static historical data and fixed-offset market limitations. Preserved the existing design and functionality otherwise.
- Added setup and security documentation plus static checks. Hardware and Arduino compilation verification pending.

## 3.0.0 — Supplied baseline

- Single-file NodeMCU ESP8266 captive portal, dashboard, device telemetry and offline country data.
