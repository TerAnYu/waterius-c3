#include "wifi_manager.h"
#include "config.h"

WiFiManager wifiManager;

WiFiManager::WiFiManager()
    : ap_mode_(true), scan_start_ms_(0), scan_complete_(false),
      connect_attempt_ms_(0), connecting_(false),
      ap_start_ms_(0), ap_clients_connected_(false), manual_connect_(false), sta_retry_ms_(0) {}

void WiFiManager::generateAPName(char* buf, size_t len) const {
    uint8_t mac[6];
    WiFi.macAddress(mac);
    snprintf(buf, len, "%s%02X%02X", AP_SSID_PREFIX, mac[4], mac[5]);
}

void WiFiManager::begin() {
    Settings& s = config.get();
    
    // Start AP only if WiFi is not configured
    if (!s.configured || s.ap_mode || strlen(s.wifi_ssid) == 0) {
        startAP();
    } else {
        // WiFi configured — go directly to STA mode
        ap_mode_ = false;
        manual_connect_ = true;  // Skip AP timeout logic
        sta_retry_ms_ = 0;       // Force immediate connection
        Serial.println("WiFi configured, connecting directly...");
    }
}

void WiFiManager::startAP() {
    ap_mode_ = true;
    ap_clients_connected_ = false;
    manual_connect_ = false;
    ap_start_ms_ = millis();

    WiFi.mode(WIFI_AP);

    char ap_name[40];
    generateAPName(ap_name, sizeof(ap_name));

    WiFi.softAP(ap_name, nullptr);
    delay(100);

    Serial.print("AP started: ");
    Serial.print(ap_name);
    Serial.print(" IP: ");
    Serial.println(WiFi.softAPIP());
}

void WiFiManager::switchToSTA() {
    Settings& s = config.get();

    if (!s.configured || s.ap_mode || strlen(s.wifi_ssid) == 0) {
        // No WiFi configured, stay in AP mode
        return;
    }

    ap_mode_ = false;
    sta_retry_ms_ = 0;  // Force immediate connection attempt

    Serial.println("Switching to STA mode");
}

bool WiFiManager::connectToWifi(const char* ssid, const char* password) {
    // NON-BLOCKING: start association and return immediately.
    // The old version waited in a delay(200) loop for up to 30 s, freezing
    // loop() — pulse counting (polled!), button and LED all stalled.
    // Result is checked in update(); auto-reconnect keeps retrying between
    // explicit attempts.
    WiFi.disconnect(true);   // Full disconnect (clears WiFi state + DHCP)
    delay(100);
    WiFi.mode(WIFI_STA);
    WiFi.enableSTA(true);    // Ensure STA is enabled
    WiFi.begin(ssid, password);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);

    connecting_ = true;
    connect_attempt_ms_ = millis();
    return true;  // connection started (result comes via update())
}

void WiFiManager::update() {
    Settings& s = config.get();

    if (ap_mode_) {
        // Skip AP timeout if manual connect was used
        if (manual_connect_) {
            switchToSTA();
            return;
        }

        // Check if any client connected to AP
        if (WiFi.softAPgetStationNum() > 0) {
            ap_clients_connected_ = true;
        }

        // Check if AP mode duration expired
        if (millis() - ap_start_ms_ >= AP_MODE_DURATION_MS) {
            if (!ap_clients_connected_) {
                // No clients connected during AP mode, switch to STA
                Serial.println("AP mode timeout, no clients connected");
                switchToSTA();
            }
            // If clients connected, stay in AP mode (user is configuring)
        }
    } else {
        // STA mode
        if (WiFi.status() == WL_CONNECTED) {
            if (connecting_) {
                connecting_ = false;
                ap_mode_ = false;
                Serial.print("WiFi connected! IP: ");
                Serial.println(WiFi.localIP());
            }
            // Connected, reset retry timer
            sta_retry_ms_ = 0;
        } else {
            // Not connected — non-blocking retry every STA_RETRY_INTERVAL_MS.
            // Between explicit retries WiFi auto-reconnect keeps trying on its own.
            if (sta_retry_ms_ == 0 || millis() - sta_retry_ms_ >= STA_RETRY_INTERVAL_MS) {
                sta_retry_ms_ = millis();

                if (s.configured && !s.ap_mode && strlen(s.wifi_ssid) > 0) {
                    connectToWifi(s.wifi_ssid, s.wifi_password);
                }
            }
        }
    }
}

void WiFiManager::startScan() {
    scan_complete_ = false;
    WiFi.scanDelete();
    WiFi.scanNetworks(true);
    scan_start_ms_ = millis();
}

bool WiFiManager::isScanComplete() const {
    int16_t result = WiFi.scanComplete();
    return result != WIFI_SCAN_RUNNING && result != WIFI_SCAN_FAILED;
}

uint8_t WiFiManager::getScanResults(WifiNetwork* results, uint8_t max_count) const {
    int16_t n = WiFi.scanComplete();
    if (n < 0) return 0;

    uint8_t count = min((int16_t)max_count, min(n, (int16_t)MAX_SCAN_RESULTS));
    for (uint8_t i = 0; i < count; i++) {
        strncpy(results[i].ssid, WiFi.SSID(i).c_str(), 32);
        results[i].ssid[32] = '\0';
        results[i].rssi = WiFi.RSSI(i);
        results[i].encryption = WiFi.encryptionType(i);
        memcpy(results[i].bssid, WiFi.BSSID(i), 6);
    }
    return count;
}

bool WiFiManager::isConnected() const {
    return !ap_mode_ && WiFi.status() == WL_CONNECTED;
}

String WiFiManager::getIPAddress() const {
    if (ap_mode_) {
        return WiFi.softAPIP().toString();
    }
    return WiFi.localIP().toString();
}

String WiFiManager::getMACAddress() const {
    return WiFi.macAddress();
}

String WiFiManager::getSSID() const {
    if (ap_mode_) {
        // Report our own AP name so the UI can show AP mode info
        char buf[40];
        generateAPName(buf, sizeof(buf));
        return String(buf);
    }
    return WiFi.SSID();
}

int32_t WiFiManager::getRSSI() const {
    if (ap_mode_) return 0;
    return WiFi.RSSI();
}
