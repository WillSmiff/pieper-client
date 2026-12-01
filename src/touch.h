#pragma once
#include <Arduino.h>

// CST816 capacitive touch on the T-Display S3 Touch. Detected at boot; on boards
// without touch, available() is false and poll() always returns None.
//
// The chip's built-in gesture engine differs between CST816 variants, so this reads
// raw coordinates and recognises gestures itself.
namespace touch {

enum class Gesture { None, Tap, LongPress, SwipeLeft, SwipeRight, SwipeUp, SwipeDown };

struct Event {
    Gesture type = Gesture::None;
    int x = 0;  // screen coordinates (landscape, 320x170) where the touch started
    int y = 0;
};

bool begin();      // returns true if a touch controller was found
bool available();
// Call often (every loop). LongPress fires while the finger is still down.
Event poll();

}  // namespace touch
