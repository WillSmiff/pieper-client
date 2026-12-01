#pragma once
// Build-time settings. WiFi, server and device token are configured per device
// in setup mode (stored in flash); optional defaults come from defaults.h.

#if __has_include("defaults.h")
#include "defaults.h"
#endif

#define FIRMWARE_VERSION "0.3.0"

// ---- T-Display S3 hardware ----
#define PIN_POWER_ON 15     // must be HIGH to power the LCD (and battery sense) on battery
#define PIN_BAT_VOLT 4      // battery voltage via 1:2 divider
#define PIN_BUTTON_BOOT 0   // "BOOT" button: newer page / hold for info screen
#define PIN_BUTTON_KEY 14   // second button: older page
#define PIN_LCD_BL 38

// External alert hardware (see README for wiring). -1 = not fitted; the matching
// toggle is then hidden. Leaving these set without hardware attached is harmless.
// Don't use GPIO 16/17/18/21: the touch version uses them for the touch controller.
#ifndef PIN_BUZZER
#define PIN_BUZZER 10       // passive buzzer (2 kHz piezo), driven with PWM tones
#endif
#ifndef PIN_VIBRATION
#define PIN_VIBRATION 11    // vibration motor module IN pin (HIGH = on)
#endif

// Touch controller (CST816) on the T-Display S3 Touch. Detected automatically at boot,
// so the same firmware runs on boards with and without touch.
#define PIN_TOUCH_SDA 18
#define PIN_TOUCH_SCL 17
#define PIN_TOUCH_INT 16
#define PIN_TOUCH_RST 21
// Mapping from the controller's portrait coordinates to the landscape screen. If taps or
// swipes land in the wrong place, flip these (build with -DTOUCH_DEBUG to log coordinates).
#ifndef TOUCH_SWAP_XY
#define TOUCH_SWAP_XY 1
#endif
#ifndef TOUCH_MIRROR_X
#define TOUCH_MIRROR_X 0
#endif
#ifndef TOUCH_MIRROR_Y
#define TOUCH_MIRROR_Y 1
#endif

// ---- Behaviour ----
#define HISTORY_SIZE 10              // pages kept on the device (persisted in flash)
#define SCREEN_TIMEOUT_MS 30000      // backlight off after this much inactivity
#define ALERT_DURATION_MS 60000      // flash / buzz this long for a new page (or until a button press)
#define BRIGHTNESS 180               // 0-255
#define LONG_PRESS_MS 800
#define DRAWING_DETAILS_MS 5000      // drawings: show sender/time/caption overlay this long
#define CPU_FREQ_MHZ 80              // 80 MHz is plenty and saves battery; WiFi needs >= 80

// ---- Setup mode ----
#define SETUP_AP_PREFIX "Pager-"     // setup network is "Pager-" + last 4 MAC hex digits
#define SETUP_TIMEOUT_MS 600000      // leave setup mode (restart) after 10 min without saving

// Local time for display. POSIX TZ string; default is Europe/Amsterdam.
#define TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"
#define NTP_SERVER "pool.ntp.org"
