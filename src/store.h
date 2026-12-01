#pragma once
#include <Arduino.h>
#include <time.h>

// Drawings: 1 bit per pixel, 320x170, rows top to bottom, MSB = leftmost pixel,
// 40 bytes per row, set bit = ink (same layout as TFT_eSPI drawBitmap).
constexpr int IMAGE_W = 320;
constexpr int IMAGE_H = 170;
constexpr size_t IMAGE_BYTES = (IMAGE_W + 7) / 8 * IMAGE_H;  // 6800

struct Page {
    uint32_t id = 0;
    String from;
    String text;          // already transliterated to ASCII; caption for drawings
    time_t ts = 0;        // UTC
    bool unread = true;
    bool hasImage = false;
};

// Recent pages, newest first. Metadata is persisted in NVS, drawings as files
// in LittleFS (the NVS partition is too small for them).
namespace store {
void begin();
// Adds a page (image: IMAGE_BYTES or nullptr). Returns false if it was already
// known (id <= last seen id).
bool add(const Page& page, const uint8_t* image);
size_t count();
const Page& get(size_t index);  // 0 = newest
bool loadImage(uint32_t id, uint8_t* out);  // out must hold IMAGE_BYTES
uint32_t lastId();
size_t unreadCount();
void markAllRead();
void clearPages();  // erase all pages and drawings, but remember the last page id
void clear();       // factory reset: also forget the last page id
}  // namespace store
