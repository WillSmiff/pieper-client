#pragma once
// Placement of the small labels shown on top of a drawing. Pure C++ (no Arduino),
// so it can be unit-tested on a PC.
#include <stdint.h>

namespace badges {

struct Box {
    int x = 0, y = 0, w = 0, h = 0;
    bool empty() const { return w <= 0 || h <= 0; }
};

inline bool overlaps(const Box& a, const Box& b) {
    if (a.empty() || b.empty()) return false;
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

// Number of ink pixels of a 1bpp, MSB-first bitmap inside the box (clipped).
inline int inkIn(const uint8_t* bitmap, int bmpW, int bmpH, const Box& b) {
    if (!bitmap) return 0;
    const int stride = (bmpW + 7) / 8;
    int x0 = b.x < 0 ? 0 : b.x, y0 = b.y < 0 ? 0 : b.y;
    int x1 = b.x + b.w > bmpW ? bmpW : b.x + b.w;
    int y1 = b.y + b.h > bmpH ? bmpH : b.y + b.h;
    int n = 0;
    for (int y = y0; y < y1; y++) {
        const uint8_t* row = bitmap + y * stride;
        for (int x = x0; x < x1; x++) n += (row[x >> 3] >> (7 - (x & 7))) & 1;
    }
    return n;
}

// Box of size w x h in corner 0 = top-left, 1 = top-right, 2 = bottom-left, 3 = bottom-right.
inline Box corner(int c, int w, int h, int screenW, int screenH, int margin) {
    Box b;
    b.w = w;
    b.h = h;
    b.x = (c & 1) ? screenW - margin - w : margin;
    b.y = (c & 2) ? screenH - margin - h : margin;
    return b;
}

struct Placement {
    Box sender;
    Box caption;  // empty if there is no caption
};

// Puts the sender label in the corner with the least ink, then the caption label in
// the emptiest remaining corner that doesn't overlap it. Ties keep the first corner
// in the preference order (sender: top-left first; caption: bottom-left first).
inline Placement place(const uint8_t* bitmap, int w, int h, int senderW, int senderH,
                       int captionW, int captionH, int margin) {
    Placement out;
    static const int senderOrder[4] = {0, 1, 2, 3};
    static const int captionOrder[4] = {2, 3, 0, 1};

    int best = -1;
    for (int c : senderOrder) {
        Box b = corner(c, senderW, senderH, w, h, margin);
        int ink = inkIn(bitmap, w, h, b);
        if (best < 0 || ink < best) {
            best = ink;
            out.sender = b;
        }
    }
    if (captionW <= 0 || captionH <= 0) return out;

    best = -1;
    for (int c : captionOrder) {
        Box b = corner(c, captionW, captionH, w, h, margin);
        if (overlaps(b, out.sender)) continue;
        int ink = inkIn(bitmap, w, h, b);
        if (best < 0 || ink < best) {
            best = ink;
            out.caption = b;
        }
    }
    return out;
}

}  // namespace badges
