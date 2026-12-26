#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include "config.h"

class WebServerManager {
public:
    WebServerManager();
    void begin();
    void loop();

private:
    AsyncWebServer server_;

    // WiFi test state
    bool wifi_test_pending_ = false;
    String wifi_test_ssid_;
    String wifi_test_pwd_;
    bool wifi_test_was_ap_ = false;
    uint32_t wifi_test_start_ms_ = 0;
    bool wifi_test_started_ = false;

    bool checkAuth(AsyncWebServerRequest* request) const;
    String getSessionFromCookie(AsyncWebServerRequest* request) const;

    void handleLogin(AsyncWebServerRequest* request);
    void handleLogout(AsyncWebServerRequest* request);
    void handleApiData(AsyncWebServerRequest* request);
    void handleApiSettings(AsyncWebServerRequest* request);
    void handleApiSettingsPost(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total);
    void handleApiWifiScan(AsyncWebServerRequest* request);
    void handleApiWifiConnect(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total);
    void handleApiWifiTest(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total);
    void handleApiWifiTestResult(AsyncWebServerRequest* request);
    void handleApiHistory(AsyncWebServerRequest* request);
    void handleApiHistoryClear(AsyncWebServerRequest* request);
    void handleApiSensors(AsyncWebServerRequest* request);
    void handleApiStatus(AsyncWebServerRequest* request);
    void handleApiSystemReset(AsyncWebServerRequest* request);
    void handleApiReboot(AsyncWebServerRequest* request);
    void handleApiDebugNvs(AsyncWebServerRequest* request);
    void handleApiDebugHistory(AsyncWebServerRequest* request);
    void handleApiNtpSync(AsyncWebServerRequest* request);
    void handleNotFound(AsyncWebServerRequest* request);
};

extern WebServerManager webServer;

#endif
