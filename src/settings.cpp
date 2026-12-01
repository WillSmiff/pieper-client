#include "settings.h"

#include <Preferences.h>
#include <esp_mac.h>

#include "config.h"
#include "store.h"

#ifndef DEFAULT_WIFI_SSID
#define DEFAULT_WIFI_SSID "iotroam"
#endif
#ifndef DEFAULT_WIFI_PASSWORD
#define DEFAULT_WIFI_PASSWORD ""
#endif
#ifndef DEFAULT_SERVER_HOST
#define DEFAULT_SERVER_HOST ""
#endif
#ifndef DEFAULT_SERVER_PORT
#define DEFAULT_SERVER_PORT 443
#endif
#ifndef DEFAULT_SERVER_TLS
#define DEFAULT_SERVER_TLS 1
#endif
#ifndef DEFAULT_SERVER_PATH
#define DEFAULT_SERVER_PATH "/ws/device"
#endif
#ifndef DEFAULT_DEVICE_TOKEN
#define DEFAULT_DEVICE_TOKEN ""
#endif

namespace {
Preferences prefs;
Settings current;
}  // namespace

namespace settings {

void begin() {
    prefs.begin("cfg", false);
    current.wifiSsid = prefs.getString("ssid", DEFAULT_WIFI_SSID);
    current.wifiPassword = prefs.getString("pass", DEFAULT_WIFI_PASSWORD);
    current.wifi2Ssid = prefs.getString("ssid2", "");
    current.wifi2Password = prefs.getString("pass2", "");
    current.serverHost = prefs.getString("host", DEFAULT_SERVER_HOST);
    current.serverPort = prefs.getUShort("port", DEFAULT_SERVER_PORT);
    current.serverTls = prefs.getBool("tls", DEFAULT_SERVER_TLS);
    current.serverPath = prefs.getString("path", DEFAULT_SERVER_PATH);
    current.deviceToken = prefs.getString("token", DEFAULT_DEVICE_TOKEN);
    current.soundOn = prefs.getBool("sound", true);
    current.vibrationOn = prefs.getBool("vibrate", true);
}

const Settings& get() { return current; }

void save(const Settings& s) {
    prefs.putString("ssid", s.wifiSsid);
    prefs.putString("pass", s.wifiPassword);
    prefs.putString("ssid2", s.wifi2Ssid);
    prefs.putString("pass2", s.wifi2Password);
    prefs.putString("host", s.serverHost);
    prefs.putUShort("port", s.serverPort);
    prefs.putBool("tls", s.serverTls);
    prefs.putString("path", s.serverPath);
    prefs.putString("token", s.deviceToken);
    prefs.putBool("sound", s.soundOn);
    prefs.putBool("vibrate", s.vibrationOn);
    current = s;
}

void factoryReset() {
    prefs.clear();
    store::clear();  // pages and drawings
}

String macAddress() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char buf[18];
    snprintf(buf, sizeof buf, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5]);
    return String(buf);
}

}  // namespace settings
