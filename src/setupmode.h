#pragma once

// Setup mode: the pager opens its own WiFi network ("Pager-XXXX", password shown
// on screen with a QR code) and serves a configuration page at 192.168.4.1
// (phones usually open it automatically as a captive portal). Users enter the
// WiFi network/password (e.g. their iotroam device password); the admin enters
// the server URL and device token. Saving restarts the pager.
//
// Entered when the pager is not configured, when KEY is held during power-up,
// or by holding KEY on the info screen. Never returns (restarts the device).
namespace setupmode {
[[noreturn]] void run();
}
