#pragma once
#include <Arduino.h>

#include "store.h"

// WiFi + WebSocket link to the pager server (see the server README for the protocol).
namespace conn {

enum class State { NoWifi, Connecting, Online };

// Called for every page the server sends (including re-sent ones after a sync).
// image is IMAGE_BYTES of 1bpp drawing data, or nullptr for text pages.
// Return true if the page was new.
using PageHandler = bool (*)(const Page&, const uint8_t* image);

void begin(PageHandler handler);
void loop();

State state();
const String& deviceName();  // as registered on the server (empty until welcomed)
const char* lastError();     // human-readable reason for the last disconnect, or ""
bool wifiPasswordRejected(); // wrong password, or (on iotroam) device registration expired

}  // namespace conn
