#pragma once
#include <Arduino.h>
#include <time.h>

// Message text for the anti-aliased fonts: printable ASCII, Latin-1 (accented letters)
// and a few extras (euro sign, curly quotes, dashes, ellipsis, bullet, OE/S/Z/Y variants)
// are kept as UTF-8. Other characters are transliterated (ij, arrows) or become '?'.
String sanitizeUtf8(const char* in);

// Plain ASCII for the GFX fonts (header, sender names): accented letters lose their
// accents, typographic quotes/dashes become plain ones, anything else becomes '?'.
String utf8ToAscii(const char* in);

// True if the character is in the smooth fonts. Keep in sync with tools/make_vlw.py.
bool isSupported(uint32_t cp);

// Parse "2026-11-16T11:33:11+00:00" (UTC, as sent by the server) to a Unix time.
time_t parseIsoUtc(const char* iso);

// "14:03" if today, "16 Nov 14:03" otherwise (local time).
String formatPageTime(time_t t);
