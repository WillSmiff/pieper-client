#include "ui.h"

#include <TFT_eSPI.h>
#include <WiFi.h>
#include <qrcode.h>

#include <vector>

#include "config.h"
#include "fonts/dejavu_14.h"
#include "fonts/dejavu_18.h"
#include "fonts/dejavu_23.h"
#include "fonts/dejavu_bold_33.h"
#include "fonts/dejavu_bold_44.h"
#include "alert.h"
#include "badges.h"
#include "conn.h"
#include "settings.h"
#include "touch.h"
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

// Anti-aliased .vlw fonts (tools/make_vlw.py) with ASCII, Latin-1 and a few extras, so
// message text keeps its accents. Text is drawn on the baseline: accents on capitals
// stick out above the ASCII line box instead of pushing all lines down.
struct Font {
    const uint8_t* data;
    int ascent;  // ASCII ascent as printed by make_vlw.py (line top to baseline)
    int lineH;   // line spacing; tighter than the font's own for the big sizes
};
// Largest first. Short pages get big bold text; longer ones step down. With the
// ~120 px message area: 44 px = 2 lines, 33 px = 3, 23 px = 4, 18 px = 5, 14 px = 6.
const Font BODY_FONTS[] = {
    {dejavu_bold_44, 35, 46},
    {dejavu_bold_33, 26, 35},
    {dejavu_23, 18, 29},
    {dejavu_18, 14, 22},
    {dejavu_14, 11, 18},
};
const Font SMALL_FONT = {dejavu_14, 11, 16};  // labels and captions on drawings
const char* const ELLIPSIS = "\xE2\x80\xA6";  // U+2026, in the smooth fonts
constexpr int CENTER_MAX_LINES = 2;  // pages of up to this many lines are centred

// While a smooth font is loaded, TFT_eSPI uses it for all text (setFreeFont/setTextFont
// don't unload it), so it must be released after use.
const uint8_t* loadedSmooth = nullptr;

void releaseSmoothFont() {
    if (loadedSmooth) {
        spr.unloadFont();
        loadedSmooth = nullptr;
    }
}

void useFont(const Font& f) {
    if (loadedSmooth != f.data) {
        spr.loadFont(f.data);
        loadedSmooth = f.data;
    }
}

// Largest index <= i that is not inside a UTF-8 sequence (minimum 1).
int utf8Boundary(const String& s, int i) {
    while (i > 1 && ((uint8_t)s[i] & 0xC0) == 0x80) i--;
    return i;
}

// Greedy word wrap using the sprite's current font. Sets *hardBreak if a word was wider
// than a line and had to be split.
std::vector<String> wrap(const String& text, int maxWidth, bool* hardBreak = nullptr) {
    if (hardBreak) *hardBreak = false;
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
                if (hardBreak) *hardBreak = true;
                int n = utf8Boundary(word, word.length() - 1);
                while (n > 1 && spr.textWidth(word.substring(0, n)) > maxWidth)
                    n = utf8Boundary(word, n - 1);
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

// Draws text into the box using the largest font it fits in without splitting words
// (truncating if even the smallest font doesn't fit). Short texts (1-2 lines) are
// centred in the box; longer ones are left-aligned from the top.
void drawWrapped(const String& text, int x, int y, int w, int h, uint16_t fg = COL_FG,
                 uint16_t bg = COL_BG) {
    std::vector<String> lines;
    int lineH = 0, ascent = 0;
    const size_t nFonts = sizeof BODY_FONTS / sizeof BODY_FONTS[0];
    for (size_t i = 0; i < nFonts; i++) {
        const Font& f = BODY_FONTS[i];
        useFont(f);
        lineH = f.lineH;
        ascent = f.ascent;
        bool hardBreak = false;
        lines = wrap(text, w, &hardBreak);
        bool last = i == nFonts - 1;
        if (last || ((int)lines.size() * lineH <= h && !hardBreak)) break;
    }
    int maxLines = h / lineH;
    if ((int)lines.size() > maxLines) {
        lines.resize(maxLines);
        lines.back() += ELLIPSIS;
    }

    // Smooth fonts blend their edges with the text background colour (not with what's
    // already in the frame buffer), so it must match the actual background.
    spr.setTextColor(fg, bg);
    if ((int)lines.size() <= CENTER_MAX_LINES) {
        int top = y + (h - (int)lines.size() * lineH) / 2;
        spr.setTextDatum(C_BASELINE);
        for (size_t i = 0; i < lines.size(); i++)
            spr.drawString(lines[i], x + w / 2, top + ascent + i * lineH);
    } else {
        spr.setTextDatum(L_BASELINE);
        for (size_t i = 0; i < lines.size(); i++)
            spr.drawString(lines[i], x, y + ascent + i * lineH);
    }
    releaseSmoothFont();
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
        case conn::State::NoWifi:
            label = *conn::lastError() ? conn::lastError() : "no WiFi";
            col = conn::wifiPasswordRejected() ? COL_ALERT : COL_WARN;
            break;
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
    spr.drawString("No pages yet", W / 2, 70);
    spr.setTextFont(2);
    if (conn::wifiPasswordRejected()) {
        // On iotroam this also happens when the device registration has expired.
        spr.setTextColor(COL_WARN);
        spr.drawString("WiFi password rejected - registration expired?", W / 2, 104);
        spr.drawString("Fix it in setup mode: hold BOOT, then hold KEY", W / 2, 122);
    }
    spr.setTextColor(COL_DIM);
    spr.drawString(touch::available() ? "Swipe: browse pages   Hold screen: info"
                                      : "KEY: older   BOOT: newer   hold BOOT: info",
                   W / 2, H - 14);
}

// Sender + time on the left, position ("2/10") on the right.
void drawHeader(const Page& p, const ui::View& v, int y) {
    spr.setTextFont(2);
    spr.setTextDatum(TL_DATUM);
    spr.setTextColor(p.unread ? COL_ALERT : COL_ACCENT);
    String header = p.from;
    String when = formatPageTime(p.ts);
    if (!when.isEmpty()) header += "  " + when;
    if (p.hasImage) header += "  (drawing)";
    spr.drawString(header, PAD, y);
    spr.setTextDatum(TR_DATUM);
    spr.setTextColor(COL_DIM);
    spr.drawString(String(v.pageIndex + 1) + "/" + String(store::count()), W - PAD, y);
}

// The drawing currently on screen, cached so the 1 s status refresh doesn't re-read flash.
uint8_t imageCache[IMAGE_BYTES];
uint32_t imageCacheId = 0;
bool imageCacheOk = false;

// Small labels on top of a drawing: "sender  time" in the corner with the least ink, the
// caption (max 2 lines) in the emptiest corner that's left. Keeps most of the drawing visible.
void drawBadges(const Page& p) {
    constexpr int MARGIN = 6;  // clear of the 4 px alert frame
    constexpr int PADX = 6;
    const int LINE_H = SMALL_FONT.lineH;
    useFont(SMALL_FONT);  // sender and caption; the caption may have accents

    String label = p.from;
    String when = formatPageTime(p.ts);
    if (!when.isEmpty()) label += "  " + when;
    int senderW = min(spr.textWidth(label) + 2 * PADX, W - 2 * MARGIN);
    int senderH = LINE_H + 5;

    std::vector<String> lines;
    int captionW = 0, captionH = 0;
    if (!p.text.isEmpty()) {
        lines = wrap(p.text, W - 2 * MARGIN - 2 * PADX);
        if (lines.size() > 2) {
            lines.resize(2);
            lines.back() += ELLIPSIS;
        }
        for (const String& l : lines) captionW = max(captionW, (int)spr.textWidth(l));
        captionW = min(captionW + 2 * PADX, W - 2 * MARGIN);
        captionH = lines.size() * LINE_H + 5;
    }

    badges::Placement pl = badges::place(imageCacheOk ? imageCache : nullptr, IMAGE_W, IMAGE_H,
                                         senderW, senderH, captionW, captionH, MARGIN);

    // Baseline 4 px + ascent below the box top leaves room for accents on capitals.
    const int base = 4 + SMALL_FONT.ascent;
    spr.setTextDatum(L_BASELINE);
    const badges::Box& s = pl.sender;
    spr.fillRoundRect(s.x, s.y, s.w, s.h, 5, COL_BG);
    spr.setTextColor(p.unread ? COL_ALERT : COL_ACCENT, COL_BG);
    spr.drawString(label, s.x + PADX, s.y + base);

    if (!pl.caption.empty()) {
        const badges::Box& c = pl.caption;
        spr.fillRoundRect(c.x, c.y, c.w, c.h, 5, COL_BG);
        spr.setTextColor(COL_FG, COL_BG);
        for (size_t i = 0; i < lines.size(); i++)
            spr.drawString(lines[i], c.x + PADX, c.y + base + i * LINE_H);
    }
    releaseSmoothFont();
}

void drawDrawing(const ui::View& v) {
    const Page& p = store::get(v.pageIndex);
    if (imageCacheId != p.id) {
        imageCacheOk = store::loadImage(p.id, imageCache);
        imageCacheId = p.id;
    }

    // Full screen at native resolution: black ink on white, like the web drawing pad.
    spr.fillSprite(TFT_WHITE);
    if (imageCacheOk) {
        spr.drawBitmap(0, 0, imageCache, IMAGE_W, IMAGE_H, TFT_BLACK);
    } else {
        spr.setTextFont(2);
        spr.setTextDatum(MC_DATUM);
        spr.setTextColor(COL_DIM);
        spr.drawString("drawing not available", W / 2, H / 2);
    }

    // New-page alert: flashing red frame.
    if (v.alerting && v.flashPhase)
        for (int i = 0; i < 4; i++) spr.drawRect(i, i, W - 2 * i, H - 2 * i, COL_ALERT);

    using D = ui::View::Details;
    D level = v.details;
    if (p.unread && level == D::None) level = D::Badge;  // new drawings always show the sender
    if (level == D::None) return;
    if (level == D::Badge) {
        drawBadges(p);
        return;
    }

    // Full overlay: status bar, header band, and the caption (max 2 lines) at the bottom.
    drawStatusBar(v);
    spr.fillRect(0, STATUS_H, W, 19, COL_BG);
    drawHeader(p, v, STATUS_H + 1);

    if (!p.text.isEmpty()) {
        useFont(SMALL_FONT);
        std::vector<String> lines = wrap(p.text, W - 2 * PAD);
        if (lines.size() > 2) {
            lines.resize(2);
            lines.back() += ELLIPSIS;
        }
        const int lineH = SMALL_FONT.lineH;
        int bandH = lines.size() * lineH + 7;
        spr.fillRect(0, H - bandH, W, bandH, COL_BG);
        spr.setTextDatum(L_BASELINE);
        spr.setTextColor(COL_FG, COL_BG);
        for (size_t i = 0; i < lines.size(); i++)
            spr.drawString(lines[i], PAD, H - bandH + 4 + SMALL_FONT.ascent + i * lineH);
        releaseSmoothFont();
    }
}

void drawPage(const ui::View& v) {
    const Page& p = store::get(v.pageIndex);
    int y = STATUS_H + 4;
    drawHeader(p, v, y);
    y += 18;
    spr.drawFastHLine(PAD, y, W - 2 * PAD, COL_BAR);
    y += 4;

    spr.setTextColor(COL_FG);
    drawWrapped(p.text, PAD, y, W - 2 * PAD, H - y - 2);
}

struct ChipRect {
    int x, y, w, h;
};

constexpr int CHIP_GAP = 6, CHIP_H = 28, CHIP_Y = H - CHIP_H - 2;

// Info screen: four buttons in a row.
ChipRect chipRect(ui::InfoButton b) {
    constexpr int w = (W - 2 * PAD - 3 * CHIP_GAP) / 4;
    int i = b == ui::InfoButton::Sound ? 0
            : b == ui::InfoButton::Vibration ? 1
            : b == ui::InfoButton::Clear ? 2
                                         : 3;
    return {PAD + i * (w + CHIP_GAP), CHIP_Y, w, CHIP_H};
}

// Clear-pages confirmation: two buttons.
ChipRect confirmRect(ui::ConfirmButton b) {
    constexpr int w = (W - 2 * PAD - CHIP_GAP) / 2;
    int i = b == ui::ConfirmButton::Clear ? 0 : 1;
    return {PAD + i * (w + CHIP_GAP), CHIP_Y, w, CHIP_H};
}

// Button with a label and a small hint line underneath (the physical-button shortcut).
void drawChip(const ChipRect& r, const String& label, const String& hint, uint16_t fill,
              uint16_t textCol, uint16_t hintCol) {
    spr.fillRoundRect(r.x, r.y, r.w, r.h, 6, fill);
    spr.setTextDatum(MC_DATUM);
    spr.setTextFont(2);
    spr.setTextColor(textCol);
    spr.drawString(label, r.x + r.w / 2, r.y + 10);
    spr.setTextFont(1);
    spr.setTextColor(hintCol);
    spr.drawString(hint, r.x + r.w / 2, r.y + r.h - 6);
}

bool hit(const ChipRect& r, int x, int y) {
    // Generous margins: fingertips are big compared to a 1.9" screen.
    return x >= r.x - 3 && x < r.x + r.w + 3 && y >= r.y - 10 && y < r.y + r.h + 4;
}

void drawConfirmClear() {
    size_t n = store::count();
    spr.setTextDatum(TL_DATUM);
    spr.setFreeFont(&FreeSansBold9pt7b);
    spr.setTextColor(COL_FG);
    spr.drawString("Clear stored pages?", PAD, STATUS_H + 10);
    spr.setTextFont(2);
    spr.setTextColor(COL_DIM);
    spr.drawString("All " + String(n) + (n == 1 ? " page" : " pages") +
                       " on this pager are deleted.",
                   PAD, STATUS_H + 40);
    spr.drawString("WiFi and server settings are kept, and", PAD, STATUS_H + 56);
    spr.drawString("the server's history is not affected.", PAD, STATUS_H + 72);

    drawChip(confirmRect(ui::ConfirmButton::Clear), "Clear", "hold KEY", COL_ALERT, COL_FG, COL_FG);
    drawChip(confirmRect(ui::ConfirmButton::Cancel), "Cancel", "BOOT", COL_BAR, COL_FG, COL_DIM);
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
    const Settings& s = settings::get();
    String server = String(s.serverTls ? "wss://" : "ws://") + s.serverHost + ":" + s.serverPort;
    row("Device", conn::deviceName().isEmpty() ? String("-") : conn::deviceName());
    row("Server", server);
    row("Link", String(st) + (*conn::lastError() && conn::state() != conn::State::Online
                                  ? String(" (") + conn::lastError() + ")"
                                  : String("")));
    row("WiFi", WiFi.status() == WL_CONNECTED
                    ? WiFi.SSID() + "  " + WiFi.RSSI() + " dBm  " + WiFi.localIP().toString()
                    : s.wifiSsid + (s.wifi2Ssid.isEmpty() ? "" : " / " + s.wifi2Ssid));
    row("MAC", settings::macAddress());
    row("Battery", String(ui::batteryVolts(), 2) + " V, up " + String(millis() / 60000) + " min");
    row("Firmware", String(FIRMWARE_VERSION) + ", last page #" + String(store::lastId()));

    // Bottom row: on-screen buttons (tap on touch boards; physical button shown underneath).
    // Toggles are filled when on; the hint line shows the state and the shortcut.
    auto toggle = [&](ui::InfoButton b, const char* label, bool fitted, bool on, const char* key) {
        String hint = !fitted ? String("not fitted") : String(on ? "on - " : "off - ") + key;
        bool active = fitted && on;
        drawChip(chipRect(b), label, hint, active ? COL_ACCENT : COL_BAR,
                 !fitted ? COL_DIM : active ? TFT_BLACK : COL_FG, active ? TFT_BLACK : COL_DIM);
    };
    toggle(ui::InfoButton::Sound, "Sound", alert::hasBuzzer(), s.soundOn, "KEY");
    toggle(ui::InfoButton::Vibration, "Vibrate", alert::hasMotor(), s.vibrationOn, "BOOT");
    drawChip(chipRect(ui::InfoButton::Clear), "Clear", "KEY+BOOT", COL_BAR,
             store::count() ? COL_FG : COL_DIM, COL_DIM);
    drawChip(chipRect(ui::InfoButton::Setup), "Setup", "hold KEY", COL_BAR, COL_FG, COL_DIM);
}

// QR code drawing: esp_qrcode_generate() hands the result to a plain C callback.
struct QrTarget {
    int x, y, box;
} qrTarget;

void drawQrCallback(esp_qrcode_handle_t qr) {
    int n = esp_qrcode_get_size(qr);
    int scale = max(1, qrTarget.box / (n + 4));  // 2-module quiet zone on each side
    int size = (n + 4) * scale;
    int ox = qrTarget.x + (qrTarget.box - size) / 2;
    int oy = qrTarget.y + (qrTarget.box - size) / 2;
    spr.fillRect(ox, oy, size, size, TFT_WHITE);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (esp_qrcode_get_module(qr, x, y))
                spr.fillRect(ox + (x + 2) * scale, oy + (y + 2) * scale, scale, scale, TFT_BLACK);
}

// WiFi QR payload; escapes the characters that are special in the WIFI: format.
String wifiQrPayload(const String& ssid, const String& pass) {
    auto esc = [](const String& in) {
        String out;
        for (char c : in) {
            if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') out += '\\';
            out += c;
        }
        return out;
    };
    return "WIFI:T:WPA;S:" + esc(ssid) + ";P:" + esc(pass) + ";;";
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

InfoButton infoHitTest(int x, int y) {
    for (InfoButton b :
         {InfoButton::Sound, InfoButton::Vibration, InfoButton::Clear, InfoButton::Setup})
        if (hit(chipRect(b), x, y)) return b;
    return InfoButton::None;
}

ConfirmButton confirmHitTest(int x, int y) {
    for (ConfirmButton b : {ConfirmButton::Clear, ConfirmButton::Cancel})
        if (hit(confirmRect(b), x, y)) return b;
    return ConfirmButton::None;
}

bool isDrawing(size_t pageIndex) {
    return pageIndex < store::count() && store::get(pageIndex).hasImage;
}

void render(const View& v) {
    if (!v.infoScreen && isDrawing(v.pageIndex)) {
        drawDrawing(v);
        spr.pushSprite(0, 0);
        return;
    }
    spr.fillSprite(COL_BG);
    drawStatusBar(v);
    if (v.infoScreen && v.confirmClear) drawConfirmClear();
    else if (v.infoScreen) drawInfo();
    else if (store::count() == 0) drawEmpty();
    else drawPage(v);
    spr.pushSprite(0, 0);
}

void renderSetup(const String& apSsid, const String& apPassword, const String& mac,
                 const char* status) {
    spr.fillSprite(COL_BG);
    spr.fillRect(0, 0, W, STATUS_H, COL_ACCENT);
    spr.setTextFont(2);
    spr.setTextDatum(MC_DATUM);
    spr.setTextColor(TFT_BLACK);
    spr.drawString("SETUP MODE", W / 2, STATUS_H / 2);

    // Left: QR code to join the setup network.
    qrTarget = {0, STATUS_H + 2, H - STATUS_H - 4};
    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    cfg.display_func = drawQrCallback;
    cfg.max_qrcode_version = 6;
    String payload = wifiQrPayload(apSsid, apPassword);
    esp_qrcode_generate(&cfg, payload.c_str());

    // Right: the same information as text.
    int x = qrTarget.box + 4;
    int y = STATUS_H + 6;
    spr.setTextDatum(TL_DATUM);
    auto line = [&](const String& text, uint16_t col) {
        spr.setTextColor(col);
        spr.drawString(text, x, y);
        y += 16;
    };
    line("1. Scan QR, or join WiFi", COL_DIM);
    line("   " + apSsid, COL_FG);
    line("   password " + apPassword, COL_FG);
    line(String("2. ") + status, COL_DIM);
    y += 4;
    line("MAC for iotroam:", COL_DIM);
    line(mac, COL_FG);
    y += 4;
    line(touch::available() ? "Cancel: BOOT or hold" : "BOOT: cancel", COL_DIM);
    spr.pushSprite(0, 0);
    setBacklight(BRIGHTNESS);
}

float batteryVolts() {
    uint32_t mv = 0;
    for (int i = 0; i < 4; i++) mv += analogReadMilliVolts(PIN_BAT_VOLT);
    return mv / 4 * 2 / 1000.0f;  // 1:2 voltage divider on the board
}

}  // namespace ui
