#include <Arduino.h>
#include "history.h"
#include <ArduinoJson.h>
#include <sys/stat.h>
#include "ds18b20.h"
#include "ntp_manager.h"

HistoryManager history;

// LittleFS.exists() is LittleFSImpl::exists() in the ESP32 core, which calls
// open(path,"r") and logs "[E][vfs_api.cpp:105] does not exist, no permits for
// creation" for every missing file. Use stat() directly — no log spam.
bool littlefsFileExists(const char* path) {
    char full[48];
    snprintf(full, sizeof(full), "/littlefs%s", path);
    struct stat st;
    return stat(full, &st) == 0;
}

HistoryManager::HistoryManager()
    : head_(0), count_(0), last_record_ms_(0), update_count_(0), add_count_(0), last_add_ok_(false) {}

void HistoryManager::begin() {
    if (!LittleFS.begin()) {
        if (!LittleFS.format()) {
            return;
        }
        if (!LittleFS.begin()) {
            return;
        }
    }
    loadIndex();
    // Don't call addRecord() here — it may block on full LittleFS
    // History will start recording on first impulse
}

void HistoryManager::cleanupOldRecords() {
    // Delete ALL hist_*.json files by iterating known paths
    // Simple and safe — no directory scanning, no stack overflow
    for (uint16_t i = 0; i < 3000; i++) {
        String path = getRecordPath(i);
        if (littlefsFileExists(path.c_str())) {
            LittleFS.remove(path);
        }
    }
    
    // Reset index
    head_ = 0;
    count_ = 0;
    saveIndex();
}

void HistoryManager::loadIndex() {
    if (!littlefsFileExists("/hist_idx.json")) {
        head_ = 0;
        count_ = 0;
        return;
    }

    File f = LittleFS.open("/hist_idx.json", "r");
    if (!f) {
        head_ = 0;
        count_ = 0;
        return;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();

    if (err) {
        head_ = 0;
        count_ = 0;
        return;
    }

    head_ = doc["head"] | 0;
    count_ = doc["count"] | 0;
}

void HistoryManager::saveIndex() {
    File f = LittleFS.open("/hist_idx.json", "w");
    if (!f) return;

    JsonDocument doc;
    doc["head"] = head_;
    doc["count"] = count_;
    serializeJson(doc, f);
    f.close();
}

void HistoryManager::update() {
    update_count_++;
    // History is now recorded from config.updateCounter() on every impulse
    // This method is kept for compatibility but does nothing
}

void HistoryManager::addRecord() {
    HistoryRecord rec;
    // Use real time (NTP) if available, otherwise fallback to millis
    uint32_t ts = ntpManager.getTimestamp();
    rec.timestamp = (ts > 0) ? ts : (millis() / 1000);

    const Settings& s = config.get();
    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        rec.values[i] = s.counters[i].current_value;
    }
    for (uint8_t i = 0; i < MAX_SENSOR_BINDINGS; i++) {
        rec.temperatures[i] = ds18b20.hasTemperatureForCounter(i)
            ? ds18b20.getTemperatureForCounter(i)
            : -127.0f;
    }

    appendRecord(rec);
}

String HistoryManager::getRecordPath(uint16_t index) const {
    char path[32];
    snprintf(path, sizeof(path), "/hist_%04u.json", index);
    return String(path);
}

void HistoryManager::appendRecord(const HistoryRecord& record) {
    add_count_++;
    
    // Ensure free space — delete oldest records if needed.
    // 3 blocks (12 KB): 1 for record data, 1 for index rewrite, 1 spare
    // for LittleFS metadata commit — 2 blocks is not enough for atomic writes.
    while (count_ > 0) {
        size_t freeBytes = LittleFS.totalBytes() - LittleFS.usedBytes();
        if (freeBytes >= 12288) break;  // Enough space
        
        // Delete oldest record
        uint16_t oldest = (head_ + MAX_HISTORY_RECORDS - count_) % MAX_HISTORY_RECORDS;
        String path = getRecordPath(oldest);
        if (littlefsFileExists(path.c_str())) {
            LittleFS.remove(path);
        }
        count_--;
        saveIndex();
    }
    
    String path = getRecordPath(head_);

    JsonDocument doc;
    doc["ts"] = record.timestamp;

    JsonArray vals = doc["v"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        vals.add(record.values[i]);
    }

    JsonArray temps = doc["t"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_SENSOR_BINDINGS; i++) {
        temps.add(record.temperatures[i]);
    }

    // Delete existing file first (if any) to avoid append issues
    if (littlefsFileExists(path.c_str())) {
        LittleFS.remove(path);
    }

    File f = LittleFS.open(path, "w");
    if (f) {
        size_t written = serializeJson(doc, f);
        f.close();
        // Verify file was created
        last_add_ok_ = littlefsFileExists(path.c_str()) && written > 0;
    } else {
        last_add_ok_ = false;
    }

    // Advance index only on successful write — otherwise count_ would claim
    // records that don't exist and every getRecords() would spam
    // "does not exist, no permits for creation" errors
    if (last_add_ok_) {
        head_ = (head_ + 1) % MAX_HISTORY_RECORDS;
        if (count_ < MAX_HISTORY_RECORDS) count_++;
        saveIndex();
    }
}

uint16_t HistoryManager::getRecords(HistoryRecord* buf, uint16_t max_count, uint32_t since_timestamp) const {
    uint16_t filled = 0;
    if (count_ == 0) return 0;

    uint16_t start = (head_ + MAX_HISTORY_RECORDS - count_) % MAX_HISTORY_RECORDS;

    for (uint16_t i = 0; i < count_ && filled < max_count; i++) {
        uint16_t idx = (start + i) % MAX_HISTORY_RECORDS;
        String path = getRecordPath(idx);

        // Skip missing files silently — stat() doesn't log, LittleFS.exists() does
        if (!littlefsFileExists(path.c_str())) continue;

        File f = LittleFS.open(path, "r");
        if (!f) continue;

        JsonDocument doc;
        DeserializationError err = deserializeJson(doc, f);
        f.close();
        if (err) continue;

        HistoryRecord rec;
        rec.timestamp = doc["ts"] | 0;

        if (since_timestamp > 0 && rec.timestamp < since_timestamp) continue;

        JsonArray vals = doc["v"];
        for (uint8_t j = 0; j < MAX_COUNTERS; j++) {
            rec.values[j] = vals[j] | 0.0f;
        }

        JsonArray temps = doc["t"];
        for (uint8_t j = 0; j < MAX_SENSOR_BINDINGS; j++) {
            rec.temperatures[j] = temps[j] | -127.0f;
        }

        buf[filled++] = rec;
    }

    return filled;
}

void HistoryManager::clear() {
    // Index-based removal — no directory iteration while deleting
    // (openNextFile + remove in one pass has crashed the device before)
    for (uint16_t i = 0; i < MAX_HISTORY_RECORDS; i++) {
        String path = getRecordPath(i);
        if (littlefsFileExists(path.c_str())) {
            LittleFS.remove(path);
        }
    }
    if (littlefsFileExists("/hist_idx.json")) {
        LittleFS.remove("/hist_idx.json");
    }
    head_ = 0;
    count_ = 0;
}

uint16_t HistoryManager::clearOlderThan(uint32_t cutoff_ts) {
    uint16_t removed = 0;

    // Records are chronological in the ring: oldest first. Delete from the
    // oldest until a record newer than the cutoff is found.
    while (count_ > 0) {
        uint16_t oldest = (head_ + MAX_HISTORY_RECORDS - count_) % MAX_HISTORY_RECORDS;
        String path = getRecordPath(oldest);

        uint32_t ts = 0;
        bool exists = littlefsFileExists(path.c_str());
        if (exists) {
            File f = LittleFS.open(path, "r");
            if (f) {
                JsonDocument doc;
                if (!deserializeJson(doc, f)) {
                    ts = doc["ts"] | 0;
                }
                f.close();
            }
        }

        // Keep records at/after cutoff; ts==0 means missing/corrupt — drop it
        if (ts != 0 && ts >= cutoff_ts) break;

        if (exists) {
            LittleFS.remove(path);
        }
        count_--;
        removed++;
    }

    saveIndex();
    return removed;
}
