#include "store.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>

#include <deque>
#include <memory>
#include <vector>

#include "config.h"

namespace {
Preferences prefs;
std::deque<Page> pages;  // front = newest
uint32_t lastSeenId = 0;
bool fsReady = false;

const char* IMAGE_DIR = "/img";

String imagePath(uint32_t id) { return String(IMAGE_DIR) + "/" + String(id) + ".bin"; }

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
        if (p.hasImage) o["m"] = true;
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
        p.hasImage = o["m"] | false;
        pages.push_back(p);
    }
}

// Removes drawing files that no stored page refers to (e.g. after a crash mid-save).
void removeOrphanImages() {
    File dir = LittleFS.open(IMAGE_DIR);
    if (!dir || !dir.isDirectory()) return;
    std::vector<String> orphans;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        uint32_t id = String(f.name()).toInt();
        bool used = false;
        for (const Page& p : pages) used |= (p.hasImage && p.id == id);
        if (!used) orphans.push_back(String(IMAGE_DIR) + "/" + f.name());
    }
    for (const String& path : orphans) LittleFS.remove(path);
}

bool writeImage(uint32_t id, const uint8_t* image) {
    if (!fsReady) return false;
    File f = LittleFS.open(imagePath(id), "w");
    if (!f) return false;
    bool ok = f.write(image, IMAGE_BYTES) == IMAGE_BYTES;
    f.close();
    if (!ok) LittleFS.remove(imagePath(id));
    return ok;
}
}  // namespace

namespace store {

void begin() {
    prefs.begin("pager", false);
    // Mounts the "spiffs" partition; formats it on first use.
    fsReady = LittleFS.begin(true);
    if (!fsReady) log_e("LittleFS mount failed; drawings will not be stored");
    else if (!LittleFS.exists(IMAGE_DIR)) LittleFS.mkdir(IMAGE_DIR);
    load();
    if (fsReady) removeOrphanImages();
}

bool add(const Page& page, const uint8_t* image) {
    if (page.id <= lastSeenId) return false;
    lastSeenId = page.id;
    Page p = page;
    p.hasImage = image && writeImage(p.id, image);
    if (image && !p.hasImage) {
        log_w("could not store drawing #%u", p.id);
        if (p.text.isEmpty()) p.text = "[drawing could not be stored]";
    }
    pages.push_front(p);
    while (pages.size() > HISTORY_SIZE) {
        if (pages.back().hasImage && fsReady) LittleFS.remove(imagePath(pages.back().id));
        pages.pop_back();
    }
    save();
    return true;
}

size_t count() { return pages.size(); }

const Page& get(size_t index) { return pages.at(index); }

bool loadImage(uint32_t id, uint8_t* out) {
    if (!fsReady) return false;
    File f = LittleFS.open(imagePath(id), "r");
    if (!f) return false;
    bool ok = f.read(out, IMAGE_BYTES) == IMAGE_BYTES;
    f.close();
    return ok;
}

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

void clearPages() {
    for (const Page& p : pages)
        if (p.hasImage && fsReady) LittleFS.remove(imagePath(p.id));
    pages.clear();
    save();  // keeps lastSeenId, so a sync doesn't fetch the cleared pages again
}

void clear() {
    clearPages();
    lastSeenId = 0;
    prefs.clear();
}

}  // namespace store
