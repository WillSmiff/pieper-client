// Pager client for the LilyGo T-Display S3 (with or without touch).
//
// Connects to the pager server over a WebSocket, shows incoming pages, alerts
// (screen flash, chime on a passive buzzer, vibration motor) and acknowledges them.
//
// Buttons                          Touch
//   any, while a page is new  -> mark read and stop the alert   tap
//   any, while screen is off  -> wake the screen                tap
//   KEY (GPIO14)              -> older page                     swipe left
//   BOOT (GPIO0)              -> newer page                     swipe right
//   hold BOOT                 -> info screen on/off             hold the screen
//   hold KEY on a drawing     -> show sender/time/caption       tap the drawing
// On the info screen:
//   KEY                       -> sound on/off                   tap "Sound"
//   BOOT                      -> vibration on/off               tap "Vibrate"
//   hold KEY + BOOT together  -> clear stored pages (confirm)   tap "Clear"
//   hold KEY                  -> setup mode                     tap "Setup"
// On the clear confirmation:
//   hold KEY                  -> clear                          tap "Clear"
//   any other button          -> cancel                         tap elsewhere
//   hold KEY while powering up -> setup mode
// Setup mode also starts automatically while the pager is not configured.

#include <Arduino.h>

#include "alert.h"
#include "config.h"
#include "conn.h"
#include "settings.h"
#include "setupmode.h"
#include "store.h"
#include "touch.h"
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
uint32_t detailsUntil = 0;

using Details = ui::View::Details;

// Drawings are shown full screen. Labels/overlay on top of them hide after a few seconds
// (unread drawings keep their corner labels until acknowledged).
void showDetails(Details level) {
    view.details = level;
    detailsUntil = millis() + DRAWING_DETAILS_MS;
}

void wake() {
    lastActivity = millis();
    showDetails(Details::Badge);
    if (!screenOn) {
        screenOn = true;
        ui::setBacklight(BRIGHTNESS);
    }
    dirty = true;
}

void stopAlert() {
    alertUntil = 0;
    view.alerting = false;
    alert::stop();
}

bool onPage(const Page& page, const uint8_t* image) {
    if (!store::add(page, image)) return false;
    Serial.printf("%s #%u from %s: %s\n", image ? "drawing" : "page", page.id,
                  page.from.c_str(), page.text.c_str());
    view.pageIndex = 0;
    view.infoScreen = false;
    view.confirmClear = false;
    view.alerting = true;
    alertUntil = millis() + ALERT_DURATION_MS;
    alert::newPage();  // a burst of pages (e.g. after a sync) chimes only once
    wake();
    return true;
}

// ---- actions shared by buttons and touch ----

void toggleSound() {
    Settings s = settings::get();
    s.soundOn = !s.soundOn;
    settings::save(s);
    if (s.soundOn) alert::previewSound();
}

void toggleVibration() {
    Settings s = settings::get();
    s.vibrationOn = !s.vibrationOn;
    settings::save(s);
    if (s.vibrationOn) alert::previewVibration();
}

void closeInfo() {
    view.infoScreen = false;
    view.confirmClear = false;
}

void askClearPages() {
    if (store::count()) view.confirmClear = true;
}

void clearPages() {
    store::clearPages();
    Serial.println("stored pages cleared");
    view.pageIndex = 0;
    closeInfo();  // the empty "No pages yet" screen confirms it worked
}

void olderPage() {
    if (view.pageIndex + 1 < store::count()) view.pageIndex++;
}

void newerPage() {
    if (view.pageIndex > 0) view.pageIndex--;
}

// Common first steps for any input. Returns true if the input was used up
// (woke the screen, or acknowledged new pages).
bool preamble() {
    bool wasOff = !screenOn;
    wake();
    if (wasOff) return true;
    if (view.alerting || store::unreadCount()) {
        stopAlert();
        store::markAllRead();
        view.pageIndex = 0;
        view.details = Details::None;  // acknowledging a drawing reveals all of it
        return true;
    }
    return false;
}

void handleButton(bool isBoot, Button::Event ev) {
    if (ev == Button::None || preamble()) return;

    if (view.confirmClear) {
        if (!isBoot && ev == Button::Long) clearPages();
        else view.confirmClear = false;  // anything else cancels
        return;
    }
    if (view.infoScreen) {
        if (isBoot && ev == Button::Long) closeInfo();
        else if (!isBoot && ev == Button::Long) setupmode::run();  // never returns
        else if (isBoot) toggleVibration();
        else toggleSound();
        return;
    }
    if (isBoot && ev == Button::Long) view.infoScreen = true;
    else if (!isBoot && ev == Button::Long) showDetails(Details::Full);  // drawing details
    else if (isBoot) newerPage();
    else olderPage();
}

// Both buttons held together. Only used on the info screen (clear pages), where it's
// unlikely to happen by accident; the confirmation step guards it further.
void handleBothHeld() {
    if (preamble()) return;
    if (view.infoScreen && !view.confirmClear) askClearPages();
}

void handleTouch(const touch::Event& ev) {
    using G = touch::Gesture;
    if (ev.type == G::None) return;
    Details before = view.details;
    if (preamble()) return;

    if (view.confirmClear) {
        if (ev.type == G::Tap && ui::confirmHitTest(ev.x, ev.y) == ui::ConfirmButton::Clear)
            clearPages();
        else view.confirmClear = false;  // Cancel, tap elsewhere, swipe or hold
        return;
    }
    if (view.infoScreen) {
        if (ev.type == G::Tap) {
            switch (ui::infoHitTest(ev.x, ev.y)) {
                case ui::InfoButton::Sound: if (alert::hasBuzzer()) toggleSound(); return;
                case ui::InfoButton::Vibration: if (alert::hasMotor()) toggleVibration(); return;
                case ui::InfoButton::Clear: askClearPages(); return;
                case ui::InfoButton::Setup: setupmode::run();  // never returns
                default: break;
            }
        }
        closeInfo();  // tap elsewhere, swipe or hold closes the info screen
        return;
    }
    switch (ev.type) {
        case G::LongPress: view.infoScreen = true; break;
        case G::SwipeLeft: olderPage(); break;
        case G::SwipeRight: newerPage(); break;
        case G::Tap:  // drawing details on/off
            if (before == Details::Full) view.details = Details::None;
            else showDetails(Details::Full);
            break;
        default: break;
    }
}

}  // namespace

void setup() {
    pinMode(PIN_POWER_ON, OUTPUT);
    digitalWrite(PIN_POWER_ON, HIGH);  // keep LCD powered when running on battery
    pinMode(PIN_BUTTON_BOOT, INPUT_PULLUP);
    pinMode(PIN_BUTTON_KEY, INPUT_PULLUP);

    Serial.begin(115200);
    setCpuFrequencyMhz(CPU_FREQ_MHZ);

    // Make local-time formatting work even before NTP has synced.
    setenv("TZ", TIMEZONE, 1);
    tzset();

    store::begin();
    settings::begin();
    ui::begin();
    alert::begin();
    bool hasTouch = touch::begin();

    if (!settings::get().complete() || digitalRead(PIN_BUTTON_KEY) == LOW) {
        setupmode::run();  // never returns; restarts after saving
    }
    view.alerting = false;
    if (store::unreadCount()) view.pageIndex = 0;
    ui::render(view);

    conn::begin(onPage);
    lastActivity = millis();
    Serial.printf("pager firmware %s, %u stored pages, last id %u, touch %s\n", FIRMWARE_VERSION,
                  (unsigned)store::count(), store::lastId(), hasTouch ? "yes" : "no");
}

void loop() {
    static conn::State lastState = conn::State::NoWifi;

    conn::loop();
    alert::loop();
    if (conn::state() != lastState) {
        lastState = conn::state();
        dirty = true;
    }

    Button::Event bootEv = btnBoot.poll();
    Button::Event keyEv = btnKey.poll();
    if ((bootEv == Button::Long || keyEv == Button::Long) && btnBoot.down && btnKey.down) {
        // Both held: swallow the individual long/short events of both buttons.
        btnBoot.longFired = btnKey.longFired = true;
        handleBothHeld();
    } else {
        handleButton(true, bootEv);
        handleButton(false, keyEv);
    }
    handleTouch(touch::poll());

    uint32_t now = millis();

    // Alert: flash the status bar (or the frame of a drawing) at 2 Hz.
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
        }
    }

    // Screen timeout (never while an alert is running).
    if (screenOn && !view.alerting && now - lastActivity > SCREEN_TIMEOUT_MS) {
        screenOn = false;
        view.infoScreen = false;
        view.confirmClear = false;
        ui::setBacklight(0);
    }

    // Hide labels/overlay on drawings after a while. (Unread drawings keep their corner
    // labels regardless; the renderer takes care of that.)
    if (view.details != Details::None && (int32_t)(now - detailsUntil) >= 0) {
        view.details = Details::None;
        if (ui::isDrawing(view.pageIndex) && !view.infoScreen) dirty = true;
    }

    // Redraw on changes, and once a second for the clock / battery / RSSI. A drawing has no
    // live elements unless the full overlay (with status bar) is shown.
    bool bareDrawing =
        ui::isDrawing(view.pageIndex) && view.details != Details::Full && !view.infoScreen;
    if (screenOn && (dirty || (now - lastRender > 1000 && !bareDrawing))) {
        ui::render(view);
        lastRender = now;
        dirty = false;
    }

    delay(10);
}
