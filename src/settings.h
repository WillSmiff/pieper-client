#pragma once
#include <Arduino.h>

// Per-device settings, stored in NVS and edited in setup mode. Build-time
// defaults can be given in include/defaults.h (see defaults.example.h).
struct Settings {
    String wifiSsid;       // primary network, e.g. "iotroam"
    String wifiPassword;
    String wifi2Ssid;      // optional second network (home, hotspot)
    String wifi2Password;
    String serverHost;
    uint16_t serverPort = 443;
    bool serverTls = true;
    String serverPath = "/ws/device";
    String deviceToken;
    bool soundOn = true;       // chime on new pages (needs a buzzer on PIN_BUZZER)
    bool vibrationOn = true;   // vibrate on new pages (needs a motor on PIN_VIBRATION)

    bool hasWifi() const { return !wifiSsid.isEmpty() || !wifi2Ssid.isEmpty(); }
    bool hasServer() const { return !serverHost.isEmpty() && !deviceToken.isEmpty(); }
    bool complete() const { return hasWifi() && hasServer(); }
};

namespace settings {
void begin();                    // loads from NVS (falling back to build defaults)
const Settings& get();
void save(const Settings& s);
void factoryReset();             // wipes settings and stored pages
String macAddress();             // station MAC, e.g. "24:58:7C:AB:CD:EF" (register this in iotroam)
}  // namespace settings
