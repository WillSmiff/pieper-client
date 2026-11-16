#pragma once
// Copy this file to include/secrets.h and fill it in. secrets.h is gitignored.

// One or more WiFi networks; the strongest known one is used.
#define WIFI_NETWORKS { \
    {"HomeWifi", "wifi-password"}, \
    {"PhoneHotspot", "hotspot-password"}, \
}

// Pager server. For a local test server use your PC's LAN IP, port 8000, TLS 0.
#define SERVER_HOST "pager.example.com"
#define SERVER_PORT 443
#define SERVER_TLS 1               // 1 = wss:// (recommended), 0 = ws://
#define SERVER_PATH "/ws/device"

// Token printed by `python manage.py add-device <name>` on the server.
#define DEVICE_TOKEN "paste-device-token-here"

// Optional: PEM root certificate used to verify the server's TLS certificate
// (for Let's Encrypt that is "ISRG Root X1"). Without it the connection is
// encrypted but the server's identity is NOT checked.
// #define SERVER_CA_CERT R"PEM(
// -----BEGIN CERTIFICATE-----
// ...
// -----END CERTIFICATE-----
// )PEM"
