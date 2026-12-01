#include "alert.h"

#include "config.h"
#include "settings.h"

namespace {

struct Step {
    uint16_t value;  // buzzer: frequency in Hz (0 = silent); motor: 1 = on, 0 = off
    uint16_t ms;
};

// Three-note rising chime. The notes sit around the buzzer's 2 kHz resonance,
// where a passive piezo is loudest. Played twice with a short pause.
const Step CHIME[] = {
    {1568, 140}, {0, 30}, {2093, 140}, {0, 30}, {2637, 320}, {0, 350},
    {1568, 140}, {0, 30}, {2093, 140}, {0, 30}, {2637, 320},
};
// Vibration: long-short-long.
const Step BUZZ[] = {{1, 400}, {0, 200}, {1, 150}, {0, 200}, {1, 400}};

struct Player {
    const Step* steps = nullptr;
    size_t count = 0;
    size_t index = 0;
    uint32_t stepStart = 0;
    void (*output)(uint16_t) = nullptr;

    bool playing() const { return steps != nullptr; }

    void start(const Step* s, size_t n) {
        steps = s;
        count = n;
        index = 0;
        stepStart = millis();
        output(steps[0].value);
    }

    void stop() {
        steps = nullptr;
        output(0);
    }

    void loop() {
        if (!steps) return;
        uint32_t now = millis();
        while (steps && now - stepStart >= steps[index].ms) {
            stepStart += steps[index].ms;
            if (++index >= count) {
                stop();
                return;
            }
            output(steps[index].value);
        }
    }
};

constexpr uint8_t BUZZER_CHANNEL = 2;  // channels 0/1 share a timer with the backlight

void buzzerOutput(uint16_t freq) {
#if PIN_BUZZER >= 0
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWriteTone(PIN_BUZZER, freq);
#else
    ledcWriteTone(BUZZER_CHANNEL, freq);  // 0 Hz = off
#endif
#else
    (void)freq;
#endif
}

void motorOutput(uint16_t on) {
#if PIN_VIBRATION >= 0
    digitalWrite(PIN_VIBRATION, on ? HIGH : LOW);
#else
    (void)on;
#endif
}

Player sound;
Player motor;

}  // namespace

namespace alert {

void begin() {
    sound.output = buzzerOutput;
    motor.output = motorOutput;
#if PIN_BUZZER >= 0
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(PIN_BUZZER, 2000, 8);
#else
    ledcSetup(BUZZER_CHANNEL, 2000, 8);
    ledcAttachPin(PIN_BUZZER, BUZZER_CHANNEL);
#endif
#endif
#if PIN_VIBRATION >= 0
    pinMode(PIN_VIBRATION, OUTPUT);
#endif
    stop();
}

void loop() {
    sound.loop();
    motor.loop();
}

void newPage() {
    const Settings& s = settings::get();
    if (s.soundOn && hasBuzzer() && !sound.playing()) sound.start(CHIME, sizeof CHIME / sizeof CHIME[0]);
    if (s.vibrationOn && hasMotor() && !motor.playing()) motor.start(BUZZ, sizeof BUZZ / sizeof BUZZ[0]);
}

void previewSound() {
    if (hasBuzzer()) sound.start(CHIME, 5);  // first half of the chime
}

void previewVibration() {
    if (hasMotor()) motor.start(BUZZ, 1);  // one pulse
}

void stop() {
    sound.stop();
    motor.stop();
}

bool hasBuzzer() { return PIN_BUZZER >= 0; }
bool hasMotor() { return PIN_VIBRATION >= 0; }

}  // namespace alert
