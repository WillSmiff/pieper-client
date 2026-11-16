#include "store.h"

#include <ArduinoJson.h>
#include <Preferences.h>

#include <deque>
#include <memory>

#include "config.h"

namespace {
Preferences prefs;
std::deque<Page> pages;  // front = newest
uint32_t lastSeenId = 0;

void save() {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (const Page& p : pages) {
        JsonObject o = arr.add<JsonObject>();
        o["i"] = p.id;
        o["f"] = p.from;
        o["t"] = p.text;
        o["s"] = (int64_t)p.ts;
        o["u"] = p.unread;
    }
    String json;
    serializeJson(doc, json);
    prefs.putBytes("pages", json.c_str(), json.length());
    prefs.putUInt("last_id", lastSeenId);
}

void load() {
    lastSeenId = prefs.getUInt("last_id", 0);
    size_t len = prefs.getBytesLength("pages");
    if (len == 0) return;
    std::unique_ptr<char[]> buf(new char[len]);
    prefs.getBytes("pages", buf.get(), len);
    JsonDocument doc;
    if (deserializeJson(doc, buf.get(), len)) return;
    for (JsonObject o : doc.as<JsonArray>()) {
        Page p;
        p.id = o["i"];
        p.from = o["f"] | "";
        p.text = o["t"] | "";
        p.ts = (time_t)(o["s"] | (int64_t)0);
        p.unread = o["u"] | false;
        pages.push_back(p);
    }
}
}  // namespace

namespace store {

void begin() {
    prefs.begin("pager", false);
    load();
}

bool add(const Page& page) {
    if (page.id <= lastSeenId) return false;
    lastSeenId = page.id;
    pages.push_front(page);
    while (pages.size() > HISTORY_SIZE) pages.pop_back();
    save();
    return true;
}

size_t count() { return pages.size(); }

const Page& get(size_t index) { return pages.at(index); }

uint32_t lastId() { return lastSeenId; }

size_t unreadCount() {
    size_t n = 0;
    for (const Page& p : pages) n += p.unread;
    return n;
}

void markAllRead() {
    bool changed = false;
    for (Page& p : pages) {
        changed |= p.unread;
        p.unread = false;
    }
    if (changed) save();
}

}  // namespace store
