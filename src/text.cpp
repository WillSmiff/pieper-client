#include "text.h"

#include <stdio.h>

static const char* transliterate(uint32_t cp) {
    // Latin-1 supplement letters U+00C0..U+00FF
    static const char* const latin1[64] = {
        "A", "A", "A", "A", "A", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
        "D", "N", "O", "O", "O", "O", "O", "x", "O", "U", "U", "U", "U", "Y", "Th", "ss",
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", "/", "o", "u", "u", "u", "u", "y", "th", "y",
    };
    if (cp >= 0xC0 && cp <= 0xFF) return latin1[cp - 0xC0];
    switch (cp) {
        case 0xA0: return " ";
        case 0xA3: return "GBP";
        case 0xB0: return " deg";
        case 0x2018: case 0x2019: case 0x201A: case 0x2032: return "'";
        case 0x201C: case 0x201D: case 0x201E: case 0x2033: return "\"";
        case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return "-";
        case 0x2022: return "*";
        case 0x2026: return "...";
        case 0x20AC: return "EUR";
        case 0x2192: return "->";
        case 0x2190: return "<-";
        case 0x0152: return "OE";
        case 0x0153: return "oe";
        case 0x0160: return "S";
        case 0x0161: return "s";
        case 0x017D: return "Z";
        case 0x017E: return "z";
        case 0x0178: return "Y";
        case 0x0133: return "ij";  // Dutch ligature
        case 0x0132: return "IJ";
        default: return "?";
    }
}

bool isSupported(uint32_t cp) {
    if (cp >= 0x20 && cp < 0x7F) return true;
    if (cp >= 0xA1 && cp <= 0xFF) return cp != 0xAD;
    switch (cp) {
        case 0x20AC: case 0x2018: case 0x2019: case 0x201C: case 0x201D: case 0x2013:
        case 0x2014: case 0x2026: case 0x2022: case 0x0152: case 0x0153: case 0x0160:
        case 0x0161: case 0x017D: case 0x017E: case 0x0178:
            return true;
        default:
            return false;
    }
}

static void appendUtf8(String& out, uint32_t cp) {
    char buf[4];
    if (cp < 0x80) {
        out += (char)cp;
        return;
    }
    if (cp < 0x800) {
        buf[0] = (char)(0xC0 | (cp >> 6));
        buf[1] = (char)(0x80 | (cp & 0x3F));
        buf[2] = 0;
    } else {  // everything supported is in the BMP
        buf[0] = (char)(0xE0 | (cp >> 12));
        buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buf[2] = (char)(0x80 | (cp & 0x3F));
        buf[3] = 0;
    }
    out += buf;
}

static String convert(const char* in, bool keepSupported) {
    String out;
    if (!in) return out;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(in);
    while (*p) {
        uint8_t c = *p;
        if (c < 0x80) {
            if (c == '\n' || (c >= 0x20 && c < 0x7F)) out += (char)c;
            else if (c == '\t') out += ' ';
            p++;
            continue;
        }
        int extra = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : (c >= 0xC0) ? 1 : 0;
        uint32_t cp = c & (0x3F >> extra);
        p++;
        bool ok = extra > 0;
        for (int i = 0; i < extra; i++, p++) {
            if ((*p & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (*p & 0x3F);
        }
        if (!ok) { out += '?'; continue; }
        if (cp >= 0xFE00 && cp <= 0xFE0F) continue;  // emoji variation selectors
        if (cp == 0x200D || cp == 0xAD) continue;     // zero-width joiner, soft hyphen
        if (keepSupported && isSupported(cp)) appendUtf8(out, cp);
        else out += transliterate(cp);
    }
    return out;
}

String sanitizeUtf8(const char* in) { return convert(in, true); }

String utf8ToAscii(const char* in) { return convert(in, false); }

// Days since 1970-01-01 for a proleptic Gregorian date (H. Hinnant's algorithm).
static long daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}

time_t parseIsoUtc(const char* iso) {
    int y, mo, d, h, mi, s;
    if (!iso || sscanf(iso, "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
    return (time_t)(daysFromCivil(y, mo, d) * 86400L + h * 3600L + mi * 60L + s);
}

String formatPageTime(time_t t) {
    if (t <= 0) return "";
    struct tm when, today;
    localtime_r(&t, &when);
    time_t now = time(nullptr);
    localtime_r(&now, &today);
    char buf[24];
    bool clockValid = now > 1700000000;  // NTP synced
    if (clockValid && when.tm_year == today.tm_year && when.tm_yday == today.tm_yday) {
        strftime(buf, sizeof buf, "%H:%M", &when);
    } else {
        strftime(buf, sizeof buf, "%d %b %H:%M", &when);
    }
    return String(buf);
}
