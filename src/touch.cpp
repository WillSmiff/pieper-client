#include "touch.h"

#include <Wire.h>

#include "config.h"

namespace {

constexpr uint8_t ADDR = 0x15;          // CST816 I2C address
constexpr int NATIVE_W = 170;           // controller coordinates are portrait
constexpr int NATIVE_H = 320;
constexpr int SCREEN_W = 320;
constexpr int SCREEN_H = 170;
constexpr int SWIPE_MIN = 40;           // px of travel for a swipe
constexpr int TAP_SLOP = 20;            // px of travel still counted as a tap / long press
constexpr uint32_t POLL_MS = 20;        // while a finger is down

bool present = false;
volatile bool irq = false;

bool down = false;
bool longFired = false;
int startX, startY, lastX, lastY;
uint32_t downAt = 0;
uint32_t lastPoll = 0;

void IRAM_ATTR onInterrupt() { irq = true; }

// Reads finger count and first point. Returns false on I2C error (e.g. chip asleep).
bool readPoint(int& fingers, int& x, int& y) {
    Wire.beginTransmission(ADDR);
    Wire.write(0x02);  // FingerNum, XposH, XposL, YposH, YposL
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(ADDR, (uint8_t)5) != 5) return false;
    uint8_t b[5];
    for (uint8_t& v : b) v = Wire.read();
    fingers = b[0] & 0x0F;
    int nx = ((b[1] & 0x0F) << 8) | b[2];
    int ny = ((b[3] & 0x0F) << 8) | b[4];

    // Portrait controller coordinates -> landscape screen coordinates.
    int sx = nx, sy = ny;
#if TOUCH_SWAP_XY
    sx = ny;
    sy = nx;
    const int maxX = NATIVE_H - 1, maxY = NATIVE_W - 1;
#else
    const int maxX = NATIVE_W - 1, maxY = NATIVE_H - 1;
#endif
#if TOUCH_MIRROR_X
    sx = maxX - sx;
#endif
#if TOUCH_MIRROR_Y
    sy = maxY - sy;
#endif
    x = constrain(sx, 0, SCREEN_W - 1);
    y = constrain(sy, 0, SCREEN_H - 1);
#ifdef TOUCH_DEBUG
    Serial.printf("touch raw %d,%d fingers %d -> screen %d,%d\n", nx, ny, fingers, x, y);
#endif
    return true;
}

}  // namespace

namespace touch {

bool begin() {
    pinMode(PIN_TOUCH_RST, OUTPUT);
    digitalWrite(PIN_TOUCH_RST, LOW);
    delay(10);
    digitalWrite(PIN_TOUCH_RST, HIGH);
    delay(60);  // controller boots; it stays awake for a few seconds after reset

    Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL, 400000);
    Wire.setTimeOut(20);
    Wire.beginTransmission(ADDR);
    present = Wire.endTransmission() == 0;
    if (!present) {
        Wire.end();
        pinMode(PIN_TOUCH_RST, INPUT);  // leave the pins alone on boards without touch
        return false;
    }
    // The controller may auto-sleep when idle; it wakes on touch and pulses INT,
    // so readings are only taken after an interrupt or while a finger is down.
    pinMode(PIN_TOUCH_INT, INPUT_PULLUP);
    attachInterrupt(PIN_TOUCH_INT, onInterrupt, FALLING);
    log_i("touch controller found");
    return true;
}

bool available() { return present; }

Event poll() {
    Event ev;
    if (!present) return ev;
    uint32_t now = millis();

    if (!down && !irq) return ev;
    if (down && !irq && now - lastPoll < POLL_MS) {
        // Long press fires while the finger is still down.
        if (!longFired && now - downAt >= LONG_PRESS_MS &&
            abs(lastX - startX) < TAP_SLOP && abs(lastY - startY) < TAP_SLOP) {
            longFired = true;
            ev.type = Gesture::LongPress;
            ev.x = startX;
            ev.y = startY;
        }
        return ev;
    }
    irq = false;
    lastPoll = now;

    int fingers = 0, x = 0, y = 0;
    bool ok = readPoint(fingers, x, y);

    if (ok && fingers > 0) {
        if (!down) {
            down = true;
            longFired = false;
            downAt = now;
            startX = lastX = x;
            startY = lastY = y;
        } else {
            lastX = x;
            lastY = y;
        }
        return ev;
    }

    if (!down) return ev;  // spurious interrupt
    // Finger lifted (or the controller stopped answering): classify the gesture.
    down = false;
    if (longFired) return ev;
    int dx = lastX - startX, dy = lastY - startY;
    if (abs(dx) >= SWIPE_MIN && abs(dx) >= abs(dy)) {
        ev.type = dx < 0 ? Gesture::SwipeLeft : Gesture::SwipeRight;
    } else if (abs(dy) >= SWIPE_MIN) {
        ev.type = dy < 0 ? Gesture::SwipeUp : Gesture::SwipeDown;
    } else if (abs(dx) < TAP_SLOP && abs(dy) < TAP_SLOP) {
        ev.type = Gesture::Tap;
    }
    ev.x = startX;
    ev.y = startY;
    return ev;
}

}  // namespace touch
