#include "conn.h"

#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <mbedtls/base64.h>

#include "config.h"
#include "settings.h"
#include "text.h"

namespace {

WiFiMulti wifiMulti;
WebSocketsClient ws;
conn::PageHandler onPage = nullptr;

bool wsStarted = false;
bool wsConnected = false;
bool timeConfigured = false;
uint32_t lastWifiAttempt = 0;
String device;
String wsError;
volatile int wifiFailReason = 0;  // last disconnect reason from the WiFi driver (0 = none)

void sendJson(const JsonDocument& doc) {
    String out;
    serializeJson(doc, out);
    ws.sendTXT(out);
}

void sendSync() {
    JsonDocument doc;
    doc["type"] = "sync";
    doc["since"] = store::lastId();
    sendJson(doc);
}

void sendAck(uint32_t id) {
    JsonDocument doc;
    doc["type"] = "ack";
    doc["id"] = id;
    sendJson(doc);
}

uint8_t imageBuf[IMAGE_BYTES];

// Validates and base64-decodes a drawing ({"width","height","format","data"}) into imageBuf.
bool decodeImage(JsonVariantConst img) {
    if ((img["width"] | 0) != IMAGE_W || (img["height"] | 0) != IMAGE_H) return false;
    if (strcmp(img["format"] | "", "1bpp") != 0) return false;
    const char* b64 = img["data"] | "";
    size_t written = 0;
    int rc = mbedtls_base64_decode(imageBuf, sizeof imageBuf, &written,
                                   reinterpret_cast<const unsigned char*>(b64), strlen(b64));
    return rc == 0 && written == IMAGE_BYTES;
}

void handleMessage(const uint8_t* payload, size_t len) {
    JsonDocument doc;
    if (deserializeJson(doc, payload, len)) {
        log_w("ignoring invalid JSON from server");
        return;
    }
    const char* type = doc["type"] | "";

    if (strcmp(type, "page") == 0) {
        Page page;
        page.id = doc["id"] | 0u;
        page.from = utf8ToAscii(doc["from"] | "?");
        page.text = sanitizeUtf8(doc["text"] | "");  // accents kept for the smooth fonts
        page.ts = parseIsoUtc(doc["ts"] | "");
        page.unread = true;
        if (page.id == 0) return;

        const uint8_t* image = nullptr;
        JsonVariantConst img = doc["image"];
        if (!img.isNull()) {
            if (decodeImage(img)) {
                image = imageBuf;
            } else {
                log_w("page #%u: unsupported or corrupt drawing", page.id);
                if (!page.text.isEmpty()) page.text += "\n";
                page.text += "[drawing could not be shown]";
            }
        }
        if (onPage) onPage(page, image);
        // Ack even if we already had it: our previous ack may have been lost.
        sendAck(page.id);
    } else if (strcmp(type, "welcome") == 0) {
        device = String(doc["device"] | "");
        log_i("welcomed as %s", device.c_str());
    } else if (strcmp(type, "error") == 0) {
        log_w("server error: %s", (const char*)(doc["error"] | "?"));
    }
}

void onWsEvent(WStype_t type, uint8_t* payload, size_t length) {
    switch (type) {
        case WStype_CONNECTED:
            log_i("websocket connected");
            wsConnected = true;
            wsError = "";
            sendSync();
            break;
        case WStype_DISCONNECTED:
            if (wsConnected) log_i("websocket disconnected");
            wsConnected = false;
            if (wsError.isEmpty()) wsError = "server unreachable or token rejected";
            break;
        case WStype_TEXT:
            handleMessage(payload, length);
            break;
        case WStype_ERROR:
            wsError = length ? String((const char*)payload) : String("websocket error");
            log_w("websocket error: %s", wsError.c_str());
            break;
        default:
            break;
    }
}

void onWifiDisconnected(WiFiEvent_t, WiFiEventInfo_t info) {
    wifiFailReason = info.wifi_sta_disconnected.reason;
}

void startWebSocket() {
    const Settings& s = settings::get();
    if (s.serverTls) {
#ifdef SERVER_CA_CERT
        ws.beginSslWithCA(s.serverHost.c_str(), s.serverPort, s.serverPath.c_str(), SERVER_CA_CERT);
#else
        // Encrypted, but the server's identity is NOT verified.
        ws.beginSSL(s.serverHost.c_str(), s.serverPort, s.serverPath.c_str());
#endif
    } else {
        ws.begin(s.serverHost, s.serverPort, s.serverPath);
    }
    ws.setExtraHeaders(("Authorization: Bearer " + s.deviceToken).c_str());
    ws.onEvent(onWsEvent);
    ws.setReconnectInterval(5000);
    // Ping every 15 s; drop the link if 2 pongs in a row are missed.
    ws.enableHeartbeat(15000, 5000, 2);
    wsStarted = true;
}

}  // namespace

namespace conn {

void begin(PageHandler handler) {
    onPage = handler;
    const Settings& s = settings::get();
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("pager");
    WiFi.setAutoReconnect(true);
    WiFi.onEvent(onWifiDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    if (!s.wifiSsid.isEmpty()) wifiMulti.addAP(s.wifiSsid.c_str(), s.wifiPassword.c_str());
    if (!s.wifi2Ssid.isEmpty()) wifiMulti.addAP(s.wifi2Ssid.c_str(), s.wifi2Password.c_str());
}

void loop() {
    if (!settings::get().complete()) return;

    if (WiFi.status() != WL_CONNECTED) {
        wsConnected = false;
        // wifiMulti.run() blocks while scanning, so don't hammer it.
        if (millis() - lastWifiAttempt > 10000 || lastWifiAttempt == 0) {
            lastWifiAttempt = millis();
            wifiFailReason = 0;
            if (wifiMulti.run(8000) == WL_CONNECTED) {
                log_i("WiFi connected to %s, IP %s", WiFi.SSID().c_str(),
                      WiFi.localIP().toString().c_str());
            } else if (wifiFailReason == 0) {
                wifiFailReason = WIFI_REASON_NO_AP_FOUND;  // nothing known in range
            }
        }
        if (WiFi.status() != WL_CONNECTED) return;
    }
    wifiFailReason = 0;

    if (!timeConfigured) {
        configTzTime(TIMEZONE, NTP_SERVER);
        timeConfigured = true;
    }
    if (!wsStarted) startWebSocket();
    ws.loop();
}

State state() {
    if (WiFi.status() != WL_CONNECTED) return State::NoWifi;
    return wsConnected ? State::Online : State::Connecting;
}

const String& deviceName() { return device; }

const char* lastError() {
    if (!settings::get().complete()) return "not set up";
    if (WiFi.status() != WL_CONNECTED) {
        switch (wifiFailReason) {
            case 0: return "";
            case WIFI_REASON_NO_AP_FOUND: return "WiFi network not found";
            case WIFI_REASON_AUTH_FAIL:
            case WIFI_REASON_AUTH_EXPIRE:
            case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
            case WIFI_REASON_HANDSHAKE_TIMEOUT:
            case WIFI_REASON_MIC_FAILURE:
                return "WiFi password rejected";
            default: return "WiFi connection failed";
        }
    }
    return wsConnected ? "" : wsError.c_str();
}

bool wifiPasswordRejected() {
    return strcmp(lastError(), "WiFi password rejected") == 0;
}

}  // namespace conn
