#pragma once
#include <Arduino.h>

namespace ui {

struct View {
    size_t pageIndex = 0;   // which stored page is shown (0 = newest)
    bool infoScreen = false;
    bool alerting = false;  // new page alert active
    bool flashPhase = false;
};

void begin();
void setBacklight(uint8_t level);  // 0 = off
void render(const View& view);

// Battery voltage in volts (reads ~4.2+ while charging over USB).
float batteryVolts();

}  // namespace ui
