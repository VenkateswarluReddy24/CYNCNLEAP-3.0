# Engineering review and test plan

## Review summary (2026-12-31)

| Finding | Resolution |
|---|---|
| Embedded AP password and password in `/api/wifi` | Removed from release source/API; private local configuration required |
| Misleading admin label and dormant remote restart handler | Read-only diagnostics, unused restart handler removed |
| Unique chip ID returned | Replaced with generic ESP8266 model |
| AP initialization not checked | Checked both configuration and startup; failure disables service |
| Missing status may cause JavaScript null error | Guard added |
| Browser storage may fail; polls can overlap | Safe preference helpers and polling guard |
| Financial data could be mistaken for live information | Historical labeling and explicit limitations |

## Test status

- Source inspection: performed.
- Static regression checks and embedded JavaScript syntax: run `python3 tests/static_check.py` (requires Node.js).
- ESP8266 compilation: **pending** — Arduino CLI and ESP8266 core were not available in review environment.
- Physical test: **pending** — no NodeMCU or connected test clients available in review environment.

## Physical acceptance checklist

- [ ] Set a unique local password and build with ESP8266 core 3.1.2.
- [ ] Flash and power the device; confirm Serial Monitor reports successful AP startup.
- [ ] Connect a phone/laptop; verify incorrect passwords fail, correct password succeeds.
- [ ] Confirm DNS captive portal and manual `http://192.168.4.1/` access.
- [ ] Check `/api/status`, `/api/wifi`, `/api/dashboard`: valid JSON, no passphrase or unique chip ID.
- [ ] Switch among all ten countries and eight themes; check time, countdown and conversion.
- [ ] Confirm the dashboard recovers after disconnect/reconnect, and handles an unavailable API.
- [ ] Test several connected clients, record actual heap and response stability; eight is a configured maximum, not a measured capacity.
- [ ] Verify `/admin` only displays read-only diagnostics; no remote restart endpoint.
- [ ] Confirm original password is rotated on deployed hardware.

Record board, firmware version, core, date, test results, and failures before calling the hardware verified.
