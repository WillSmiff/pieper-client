#pragma once
// Non-secret settings. Credentials live in secrets.h (see secrets.example.h).

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Missing include/secrets.h - copy include/secrets.example.h to include/secrets.h and fill it in."
#endif

#define FIRMWARE_VERSION "0.1.0"

// ---- T-Display S3 hardware ----
#define PIN_POWER_ON 15     // must be HIGH to power the LCD (and battery sense) on battery
#define PIN_BAT_VOLT 4      // battery voltage via 1:2 divider
#define PIN_BUTTON_BOOT 0   // "BOOT" button: newer page / hold for info screen
#define PIN_BUTTON_KEY 14   // second button: older page
#define PIN_LCD_BL 38

// Optional external alert hardware (active buzzer or vibration motor driver).
// Set to a free GPIO (e.g. 16 or 21) to enable; -1 disables it.
#ifndef PIN_ALERT
#define PIN_ALERT -1
#endif

// ---- Behaviour ----
#define HISTORY_SIZE 10              // pages kept on the device (persisted in flash)
#define SCREEN_TIMEOUT_MS 30000      // backlight off after this much inactivity
#define ALERT_DURATION_MS 60000      // flash / buzz this long for a new page (or until a button press)
#define BRIGHTNESS 180               // 0-255
#define LONG_PRESS_MS 800
#define CPU_FREQ_MHZ 80              // 80 MHz is plenty and saves battery; WiFi needs >= 80

// Local time for display. POSIX TZ string; default is Europe/Amsterdam.
#define TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"
#define NTP_SERVER "pool.ntp.org"
