#include "ntp_manager.h"
#include <time.h>

NtpManager ntpManager;

NtpManager::NtpManager() : interval_sec_(60), offset_sec_(25200), last_sync_ms_(0), synced_(false) {
    strncpy(server_, "pool.ntp.org", sizeof(server_) - 1);
    server_[sizeof(server_) - 1] = '\0';
}

void NtpManager::begin(const char* server, uint16_t interval_sec, int32_t offset_sec) {
    strncpy(server_, server, sizeof(server_) - 1);
    server_[sizeof(server_) - 1] = '\0';
    interval_sec_ = interval_sec;
    offset_sec_ = offset_sec;

    configTime(offset_sec_, 0, server_);
    Serial.printf("NTP configured: server=%s, interval=%u sec, offset=%d\n", server_, interval_sec_, offset_sec_);
    last_sync_ms_ = millis();
}

void NtpManager::loop() {
    if (millis() - last_sync_ms_ < (uint32_t)interval_sec_ * 1000) return;
    last_sync_ms_ = millis();

    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 100)) {  // 100ms timeout, not 5000!
        if (!synced_) {
            synced_ = true;
            char buf[32];
            strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
            Serial.printf("NTP synced: %s\n", buf);
        }
    }
}

void NtpManager::reconfigure(const char* server, uint16_t interval_sec, int32_t offset_sec) {
    strncpy(server_, server, sizeof(server_) - 1);
    server_[sizeof(server_) - 1] = '\0';
    interval_sec_ = interval_sec;
    offset_sec_ = offset_sec;
    configTime(offset_sec_, 0, server_);
    synced_ = false;
    last_sync_ms_ = 0;
    Serial.printf("NTP reconfigured: server=%s, interval=%u sec, offset=%d\n", server_, interval_sec_, offset_sec_);
}

uint32_t NtpManager::getTimestamp() const {
    struct tm timeinfo;
    if (!getLocalTime(&timeinfo, 100)) {
        return 0;  // NTP not synced
    }
    return (uint32_t)mktime(&timeinfo);
}

String NtpManager::getFormattedTime() const {
    struct tm timeinfo;
    if (!getLocalTime((struct tm*)&timeinfo, 100)) return "";
    char buf[9];
    strftime(buf, sizeof(buf), "%H:%M:%S", &timeinfo);
    return String(buf);
}

String NtpManager::getFormattedDate() const {
    struct tm timeinfo;
    if (!getLocalTime((struct tm*)&timeinfo, 100)) return "";
    char buf[11];
    strftime(buf, sizeof(buf), "%Y-%m-%d", &timeinfo);
    return String(buf);
}
