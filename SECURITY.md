# Security Policy

## Reporting a Vulnerability

If you discover a security vulnerability (for example in the UART JSON Line parser, SLE frame validation, or local Wi-Fi SoftAP HTTP diagnostics interface), please open a private security advisory on GitHub via the repository **Security → Advisories** tab rather than posting exploit details in a public issue.

## Deployment Hardening Notes

- The local Wi-Fi SoftAP (`WIFI_AP_ENABLE` / `PERIPHERAL_WIFI_AP_ENABLE`) is intended for benchtop and field diagnostics. For production deployments, disable SoftAP in Kconfig (`default n`) or set a strong unique WPA2 passphrase prior to flashing.
- Always ensure `LED_SAFE_OFF_ON_SLE_DISCONNECT` remains enabled on `remote_node` so high-power infrared LED drivers return to a safe `OFF` state upon link loss.
