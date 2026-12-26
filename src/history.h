#ifndef HISTORY_H
#define HISTORY_H

#include <Arduino.h>
#include <LittleFS.h>
#include "config.h"

#define HISTORY_FILE "/history.json"
#define MAX_HISTORY_RECORDS 200  // ring size; all 200 records fit in the 1664KB LittleFS partition

struct HistoryRecord {
    uint32_t timestamp;
    float values[MAX_COUNTERS];
    float temperatures[MAX_SENSOR_BINDINGS];
};

class HistoryManager {
public:
    HistoryManager();
    void begin();
    void update();
    void addRecord();

    uint16_t getRecords(HistoryRecord* buf, uint16_t max_count, uint32_t since_timestamp = 0) const;
    uint16_t getRecordCount() const { return count_; }
    uint16_t getHead() const { return head_; }
    uint32_t getUpdateCount() const { return update_count_; }
    uint32_t getAddCount() const { return add_count_; }
    bool getLastAddOk() const { return last_add_ok_; }
    void clear();
    // Delete records older than cutoff_ts (same time scale as record
    // timestamps: NTP epoch, or millis/1000 fallback). Returns removed count.
    uint16_t clearOlderThan(uint32_t cutoff_ts);

private:
    uint16_t head_;
    uint16_t count_;
    uint32_t last_record_ms_;
    uint32_t update_count_;
    uint32_t add_count_;
    bool last_add_ok_;

    void loadIndex();
    void saveIndex();
    void cleanupOldRecords();
    void appendRecord(const HistoryRecord& record);
    String getRecordPath(uint16_t index) const;
};

extern HistoryManager history;

// Non-logging file existence check (LittleFS.exists() logs an [E] for every
// missing file — see history.cpp)
bool littlefsFileExists(const char* path);

#endif
