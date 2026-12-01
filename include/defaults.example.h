#pragma once
// OPTIONAL build-time defaults. Copy to include/defaults.h (gitignored) to
// pre-fill settings on freshly flashed pagers, so users only have to enter
// their own iotroam password in setup mode. Everything here can also be
// entered (and overridden) in setup mode; values saved there take precedence.
//
// Do NOT put per-device secrets (device token, WiFi password) here if you
// flash several pagers from the same build.

#define DEFAULT_WIFI_SSID "iotroam"
#define DEFAULT_SERVER_HOST "pager.example.com"
#define DEFAULT_SERVER_PORT 443
#define DEFAULT_SERVER_TLS 1               // 1 = wss:// (recommended), 0 = ws://
#define DEFAULT_SERVER_PATH "/ws/device"

// Optional: PEM root certificate used to verify the server's TLS certificate
// (for Let's Encrypt that is "ISRG Root X1"). Without it the connection is
// encrypted but the server's identity is NOT checked.
// #define SERVER_CA_CERT R"PEM(
// -----BEGIN CERTIFICATE-----
// ...
// -----END CERTIFICATE-----
// )PEM"
