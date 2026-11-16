#include "ui.h"

#include <TFT_eSPI.h>
#include <WiFi.h>

#include <vector>

#include "config.h"
#include "conn.h"
#include "store.h"
#include "text.h"

namespace {

TFT_eSPI tft;
TFT_eSprite spr(&tft);  // full-screen frame buffer -> flicker-free redraws

constexpr int W = 320;
constexpr int H = 170;
constexpr int STATUS_H = 22;
constexpr int PAD = 6;

constexpr uint16_t COL_BG = TFT_BLACK;
constexpr uint16_t COL_FG = TFT_WHITE;
constexpr uint16_t COL_DIM = 0x8410;      // grey
constexpr uint16_t COL_BAR = 0x18E3;      // dark grey
constexpr uint16_t COL_ACCENT = 0x05FF;   // light blue
constexpr uint16_t COL_ALERT = TFT_RED;
constexpr uint16_t COL_OK = TFT_GREEN;
constexpr uint16_t COL_WARN = TFT_ORANGE;

// ------------------------------------------------------------ text layout

struct Font {
    const GFXfont* gfx;  // nullptr -> built-in font 2
};
const Font BODY_FONTS[] = {{&FreeSans12pt7b}, {&FreeSans9pt7b}, {nullptr}};

void useFont(const Font& f) {
    if (f.gfx) spr.setFreeFont(f.gfx);
    else spr.setTextFont(2);
}

// Greedy word wrap using the sprite's current font.
std::vector<String> wrap(const String& text, int maxWidth) {
    std::vector<String> lines;
    int start = 0;
    while (start <= (int)text.length()) {
        int nl = text.indexOf('\n', start);
        String para = text.substring(start, nl < 0 ? text.length() : nl);
        start = nl < 0 ? text.length() + 1 : nl + 1;

        String line;
        int pos = 0;
        while (pos < (int)para.length()) {
            int sp = para.indexOf(' ', pos);
            String word = para.substring(pos, sp < 0 ? para.length() : sp);
            pos = sp < 0 ? para.length() : sp + 1;
            if (word.isEmpty()) continue;

            String candidate = line.isEmpty() ? word : line + " " + word;
            if (spr.textWidth(candidate) <= maxWidth) {
                line = candidate;
                continue;
            }
            if (!line.isEmpty()) lines.push_back(line);
            // Hard-break words that are wider than a whole line.
            while (spr.textWidth(word) > maxWidth) {
                int n = word.length() - 1;
                while (n > 1 && spr.textWidth(word.substring(0, n)) > maxWidth) n--;
                lines.push_back(word.substring(0, n));
                word = word.substring(n);
            }
            line = word;
        }
        lines.push_back(line);
    }
    // Drop trailing blank lines.
    while (!lines.empty() && lines.back().isEmpty()) lines.pop_back();
    return lines;
}

// Draws text into the box, picking the largest font that fits; truncates if even
// the smallest one doesn't.
void drawWrapped(const String& text, int x, int y, int w, int h) {
    std::vector<String> lines;
    int lineH = 0;
    for (const Font& f : BODY_FONTS) {
        useFont(f);
        lineH = spr.fontHeight() + (f.gfx ? 0 : 2);
        lines = wrap(text, w);
        if ((int)lines.size() * lineH <= h) break;
    }
    int maxLines = h / lineH;
    if ((int)lines.size() > maxLines) {
        lines.resize(maxLines);
        lines.back() += "...";
    }
    spr.setTextDatum(TL_DATUM);
    for (size_t i = 0; i < lines.size(); i++) spr.drawString(lines[i], x, y + i * lineH);
}

// ------------------------------------------------------------ status bar

void drawWifi(int x, int y) {
    int bars = 0;
    if (WiFi.status() == WL_CONNECTED) {
        long rssi = WiFi.RSSI();
        bars = rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1;
    }
    for (int i = 0; i < 4; i++) {
        int bh = 4 + i * 3;
        spr.fillRect(x + i * 5, y + 14 - bh, 3, bh, i < bars ? COL_FG : COL_BAR);
    }
}

void drawBattery(int x, int y) {
    float v = ui::batteryVolts();
    spr.drawRect(x, y + 3, 24, 11, COL_FG);
    spr.fillRect(x + 24, y + 6, 2, 5, COL_FG);
    if (v > 4.35f || v < 2.5f) {  // on USB power (or no battery attached)
        spr.setTextFont(1);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(COL_FG);
        spr.drawString("USB", x + 12, y + 9);
        return;
    }
    float pct = constrain((v - 3.3f) / (4.15f - 3.3f), 0.0f, 1.0f);
    uint16_t c = pct < 0.15f ? COL_ALERT : pct < 0.35f ? COL_WARN : COL_OK;
    spr.fillRect(x + 2, y + 5, (int)(20 * pct + 0.5f), 7, c);
}

void drawStatusBar(const ui::View& v) {
    bool flash = v.alerting && v.flashPhase;
    spr.fillRect(0, 0, W, STATUS_H, flash ? COL_ALERT : COL_BAR);
    spr.setTextFont(2);
    spr.setTextDatum(ML_DATUM);
    spr.setTextColor(COL_FG);

    // Left: clock
    time_t now = time(nullptr);
    if (now > 1700000000) {
        struct tm t;
        localtime_r(&now, &t);
        char buf[8];
        strftime(buf, sizeof buf, "%H:%M", &t);
        spr.drawString(buf, PAD, STATUS_H / 2);
    }

    // Middle: alert text or connection state
    spr.setTextDatum(MC_DATUM);
    const char* label;
    uint16_t col = COL_FG;
    switch (conn::state()) {
        case conn::State::NoWifi: label = "no WiFi"; col = COL_WARN; break;
        case conn::State::Connecting: label = "connecting..."; col = COL_WARN; break;
        default: label = conn::deviceName().isEmpty() ? "online" : conn::deviceName().c_str();
    }
    size_t unread = store::unreadCount();
    String mid = label;
    if (unread) {
        mid = String(unread) + " NEW";
        col = flash ? COL_FG : COL_ALERT;
    }
    spr.setTextColor(col);
    spr.drawString(mid, W / 2, STATUS_H / 2);

    // Right: WiFi + battery
    drawWifi(W - 64, 3);
    drawBattery(W - 34, 2);
}

// ------------------------------------------------------------ screens

void drawEmpty() {
    spr.setTextColor(COL_DIM);
    spr.setTextDatum(MC_DATUM);
    spr.setFreeFont(&FreeSans12pt7b);
    spr.drawString("No pages yet", W / 2, 80);
    spr.setTextFont(2);
    spr.drawString("KEY: older   BOOT: newer   hold BOOT: info", W / 2, H - 14);
}

void drawPage(const ui::View& v) {
    const Page& p = store::get(v.pageIndex);
    int y = STATUS_H + 4;

    // Header: sender + time on the left, position on the right
    spr.setTextFont(2);
    spr.setTextDatum(TL_DATUM);
    spr.setTextColor(p.unread ? COL_ALERT : COL_ACCENT);
    String header = p.from;
    String when = formatPageTime(p.ts);
    if (!when.isEmpty()) header += "  " + when;
    spr.drawString(header, PAD, y);
    spr.setTextDatum(TR_DATUM);
    spr.setTextColor(COL_DIM);
    spr.drawString(String(v.pageIndex + 1) + "/" + String(store::count()), W - PAD, y);
    y += 18;
    spr.drawFastHLine(PAD, y, W - 2 * PAD, COL_BAR);
    y += 4;

    spr.setTextColor(COL_FG);
    drawWrapped(p.text, PAD, y, W - 2 * PAD, H - y - 2);
}

void drawInfo() {
    spr.setTextFont(2);
    spr.setTextDatum(TL_DATUM);
    spr.setTextColor(COL_FG);
    int y = STATUS_H + 4;
    auto row = [&](const char* k, const String& val) {
        spr.setTextColor(COL_DIM);
        spr.drawString(k, PAD, y);
        spr.setTextColor(COL_FG);
        spr.drawString(val, 90, y);
        y += 16;
    };
    const char* st = conn::state() == conn::State::Online       ? "online"
                     : conn::state() == conn::State::Connecting ? "connecting"
                                                                : "no WiFi";
    String server = String(SERVER_TLS ? "wss://" : "ws://") + SERVER_HOST + ":" + SERVER_PORT;
    row("Device", conn::deviceName().isEmpty() ? String("-") : conn::deviceName());
    row("Server", server);
    row("Link", String(st) + (*conn::lastError() && conn::state() != conn::State::Online
                                  ? String(" (") + conn::lastError() + ")"
                                  : String("")));
    row("WiFi", WiFi.status() == WL_CONNECTED
                    ? WiFi.SSID() + "  " + WiFi.RSSI() + " dBm  " + WiFi.localIP().toString()
                    : String("-"));
    row("Battery", String(ui::batteryVolts(), 2) + " V");
    row("Last page", "#" + String(store::lastId()));
    row("Uptime", String(millis() / 60000) + " min, heap " + String(ESP.getFreeHeap() / 1024) + " kB");
    row("Firmware", FIRMWARE_VERSION);
}

}  // namespace

namespace ui {

void begin() {
    tft.init();
    tft.setRotation(1);  // landscape, 320x170
    tft.fillScreen(COL_BG);
    spr.setColorDepth(16);
    if (!spr.createSprite(W, H)) log_e("not enough memory for frame buffer");
    spr.setTextWrap(false);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(PIN_LCD_BL, 5000, 8);
#else
    ledcSetup(0, 5000, 8);
    ledcAttachPin(PIN_LCD_BL, 0);
#endif
    setBacklight(BRIGHTNESS);
    analogReadResolution(12);
}

void setBacklight(uint8_t level) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(PIN_LCD_BL, level);
#else
    ledcWrite(0, level);
#endif
}

void render(const View& v) {
    spr.fillSprite(COL_BG);
    drawStatusBar(v);
    if (v.infoScreen) drawInfo();
    else if (store::count() == 0) drawEmpty();
    else drawPage(v);
    spr.pushSprite(0, 0);
}

float batteryVolts() {
    uint32_t mv = 0;
    for (int i = 0; i < 4; i++) mv += analogReadMilliVolts(PIN_BAT_VOLT);
    return mv / 4 * 2 / 1000.0f;  // 1:2 voltage divider on the board
}

}  // namespace ui
