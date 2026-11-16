// Pager client for the LilyGo T-Display S3.
//
// Connects to the pager server over a WebSocket, shows incoming pages, alerts
// (screen flash + optional buzzer/vibration on PIN_ALERT) and acknowledges them.
//
// Buttons:
//   any button while alerting -> mark new pages as read
//   any button while screen is off -> wake the screen
//   KEY (GPIO14)              -> older page
//   BOOT (GPIO0)              -> newer page
//   hold BOOT                 -> info screen (device, server, WiFi, battery)

#include <Arduino.h>

#include "config.h"
#include "conn.h"
#include "store.h"
#include "ui.h"

namespace {

struct Button {
    enum Event { None, Short, Long };
    uint8_t pin;
    bool down = false;
    bool longFired = false;
    uint32_t downAt = 0;

    explicit Button(uint8_t p) : pin(p) {}

    Event poll() {
        bool pressed = digitalRead(pin) == LOW;
        uint32_t now = millis();
        if (pressed && !down) {
            down = true;
            longFired = false;
            downAt = now;
        } else if (pressed && down && !longFired && now - downAt >= LONG_PRESS_MS) {
            longFired = true;
            return Long;
        } else if (!pressed && down) {
            down = false;
            if (!longFired && now - downAt >= 30) return Short;  // 30 ms debounce
        }
        return None;
    }
};

Button btnBoot(PIN_BUTTON_BOOT);
Button btnKey(PIN_BUTTON_KEY);

ui::View view;
bool screenOn = true;
bool dirty = true;
uint32_t lastActivity = 0;
uint32_t alertUntil = 0;
uint32_t lastRender = 0;

void setAlertOutput(bool on) {
#if PIN_ALERT >= 0
    digitalWrite(PIN_ALERT, on ? HIGH : LOW);
#else
    (void)on;
#endif
}

void wake() {
    lastActivity = millis();
    if (!screenOn) {
        screenOn = true;
        ui::setBacklight(BRIGHTNESS);
    }
    dirty = true;
}

void stopAlert() {
    alertUntil = 0;
    view.alerting = false;
    setAlertOutput(false);
}

bool onPage(const Page& page) {
    if (!store::add(page)) return false;
    Serial.printf("page #%u from %s: %s\n", page.id, page.from.c_str(), page.text.c_str());
    view.pageIndex = 0;
    view.infoScreen = false;
    view.alerting = true;
    alertUntil = millis() + ALERT_DURATION_MS;
    wake();
    return true;
}

void handleButton(bool isBoot, Button::Event ev) {
    if (ev == Button::None) return;
    bool wasOff = !screenOn;
    wake();
    if (wasOff) return;

    if (view.alerting || store::unreadCount()) {
        stopAlert();
        store::markAllRead();
        view.pageIndex = 0;
        return;
    }
    if (isBoot && ev == Button::Long) {
        view.infoScreen = !view.infoScreen;
        return;
    }
    if (view.infoScreen) {
        view.infoScreen = false;
        return;
    }
    if (isBoot) {
        if (view.pageIndex > 0) view.pageIndex--;
    } else {
        if (view.pageIndex + 1 < store::count()) view.pageIndex++;
    }
}

}  // namespace

void setup() {
    pinMode(PIN_POWER_ON, OUTPUT);
    digitalWrite(PIN_POWER_ON, HIGH);  // keep LCD powered when running on battery
    pinMode(PIN_BUTTON_BOOT, INPUT_PULLUP);
    pinMode(PIN_BUTTON_KEY, INPUT_PULLUP);
#if PIN_ALERT >= 0
    pinMode(PIN_ALERT, OUTPUT);
    digitalWrite(PIN_ALERT, LOW);
#endif

    Serial.begin(115200);
    setCpuFrequencyMhz(CPU_FREQ_MHZ);

    // Make local-time formatting work even before NTP has synced.
    setenv("TZ", TIMEZONE, 1);
    tzset();

    store::begin();
    ui::begin();
    view.alerting = false;
    if (store::unreadCount()) view.pageIndex = 0;
    ui::render(view);

    conn::begin(onPage);
    lastActivity = millis();
    Serial.printf("pager firmware %s, %u stored pages, last id %u\n", FIRMWARE_VERSION,
                  (unsigned)store::count(), store::lastId());
}

void loop() {
    static conn::State lastState = conn::State::NoWifi;

    conn::loop();
    if (conn::state() != lastState) {
        lastState = conn::state();
        dirty = true;
    }

    handleButton(true, btnBoot.poll());
    handleButton(false, btnKey.poll());

    uint32_t now = millis();

    // Alert: flash the status bar at 2 Hz and pulse the optional buzzer/motor.
    if (view.alerting) {
        if ((int32_t)(now - alertUntil) >= 0) {
            stopAlert();
            dirty = true;
        } else {
            bool phase = (now / 250) % 2;
            if (phase != view.flashPhase) {
                view.flashPhase = phase;
                dirty = true;
            }
            setAlertOutput((now / 250) % 4 == 0);  // 250 ms on, 750 ms off
        }
    }

    // Screen timeout (never while an alert is running).
    if (screenOn && !view.alerting && now - lastActivity > SCREEN_TIMEOUT_MS) {
        screenOn = false;
        view.infoScreen = false;
        ui::setBacklight(0);
    }

    // Redraw on changes, and once a second for the clock / battery / RSSI.
    if (screenOn && (dirty || now - lastRender > 1000)) {
        ui::render(view);
        lastRender = now;
        dirty = false;
    }

    delay(10);
}
