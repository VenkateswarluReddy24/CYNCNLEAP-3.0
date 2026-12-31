# Security

- Configure your own WPA2-PSK passphrase in the ignored `firmware/CYNCNLEAP/config.h` file. Do not commit that file, build outputs, credentials or student information.
- Use a unique passphrase, at least 12 bytes. Rotate the original passphrase before deploying the hardened firmware. The old firmware's Wi-Fi API exposed it to connected clients.
- The device operates in AP-only mode on a local network, with HTTP and DNS. It is not a secure internet-facing server and must not process secrets or personal information through its APIs. WPA2 does not replace HTTPS or client isolation.
- All application routes are read-only except the standard captive redirect behavior. The legacy `/admin` route is read-only and does not provide privileged controls. AP creation failure disables the portal rather than starting an open fallback.
- Specific chip identity and Wi-Fi passphrase are not returned to the dashboard. Device diagnostics and SSID remain visible to connected visitors.
- Report possible security issues privately to the repository owner. Do not post credentials or private information in public issues.
