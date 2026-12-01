#include "setupmode.h"

#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>

#include <vector>

#include "config.h"
#include "settings.h"
#include "alert.h"
#include "touch.h"
#include "ui.h"

namespace {

WebServer server(80);
DNSServer dns;
String apSsid;
String apPassword;
std::vector<String> nearby;  // SSIDs seen when setup mode started

String htmlEscape(const String& in) {
    String out;
    out.reserve(in.length() + 8);
    for (char c : in) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += c;
        }
    }
    return out;
}

String serverUrl(const Settings& s) {
    if (s.serverHost.isEmpty()) return "";
    String url = s.serverTls ? "wss://" : "ws://";
    url += s.serverHost;
    if (s.serverPort != (s.serverTls ? 443 : 80)) url += ":" + String(s.serverPort);
    url += s.serverPath;
    return url;
}

// Parses ws://host[:port][/path] or wss://... (scheme optional, defaults to wss).
bool parseServerUrl(String url, Settings& s) {
    url.trim();
    bool tls = true;
    if (url.startsWith("wss://")) url = url.substring(6);
    else if (url.startsWith("ws://")) { tls = false; url = url.substring(5); }
    else if (url.startsWith("https://")) url = url.substring(8);
    else if (url.startsWith("http://")) { tls = false; url = url.substring(7); }

    String path = "/ws/device";
    int slash = url.indexOf('/');
    if (slash >= 0) {
        if (slash + 1 < (int)url.length()) path = url.substring(slash);
        url = url.substring(0, slash);
    }
    long port = tls ? 443 : 80;
    int colon = url.lastIndexOf(':');
    if (colon >= 0) {
        port = url.substring(colon + 1).toInt();
        url = url.substring(0, colon);
    }
    if (url.isEmpty() || port < 1 || port > 65535 || url.indexOf(' ') >= 0) return false;
    s.serverHost = url;
    s.serverPort = (uint16_t)port;
    s.serverTls = tls;
    s.serverPath = path;
    return true;
}

const char* PAGE_HEAD = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Pager setup</title>
<style>
body{font:16px/1.4 system-ui,sans-serif;margin:0;background:#f4f5f7;color:#1d2330}
main{max-width:480px;margin:0 auto;padding:16px}
h1{font-size:1.3rem}h2{font-size:1rem;margin:1.2rem 0 .4rem}
fieldset{border:1px solid #dde1e7;border-radius:10px;background:#fff;padding:.6rem 1rem 1rem;margin:0 0 1rem}
legend{font-weight:600;padding:0 .3rem}
label{display:block;font-weight:600;margin:.6rem 0 .2rem}
label.check{font-weight:normal;display:flex;align-items:center;gap:.5rem}
input[type=text],input[type=password]{display:block;width:100%;box-sizing:border-box;padding:.55rem .6rem;font:inherit;border:1px solid #c9ced6;border-radius:8px}
.hint{color:#6b7280;font-size:.85rem;font-weight:normal}
button{font:inherit;font-weight:600;background:#2563eb;color:#fff;border:0;border-radius:8px;padding:.7rem 1.2rem;width:100%}
button.danger{background:#fff;color:#b91c1c;border:1px solid #dde1e7;width:auto}
.err{background:#fee2e2;border:1px solid #fca5a5;border-radius:8px;padding:.6rem .8rem}
code{font-size:1.05rem;background:#eef0f3;padding:.1rem .35rem;border-radius:4px}
</style></head><body><main>)HTML";

const char* PAGE_TAIL = "</main></body></html>";

String passwordField(const char* name, bool saved) {
    String html = "<input type=password name=";
    html += name;
    html += " autocomplete=off placeholder=\"";
    html += saved ? "saved - leave empty to keep" : "";
    html += "\">";
    return html;
}

void sendForm(const Settings& s, const String& error) {
    const Settings& saved = settings::get();
    String html = PAGE_HEAD;
    html += "<h1>Pager setup</h1>";
    if (!error.isEmpty()) html += "<p class=err>" + htmlEscape(error) + "</p>";
    html += "<p>MAC address: <code>" + settings::macAddress() +
            "</code><br><span class=hint>Register this address in the iotroam portal to "
            "get this pager's WiFi password.</span></p>";

    html += "<form method=post action=/save>";
    html += "<datalist id=nets>";
    for (const String& n : nearby) html += "<option value=\"" + htmlEscape(n) + "\">";
    html += "</datalist>";

    html += "<fieldset><legend>WiFi</legend>";
    html += "<label>Network <input type=text name=ssid list=nets autocapitalize=off value=\"" +
            htmlEscape(s.wifiSsid) + "\"></label>";
    html += "<label>Password " + passwordField("pass", !saved.wifiPassword.isEmpty()) + "</label>";
    html += "<label>Second network <span class=hint>(optional, e.g. home or phone hotspot)</span>"
            "<input type=text name=ssid2 list=nets autocapitalize=off value=\"" +
            htmlEscape(s.wifi2Ssid) + "\"></label>";
    html += "<label>Password " + passwordField("pass2", !saved.wifi2Password.isEmpty()) + "</label>";
    html += "</fieldset>";

    html += "<fieldset><legend>Pager server</legend>";
    html += "<label>Server address <span class=hint>e.g. wss://pager.example.com/ws/device</span>"
            "<input type=text name=server autocapitalize=off value=\"" +
            htmlEscape(serverUrl(s)) + "\"></label>";
    html += "<label>Device token <span class=hint>from <code>manage.py add-device</code></span>" +
            passwordField("token", !saved.deviceToken.isEmpty()) + "</label>";
    html += "</fieldset>";

    html += "<fieldset><legend>New page alert</legend>";
    html += String("<label class=check><input type=checkbox name=sound") +
            (s.soundOn ? " checked" : "") + "> Chime" +
            (alert::hasBuzzer() ? "" : " <span class=hint>(no buzzer in this build)</span>") +
            "</label>";
    html += String("<label class=check><input type=checkbox name=vibrate") +
            (s.vibrationOn ? " checked" : "") + "> Vibrate" +
            (alert::hasMotor() ? "" : " <span class=hint>(no motor in this build)</span>") +
            "</label>";
    html += "</fieldset>";

    html += "<button type=submit>Save and restart</button></form>";

    html += "<h2>Factory reset</h2><form method=post action=/reset "
            "onsubmit=\"return confirm('Erase all settings and stored pages?')\">"
            "<p class=hint>Erases WiFi, server and token settings and all stored pages.</p>"
            "<button class=danger type=submit>Erase everything</button></form>";
    html += PAGE_TAIL;
    server.send(error.isEmpty() ? 200 : 400, "text/html", html);
}

void sendMessage(const String& title, const String& body) {
    String html = PAGE_HEAD;
    html += "<h1>" + htmlEscape(title) + "</h1><p>" + htmlEscape(body) + "</p>";
    html += PAGE_TAIL;
    server.send(200, "text/html", html);
}

[[noreturn]] void restartSoon() {
    delay(1500);  // let the HTTP response go out
    ESP.restart();
    while (true) {}
}

void handleSave() {
    Settings s = settings::get();
    String arg;

    s.wifiSsid = server.arg("ssid");
    s.wifiSsid.trim();
    if (!(arg = server.arg("pass")).isEmpty()) s.wifiPassword = arg;

    s.wifi2Ssid = server.arg("ssid2");
    s.wifi2Ssid.trim();
    if (s.wifi2Ssid.isEmpty()) s.wifi2Password = "";
    else if (!(arg = server.arg("pass2")).isEmpty()) s.wifi2Password = arg;

    String error;
    String url = server.arg("server");
    url.trim();
    if (url.isEmpty()) s.serverHost = "";
    else if (!parseServerUrl(url, s)) error = "The server address is not valid.";

    arg = server.arg("token");
    arg.trim();
    if (!arg.isEmpty()) s.deviceToken = arg;

    s.soundOn = server.hasArg("sound");  // unchecked boxes are not submitted
    s.vibrationOn = server.hasArg("vibrate");

    if (error.isEmpty() && !s.hasWifi()) error = "Enter a WiFi network.";
    if (error.isEmpty() && s.serverHost.isEmpty()) error = "Enter the server address.";
    if (error.isEmpty() && s.deviceToken.isEmpty()) error = "Enter the device token.";
    if (error.isEmpty() && ((s.wifiPassword.length() && s.wifiPassword.length() < 8) ||
                            (s.wifi2Password.length() && s.wifi2Password.length() < 8)))
        error = "WiFi passwords are at least 8 characters.";
    if (!error.isEmpty()) {
        sendForm(s, error);
        return;
    }

    settings::save(s);
    sendMessage("Saved", "The pager restarts now and connects to " +
                             (s.wifiSsid.isEmpty() ? s.wifi2Ssid : s.wifiSsid) + ".");
    restartSoon();
}

void handleReset() {
    settings::factoryReset();
    sendMessage("Erased", "All settings and pages were erased. The pager restarts in setup mode.");
    restartSoon();
}

void redirectToPortal() {
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    server.send(302, "text/plain", "");
}

void scanNearby() {
    int n = WiFi.scanNetworks();
    for (int i = 0; i < n; i++) {
        String ssid = WiFi.SSID(i);
        if (ssid.isEmpty()) continue;
        bool dup = false;
        for (const String& s : nearby) dup |= (s == ssid);
        if (!dup) nearby.push_back(ssid);
        if (nearby.size() >= 20) break;
    }
    WiFi.scanDelete();
}

}  // namespace

namespace setupmode {

void run() {
    String mac = settings::macAddress();
    String suffix = mac.substring(12, 14) + mac.substring(15, 17);
    apSsid = SETUP_AP_PREFIX + suffix;
    char pw[9];
    snprintf(pw, sizeof pw, "%08lu", (unsigned long)(esp_random() % 100000000UL));
    apPassword = pw;

    ui::renderSetup(apSsid, apPassword, mac, "scanning WiFi...");

    WiFi.persistent(false);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP_STA);
    scanNearby();
    WiFi.softAP(apSsid.c_str(), apPassword.c_str());
    delay(100);
    IPAddress ip = WiFi.softAPIP();
    dns.start(53, "*", ip);  // captive portal: every hostname resolves to us

    server.on("/", HTTP_GET, [] { sendForm(settings::get(), ""); });
    server.on("/save", HTTP_POST, handleSave);
    server.on("/reset", HTTP_POST, handleReset);
    server.onNotFound(redirectToPortal);
    server.begin();

    ui::renderSetup(apSsid, apPassword, mac, ("open " + ip.toString()).c_str());
    Serial.printf("setup mode: join %s (password %s), open http://%s\n", apSsid.c_str(),
                  apPassword.c_str(), ip.toString().c_str());

    uint32_t started = millis();
    bool bootWasDown = digitalRead(PIN_BUTTON_BOOT) == LOW;  // ignore a press already in progress
    bool bootPressedHere = false;
    while (true) {
        dns.processNextRequest();
        server.handleClient();

        // Touch boards: a long press anywhere on the screen leaves setup mode.
        if (touch::poll().type == touch::Gesture::LongPress) ESP.restart();

        // A full BOOT click leaves setup mode. Restart on release, never while GPIO0 is low.
        bool bootDown = digitalRead(PIN_BUTTON_BOOT) == LOW;
        if (bootDown) bootPressedHere |= !bootWasDown;
        else if (bootPressedHere) ESP.restart();
        bootWasDown = bootDown;

        if (millis() - started > SETUP_TIMEOUT_MS) ESP.restart();
        delay(2);
    }
}

}  // namespace setupmode
