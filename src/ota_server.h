#ifndef OTA_SERVER_H
#define OTA_SERVER_H

#include <Arduino.h>
#include <WebServer.h>
#include <Update.h>

#define OTA_PORT 8080
#define OTA_TIMEOUT_MS 60000  // Auto-disable after 60 seconds of inactivity

class OtaServer {
public:
    OtaServer();
    void begin();
    void loop();
    void enable();   // Enable OTA server temporarily
    void disable();  // Disable OTA server
    bool isEnabled() const { return enabled_; }

private:
    WebServer server_;
    bool enabled_;
    uint32_t last_activity_ms_;

    void handleFirmware();
    void handleFilesystem();
};

extern OtaServer otaServer;

// Wrapper function to enable OTA without including WebServer.h
void enableOtaServer();

#endif
