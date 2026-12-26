#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <WiFi.h>

#define AP_SSID_PREFIX "Waterius-C3-"
#define AP_CONNECT_TIMEOUT_MS 30000
#define AP_MODE_DURATION_MS 60000     // AP mode duration after boot
#define STA_RETRY_INTERVAL_MS 15000   // Retry interval in STA mode

struct WifiNetwork {
    char ssid[33];
    int32_t rssi;
    uint8_t encryption;
    uint8_t bssid[6];
};

#define MAX_SCAN_RESULTS 20

class WiFiManager {
public:
    WiFiManager();
    void begin();
    void update();

    bool connectToWifi(const char* ssid, const char* password);  // non-blocking start
    void startAP();
    void startScan();
    bool isScanComplete() const;
    uint8_t getScanResults(WifiNetwork* results, uint8_t max_count) const;

    bool isConnected() const;
    String getIPAddress() const;
    String getMACAddress() const;
    String getSSID() const;
    int32_t getRSSI() const;
    bool isAPMode() const { return ap_mode_; }

private:
    bool ap_mode_;
    uint32_t scan_start_ms_;
    bool scan_complete_;
    uint32_t connect_attempt_ms_;
    bool connecting_;

    // AP mode timer
    uint32_t ap_start_ms_;
    bool ap_clients_connected_;  // true if any client connected during AP mode
    bool manual_connect_;        // true if manual connect from web UI (skip AP timeout)

    // STA retry timer
    uint32_t sta_retry_ms_;

    void generateAPName(char* buf, size_t len) const;
    void switchToSTA();
};

extern WiFiManager wifiManager;

#endif
