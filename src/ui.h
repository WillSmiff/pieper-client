#pragma once
#include <Arduino.h>

namespace ui {

struct View {
    size_t pageIndex = 0;   // which stored page is shown (0 = newest)
    bool infoScreen = false;
    bool confirmClear = false;  // info screen: "Clear stored pages?" confirmation
    bool alerting = false;  // new page alert active
    bool flashPhase = false;
    bool details = true;    // drawings: overlay status bar, sender/time and caption
};

// True if the given page is a drawing (shown full screen).
bool isDrawing(size_t pageIndex);

// On-screen buttons at the bottom of the info screen and the clear-pages
// confirmation (for touch).
enum class InfoButton { None, Sound, Vibration, Clear, Setup };
InfoButton infoHitTest(int x, int y);
enum class ConfirmButton { None, Clear, Cancel };
ConfirmButton confirmHitTest(int x, int y);

void begin();
void setBacklight(uint8_t level);  // 0 = off
void render(const View& view);
// Setup-mode screen: QR code + name/password of the setup network, and the MAC.
void renderSetup(const String& apSsid, const String& apPassword, const String& mac,
                 const char* status);

// Battery voltage in volts (reads ~4.2+ while charging over USB).
float batteryVolts();

}  // namespace ui
