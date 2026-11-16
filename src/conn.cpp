#include "conn.h"

#include <ArduinoJson.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <WiFiMulti.h>

#include "config.h"
#include "text.h"

namespace {

struct Network {
    const char* ssid;
    const char* password;
};
const Network NETWORKS[] = WIFI_NETWORKS;

WiFiMulti wifiMulti;
WebSocketsClient ws;
conn::PageHandler onPage = nullptr;

bool wsStarted = false;
bool wsConnected = false;
bool timeConfigured = false;
uint32_t lastWifiAttempt = 0;
String device;
String error;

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
        page.text = utf8ToAscii(doc["text"] | "");
        page.ts = parseIsoUtc(doc["ts"] | "");
        page.unread = true;
        if (page.id == 0) return;
        if (onPage) onPage(page);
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
            error = "";
            sendSync();
            break;
        case WStype_DISCONNECTED:
            if (wsConnected) log_i("websocket disconnected");
            wsConnected = false;
            if (error.isEmpty()) error = "server unreachable";
            break;
        case WStype_TEXT:
            handleMessage(payload, length);
            break;
        case WStype_ERROR:
            error = length ? String((const char*)payload) : String("websocket error");
            log_w("websocket error: %s", error.c_str());
            break;
        default:
            break;
    }
}

void startWebSocket() {
#if SERVER_TLS
#ifdef SERVER_CA_CERT
    ws.beginSslWithCA(SERVER_HOST, SERVER_PORT, SERVER_PATH, SERVER_CA_CERT);
#else
    ws.beginSSL(SERVER_HOST, SERVER_PORT, SERVER_PATH);  // encrypted, server NOT verified
#endif
#else
    ws.begin(SERVER_HOST, SERVER_PORT, SERVER_PATH);
#endif
    ws.setExtraHeaders("Authorization: Bearer " DEVICE_TOKEN);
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
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("pager");
    WiFi.setAutoReconnect(true);
    for (const Network& n : NETWORKS) wifiMulti.addAP(n.ssid, n.password);
}

void loop() {
    if (WiFi.status() != WL_CONNECTED) {
        wsConnected = false;
        // wifiMulti.run() blocks while scanning, so don't hammer it.
        if (millis() - lastWifiAttempt > 10000 || lastWifiAttempt == 0) {
            lastWifiAttempt = millis();
            if (wifiMulti.run(8000) == WL_CONNECTED) {
                log_i("WiFi connected to %s, IP %s", WiFi.SSID().c_str(),
                      WiFi.localIP().toString().c_str());
            }
        }
        if (WiFi.status() != WL_CONNECTED) return;
    }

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

const char* lastError() { return error.c_str(); }

}  // namespace conn
