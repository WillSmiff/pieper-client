#pragma once
#include <Arduino.h>

// Sound (passive buzzer, PWM tones) and vibration (motor module) for new pages.
// Non-blocking: call loop() often. Respects the sound/vibration toggles in settings.
namespace alert {
void begin();
void loop();
void newPage();        // chime + vibration, each only if enabled; ignored while one is playing
void previewSound();   // play the chime regardless of the toggle (feedback when enabling)
void previewVibration();
void stop();           // silence everything immediately
bool hasBuzzer();      // compiled in (PIN_BUZZER >= 0)
bool hasMotor();       // compiled in (PIN_VIBRATION >= 0)
}  // namespace alert
