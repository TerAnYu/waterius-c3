#ifndef NTP_MANAGER_H
#define NTP_MANAGER_H

#include <Arduino.h>

class NtpManager {
public:
    NtpManager();
    void begin(const char* server, uint16_t interval_sec, int32_t offset_sec);
    void loop();
    void reconfigure(const char* server, uint16_t interval_sec, int32_t offset_sec);
    bool isSynced() const { return synced_; }
    uint32_t getTimestamp() const;
    String getFormattedTime() const;
    String getFormattedDate() const;

private:
    char server_[64];
    uint16_t interval_sec_;
    int32_t offset_sec_;
    uint32_t last_sync_ms_;
    bool synced_;
};

extern NtpManager ntpManager;

#endif
