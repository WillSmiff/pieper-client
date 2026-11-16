#pragma once
#include <Arduino.h>
#include <time.h>

// The display fonts only cover printable ASCII, so incoming UTF-8 is
// transliterated: accented Latin letters lose their accents, typographic
// quotes/dashes become plain ones and anything else becomes '?'.
String utf8ToAscii(const char* in);

// Parse "2026-11-16T11:33:11+00:00" (UTC, as sent by the server) to a Unix time.
time_t parseIsoUtc(const char* iso);

// "14:03" if today, "16 Nov 14:03" otherwise (local time).
String formatPageTime(time_t t);
