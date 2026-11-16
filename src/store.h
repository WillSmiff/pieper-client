#pragma once
#include <Arduino.h>
#include <time.h>

struct Page {
    uint32_t id = 0;
    String from;
    String text;   // already transliterated to ASCII
    time_t ts = 0; // UTC
    bool unread = true;
};

// Recent pages, newest first, persisted in NVS so they survive reboots.
namespace store {
void begin();
// Adds a page. Returns false if it was already known (id <= last seen id).
bool add(const Page& page);
size_t count();
const Page& get(size_t index);  // 0 = newest
uint32_t lastId();
size_t unreadCount();
void markAllRead();
}  // namespace store
