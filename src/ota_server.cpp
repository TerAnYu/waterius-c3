#include "ota_server.h"

OtaServer otaServer;

// Wrapper function to enable OTA without including WebServer.h in other files
void enableOtaServer() {
    otaServer.enable();
}

OtaServer::OtaServer() : server_(OTA_PORT), enabled_(false), last_activity_ms_(0) {}

void OtaServer::begin() {
    // Don't start server yet - wait for enable()
    Serial.printf("OTA server ready (disabled) on port %d\n", OTA_PORT);
}

void OtaServer::enable() {
    if (enabled_) return;
    
    server_.on("/firmware", HTTP_POST,
        [this]() {
            // Final response handler - CORS headers sent in handleFirmware
        },
        [this]() { handleFirmware(); }
    );

    server_.on("/filesystem", HTTP_POST,
        [this]() {
            // Final response handler - CORS headers sent in handleFilesystem
        },
        [this]() { handleFilesystem(); }
    );

    // Handle preflight OPTIONS requests for CORS
    server_.on("/firmware", HTTP_OPTIONS, [this]() {
        server_.sendHeader("Access-Control-Allow-Origin", "*");
        server_.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
        server_.sendHeader("Access-Control-Allow-Headers", "Content-Type");
        server_.send(204);
    });
    server_.on("/filesystem", HTTP_OPTIONS, [this]() {
        server_.sendHeader("Access-Control-Allow-Origin", "*");
        server_.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
        server_.sendHeader("Access-Control-Allow-Headers", "Content-Type");
        server_.send(204);
    });

    server_.begin();
    enabled_ = true;
    last_activity_ms_ = millis();
    Serial.printf("OTA server ENABLED on port %d\n", OTA_PORT);
}

void OtaServer::disable() {
    if (!enabled_) return;
    server_.stop();
    enabled_ = false;
    Serial.printf("OTA server DISABLED\n");
}

void OtaServer::loop() {
    if (!enabled_) return;
    
    server_.handleClient();
    
    // Auto-disable after timeout
    if (millis() - last_activity_ms_ > OTA_TIMEOUT_MS) {
        Serial.printf("OTA server auto-disabled after %d ms of inactivity\n", OTA_TIMEOUT_MS);
        disable();
    }
}

void OtaServer::handleFirmware() {
    last_activity_ms_ = millis();  // Reset timeout on activity
    HTTPUpload& upload = server_.upload();

    if (upload.status == UPLOAD_FILE_START) {
        // Get firmware size from query parameter
        size_t firmware_size = 0;
        if (server_.hasArg("size")) {
            firmware_size = server_.arg("size").toInt();
        }
        Serial.printf("OTA firmware: %s, size=%u\n", upload.filename.c_str(), firmware_size);
        if (firmware_size == 0 || !Update.begin(firmware_size)) {
            Serial.printf("OTA begin failed: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        last_activity_ms_ = millis();  // Reset timeout on each chunk
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Serial.printf("OTA write failed: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        Serial.printf("OTA firmware upload complete: %u bytes\n", upload.totalSize);
        if (Update.end(true)) {
            Serial.printf("OTA firmware validated OK, restarting...\n");
        } else {
            Serial.printf("OTA end failed: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        Serial.println("OTA firmware aborted");
        Update.end(false);
    }

    // Send response after upload completes
    if (upload.status == UPLOAD_FILE_END || upload.status == UPLOAD_FILE_ABORTED) {
        server_.sendHeader("Access-Control-Allow-Origin", "*");
        if (Update.hasError()) {
            Serial.printf("OTA firmware has error, sending 500\n");
            server_.send(500, "application/json", "{\"error\":\"firmware update failed\"}");
        } else {
            Serial.printf("OTA firmware success, sending 200 and restarting\n");
            server_.send(200, "application/json", "{\"success\":true,\"message\":\"rebooting\"}");
            server_.client().stop();
            delay(1000);
            Serial.printf("Calling ESP.restart() now...\n");
            Serial.flush();
            ESP.restart();
        }
    }
}

void OtaServer::handleFilesystem() {
    last_activity_ms_ = millis();  // Reset timeout on activity
    HTTPUpload& upload = server_.upload();

    if (upload.status == UPLOAD_FILE_START) {
        // Get filesystem size from query parameter
        size_t fs_size = 0;
        if (server_.hasArg("size")) {
            fs_size = server_.arg("size").toInt();
        }
        Serial.printf("OTA filesystem: %s, size=%u\n", upload.filename.c_str(), fs_size);
        if (fs_size == 0 || !Update.begin(fs_size, U_SPIFFS)) {
            Serial.printf("OTA-FS begin failed: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        last_activity_ms_ = millis();  // Reset timeout on each chunk
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Serial.printf("OTA-FS write failed: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (Update.end(true)) {  // true = reboot after filesystem update
            Serial.printf("OTA filesystem success: %u bytes, rebooting...\n", upload.totalSize);
        } else {
            Serial.printf("OTA-FS end failed: %s\n", Update.errorString());
        }
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        Serial.println("OTA filesystem aborted");
        Update.end(false);
    }

    // Send response after upload completes
    if (upload.status == UPLOAD_FILE_END || upload.status == UPLOAD_FILE_ABORTED) {
        server_.sendHeader("Access-Control-Allow-Origin", "*");
        if (Update.hasError()) {
            server_.send(500, "application/json", "{\"error\":\"filesystem update failed\"}");
        } else {
            server_.send(200, "application/json", "{\"success\":true,\"message\":\"rebooting\"}");
            server_.client().stop();
            delay(1000);
            ESP.restart();
        }
    }
}
