#include <Arduino.h>
#include <time.h>
#include <nvs.h>
#include "web_server.h"
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Update.h>
#include "auth.h"
#include "wifi_manager.h"
#include "ds18b20.h"
#include "pulse_counter.h"
#include "history.h"
#include "led.h"
#include "ntp_manager.h"

// Forward declaration to avoid HTTP method conflicts
void enableOtaServer();

static String wifiTestResult = "";

WebServerManager webServer;

WebServerManager::WebServerManager() : server_(80) {}

String WebServerManager::getSessionFromCookie(AsyncWebServerRequest* request) const {
    if (request->hasHeader("Cookie")) {
        String cookie = request->header("Cookie");
        int idx = cookie.indexOf("session=");
        if (idx >= 0) {
            String val = cookie.substring(idx + 8);
            int end = val.indexOf(';');
            if (end > 0) val = val.substring(0, end);
            return val;
        }
    }
    return "";
}

bool WebServerManager::checkAuth(AsyncWebServerRequest* request) const {
    if (!auth.isAuthRequired()) return true;
    String session = getSessionFromCookie(request);
    return auth.validateSession(session.c_str());
}

void WebServerManager::begin() {
    // API routes first (before serveStatic which catches everything)

    // Public POST
    server_.on("/api/login", HTTP_POST, [this](AsyncWebServerRequest* req) { handleLogin(req); });

    // Public GET (read-only, no auth required)
    server_.on("/api/data", HTTP_GET, [this](AsyncWebServerRequest* req) {
        handleApiData(req);
    });

    server_.on("/api/settings", HTTP_GET, [this](AsyncWebServerRequest* req) {
        handleApiSettings(req);
    });

    server_.on("/api/wifi/scan", HTTP_GET, [this](AsyncWebServerRequest* req) {
        handleApiWifiScan(req);
    });

    server_.on("/api/history", HTTP_GET, [this](AsyncWebServerRequest* req) {
        handleApiHistory(req);
    });

    server_.on("/api/sensors", HTTP_GET, [this](AsyncWebServerRequest* req) {
        handleApiSensors(req);
    });

    server_.on("/api/status", HTTP_GET, [this](AsyncWebServerRequest* req) {
        handleApiStatus(req);
    });

    // Enable OTA server temporarily (auth required)
    server_.on("/api/ota/enable", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        enableOtaServer();
        req->send(200, "application/json", "{\"success\":true,\"message\":\"OTA enabled for 60 seconds\"}");
    });

    // Factory reset (auth required)
    server_.on("/api/system/reset", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        handleApiSystemReset(req);
    });

    // Reboot (auth required)
    server_.on("/api/system/reboot", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        handleApiReboot(req);
    });

    // Debug NVS (auth required)
    server_.on("/api/debug/nvs", HTTP_GET, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        handleApiDebugNvs(req);
    });

    // Debug history (auth required)
    server_.on("/api/debug/history", HTTP_GET, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        handleApiDebugHistory(req);
    });

    // Clear history (auth required) — ?hours=0 or omitted: clear all,
    // ?hours=N: delete records older than N hours
    server_.on("/api/history/clear", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        handleApiHistoryClear(req);
    });

    // NTP force sync (auth required)
    server_.on("/api/ntp/sync", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        handleApiNtpSync(req);
    });

    // WiFi test result poll
    server_.on("/api/wifi/test/result", HTTP_GET, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        handleApiWifiTestResult(req);
    });

    // Protected POST (auth required)
    server_.on("/api/logout", HTTP_POST, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->send(401, "application/json", "{\"error\":\"unauthorized\"}"); return; }
        handleLogout(req);
    });

    server_.on("/api/settings", HTTP_POST,
        [this](AsyncWebServerRequest* req) {},
        nullptr,
        [this](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (!checkAuth(req)) {
                if (index + len >= total) req->send(401, "application/json", "{\"error\":\"unauthorized\"}");
                return;
            }
            handleApiSettingsPost(req, data, len, index, total);
        }
    );

    server_.on("/api/wifi/connect", HTTP_POST,
        [this](AsyncWebServerRequest* req) {},
        nullptr,
        [this](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (!checkAuth(req)) {
                if (index + len >= total) req->send(401, "application/json", "{\"error\":\"unauthorized\"}");
                return;
            }
            handleApiWifiConnect(req, data, len, index, total);
        }
    );

    server_.on("/api/wifi/test", HTTP_POST,
        [this](AsyncWebServerRequest* req) {},
        nullptr,
        [this](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            if (!checkAuth(req)) {
                if (index + len >= total) req->send(401, "application/json", "{\"error\":\"unauthorized\"}");
                return;
            }
            handleApiWifiTest(req, data, len, index, total);
        }
    );

    // Static files — serve explicitly to avoid serveStatic overhead on single-core ESP32-C3
    server_.on("/favicon.ico", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(204); // no favicon
    });
    server_.on("/", HTTP_GET, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->redirect("/login.html"); return; }
        req->send(LittleFS, "/index.html");
    });
    server_.on("/index.html", HTTP_GET, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->redirect("/login.html"); return; }
        req->send(LittleFS, "/index.html");
    });
    server_.on("/settings.html", HTTP_GET, [this](AsyncWebServerRequest* req) {
        if (!checkAuth(req)) { req->redirect("/login.html"); return; }
        req->send(LittleFS, "/settings.html");
    });
    server_.on("/login.html", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(LittleFS, "/login.html");
    });
    server_.on("/style.css", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(LittleFS, "/style.css", "text/css");
    });
    server_.on("/app.js", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(LittleFS, "/app.js", "application/javascript");
    });
    server_.on("/settings.js", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(LittleFS, "/settings.js", "application/javascript");
    });

    // SPA fallback: serve index.html for unknown non-API paths
    server_.onNotFound([this](AsyncWebServerRequest* req) { handleNotFound(req); });

    server_.begin();
    Serial.println("Web server started");
}

void WebServerManager::handleLogin(AsyncWebServerRequest* request) {
    String login, password;

    // Try POST params first (form-urlencoded)
    if (request->hasParam("login", true)) {
        login = request->getParam("login", true)->value();
    }
    if (request->hasParam("password", true)) {
        password = request->getParam("password", true)->value();
    }

    // Fallback to query params
    if (login.length() == 0 && request->hasParam("login")) {
        login = request->getParam("login")->value();
    }
    if (password.length() == 0 && request->hasParam("password")) {
        password = request->getParam("password")->value();
    }

    if (login.length() == 0) {
        request->send(400, "application/json", "{\"error\":\"missing credentials\"}");
        return;
    }

    Serial.printf("Login attempt: user='%s'\n", login.c_str());

    char session_id[37];
    if (auth.login(login.c_str(), password.c_str(), session_id, sizeof(session_id))) {
        Serial.printf("Login OK, session=%s\n", session_id);
        AsyncWebServerResponse* response = request->beginResponse(200, "application/json",
            "{\"success\":true}");
        response->addHeader("Set-Cookie", String("session=") + session_id + "; Path=/; Max-Age=3600");
        request->send(response);
    } else {
        Serial.println("Login FAILED");
        request->send(401, "application/json", "{\"error\":\"invalid credentials\"}");
    }
}

void WebServerManager::handleLogout(AsyncWebServerRequest* request) {
    String session = getSessionFromCookie(request);
    if (session.length() > 0) {
        auth.logout(session.c_str());
    }
    AsyncWebServerResponse* response = request->beginResponse(200, "application/json",
        "{\"success\":true}");
    response->addHeader("Set-Cookie", "session=; Path=/; Max-Age=0");
    request->send(response);
}

void WebServerManager::handleApiData(AsyncWebServerRequest* request) {
    led.notifyClientConnected();

    JsonDocument doc;
    const Settings& s = config.get();

    JsonArray counters = doc["counters"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        if (!s.counters[i].enabled) continue;  // Skip disabled counters
        JsonObject c = counters.add<JsonObject>();
        c["name"] = s.counters[i].name;
        c["type"] = (uint8_t)s.counters[i].type;
        c["value"] = s.counters[i].current_value;
        c["impulses"] = s.counters[i].impulse_count;
        c["impulse_weight"] = s.counters[i].impulse_weight;
        c["enabled"] = s.counters[i].enabled;
        c["digits_before"] = s.counters[i].digits_before;
        c["digits_after"] = s.counters[i].digits_after;

        if (s.counters[i].type == COUNTER_ELECTRO) {
            c["unit"] = "кВт·ч";
        } else if (s.counters[i].type == COUNTER_GAS) {
            c["unit"] = "м3";
        } else if (s.counters[i].type == COUNTER_HEAT) {
            c["unit"] = "Гкал";
        } else if (s.counters[i].type == COUNTER_TEMP) {
            c["unit"] = "°C";
        } else {
            c["unit"] = "м3";
        }

        // Temperature sensor bound to this counter (DS18B20 can be bound to any
        // enabled counter). Always present: null + has_temperature=false when none.
        float temp = ds18b20.getTemperatureForCounter(i);
        if (temp > -100.0f) {
            c["temperature"] = temp;
            c["has_temperature"] = true;
        } else {
            c["temperature"] = nullptr;
            c["has_temperature"] = false;
        }
    }

    JsonArray sensors = doc["sensors"].to<JsonArray>();
    for (uint8_t i = 0; i < ds18b20.getSensorCount(); i++) {
        const SensorReading& sr = ds18b20.getSensor(i);
        if (!sr.valid) continue;
        JsonObject obj = sensors.add<JsonObject>();
        obj["id"] = sr.id;
        obj["temperature"] = sr.temperature;

        int8_t bound_to = -1;
        for (uint8_t j = 0; j < MAX_SENSOR_BINDINGS; j++) {
            if (strcmp(s.sensor_bindings[j].sensor_id, sr.id) == 0) {
                bound_to = s.sensor_bindings[j].counter_index;
                break;
            }
        }
        obj["bound_to"] = bound_to;
    }

    doc["uptime"] = millis() / 1000;
    doc["wifi_rssi"] = wifiManager.getRSSI();
    doc["free_heap"] = ESP.getFreeHeap();
    doc["littlefs_free"] = LittleFS.totalBytes() - LittleFS.usedBytes();
    doc["firmware"] = FIRMWARE_VERSION;

    // Read web version from LittleFS
    String webVer = "N/A";
    File vf = LittleFS.open("/version.json", "r");
    if (vf) {
        JsonDocument vdoc;
        if (!deserializeJson(vdoc, vf)) {
            webVer = vdoc["web"].as<String>();
        }
        vf.close();
    }
    doc["web"] = webVer;

    doc["wifi_mode"] = wifiManager.isAPMode() ? "AP" : "STA";
    doc["wifi_ssid"] = wifiManager.getSSID();
    doc["ip"] = wifiManager.getIPAddress();
    doc["mac"] = wifiManager.getMACAddress();
    doc["ds18b20_count"] = ds18b20.getSensorCount();
    doc["history_records"] = history.getRecordCount();
    doc["auth_required"] = auth.isAuthRequired();

    String timeStr = ntpManager.getFormattedDate() + " " + ntpManager.getFormattedTime();
    doc["time"] = timeStr.length() > 1 ? timeStr : "N/A";
    doc["ntp_synced"] = ntpManager.isSynced();

    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiSettings(AsyncWebServerRequest* request) {
    JsonDocument doc;
    const Settings& s = config.get();

    doc["hostname"] = s.hostname;
    doc["wifi_ssid"] = s.wifi_ssid;
    doc["ap_mode"] = s.ap_mode;
    doc["history_interval"] = s.history_interval_sec;
    doc["onewire_gpio"] = 10;
    doc["ntp_server"] = s.ntp_server;
    doc["ntp_interval"] = s.ntp_interval_sec;
    doc["ntp_offset"] = s.ntp_offset_sec;

    JsonArray counters = doc["counters"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        JsonObject c = counters.add<JsonObject>();
        c["name"] = s.counters[i].name;
        c["type"] = (uint8_t)s.counters[i].type;
        c["gpio_pin"] = s.counters[i].gpio_pin;
        c["impulse_weight"] = s.counters[i].impulse_weight;
        c["current_value"] = s.counters[i].current_value;
        c["enabled"] = s.counters[i].enabled;
        c["color"] = s.counters[i].color;
        c["digits_before"] = s.counters[i].digits_before;
        c["digits_after"] = s.counters[i].digits_after;
    }

    JsonArray bindings = doc["sensor_bindings"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_SENSOR_BINDINGS; i++) {
        if (strlen(s.sensor_bindings[i].sensor_id) == 0) continue;
        JsonObject b = bindings.add<JsonObject>();
        b["sensor_id"] = s.sensor_bindings[i].sensor_id;
        b["counter_index"] = s.sensor_bindings[i].counter_index;
    }

    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiSettingsPost(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    if (index + len < total) return; // wait for complete body
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        request->send(400, "application/json", "{\"error\":\"invalid JSON\"}");
        return;
    }

    Settings& s = config.get();

    // Reset counters if requested
    if (doc["reset_counters"] | false) {
        for (uint8_t j = 0; j < MAX_COUNTERS; j++) {
            s.counters[j].enabled = false;
            s.counters[j].gpio_pin = j;
            s.counters[j].type = COUNTER_WATER;
            s.counters[j].impulse_weight = 10.0f;
            s.counters[j].current_value = 0.0f;
            s.counters[j].impulse_count = 0;
            snprintf(s.counters[j].name, COUNTER_NAME_LEN, "Счётчик %d", j + 1);
        }
        config.save();
        request->send(200, "application/json", "{\"success\":true,\"message\":\"counters reset\"}");
        return;
    }

    if (doc.containsKey("hostname")) {
        strncpy(s.hostname, doc["hostname"] | s.hostname, HOSTNAME_LEN - 1);
    }
    if (doc.containsKey("history_interval")) {
        s.history_interval_sec = doc["history_interval"] | s.history_interval_sec;
    }
    if (doc.containsKey("ntp_server")) {
        const char* ntp = doc["ntp_server"] | s.ntp_server;
        strncpy(s.ntp_server, ntp, NTP_SERVER_LEN - 1);
    }
    if (doc.containsKey("ntp_interval")) {
        s.ntp_interval_sec = doc["ntp_interval"] | s.ntp_interval_sec;
    }
    if (doc.containsKey("ntp_offset")) {
        s.ntp_offset_sec = doc["ntp_offset"] | s.ntp_offset_sec;
    }
    if (doc.containsKey("ntp_server") || doc.containsKey("ntp_interval") || doc.containsKey("ntp_offset")) {
        ntpManager.reconfigure(s.ntp_server, s.ntp_interval_sec, s.ntp_offset_sec);
    }
    if (doc.containsKey("onewire_gpio")) {
        s.onewire_gpio = 10;  // OneWire always on GPIO 10
    }

    if (doc.containsKey("counters") && doc["counters"].is<JsonArray>()) {
        JsonArray counters = doc["counters"];

        // Disable all counters first (but keep their values)
        for (uint8_t j = 0; j < MAX_COUNTERS; j++) {
            s.counters[j].enabled = false;
        }

        // Now write received counters
        uint8_t i = 0;
        for (JsonObject c : counters) {
            if (i >= MAX_COUNTERS) break;
            if (c.containsKey("name")) {
                strncpy(s.counters[i].name, c["name"] | s.counters[i].name, COUNTER_NAME_LEN - 1);
            }
            if (c.containsKey("type")) {
                s.counters[i].type = (CounterType)(c["type"].as<uint8_t>());
            }
            if (c.containsKey("gpio_pin")) {
                s.counters[i].gpio_pin = c["gpio_pin"].as<uint8_t>();
            }
            if (c.containsKey("impulse_weight")) {
                s.counters[i].impulse_weight = c["impulse_weight"].as<float>();
            }
            if (c.containsKey("current_value")) {
                s.counters[i].current_value = c["current_value"].as<float>();
            }
            if (c.containsKey("enabled")) {
                s.counters[i].enabled = c["enabled"].as<bool>();
            }
            if (c.containsKey("color")) {
                strncpy(s.counters[i].color, c["color"] | "#4a90d9", 7);
                s.counters[i].color[7] = '\0';
            }
            if (c.containsKey("digits_before")) {
                s.counters[i].digits_before = c["digits_before"].as<uint8_t>();
            }
            if (c.containsKey("digits_after")) {
                s.counters[i].digits_after = c["digits_after"].as<uint8_t>();
            }
            i++;
        }
    }

    if (doc.containsKey("sensor_bindings") && doc["sensor_bindings"].is<JsonArray>()) {
        JsonArray bindings = doc["sensor_bindings"];
        uint8_t i = 0;
        for (uint8_t j = 0; j < MAX_SENSOR_BINDINGS; j++) {
            s.sensor_bindings[j].sensor_id[0] = '\0';
            s.sensor_bindings[j].counter_index = -1;
        }
        for (JsonObject b : bindings) {
            if (i >= MAX_SENSOR_BINDINGS) break;
            if (b.containsKey("sensor_id")) {
                strncpy(s.sensor_bindings[i].sensor_id, b["sensor_id"] | "", SENSOR_ID_LEN - 1);
            }
            if (b.containsKey("counter_index")) {
                s.sensor_bindings[i].counter_index = b["counter_index"].as<int8_t>();
            }
            i++;
        }
    }

    if (doc.containsKey("password") && doc["password"].is<const char*>()) {
        const char* pwd = doc["password"];
        if (strlen(pwd) > 0) {
            auth.changePassword(pwd);
        }
    }
    if (doc.containsKey("login") && doc["login"].is<const char*>()) {
        const char* lgn = doc["login"];
        if (strlen(lgn) > 0) {
            auth.changeLogin(lgn);
        }
    }

    config.save();
    request->send(200, "application/json", "{\"success\":true}");
}

void WebServerManager::handleApiWifiScan(AsyncWebServerRequest* request) {
    // Non-blocking scan: start scan on first call, return results when ready
    static bool scan_requested = false;

    if (!scan_requested) {
        // Start a new scan
        wifiManager.startScan();
        scan_requested = true;
        request->send(200, "application/json", "{\"status\":\"scanning\"}");
        return;
    }

    if (!wifiManager.isScanComplete()) {
        // Scan still in progress
        request->send(200, "application/json", "{\"status\":\"scanning\"}");
        return;
    }

    // Scan complete — return results
    scan_requested = false;

    WifiNetwork networks[MAX_SCAN_RESULTS];
    uint8_t count = wifiManager.getScanResults(networks, MAX_SCAN_RESULTS);

    JsonDocument doc;
    JsonArray arr = doc["networks"].to<JsonArray>();
    for (uint8_t i = 0; i < count; i++) {
        JsonObject net = arr.add<JsonObject>();
        net["ssid"] = networks[i].ssid;
        net["rssi"] = networks[i].rssi;
        net["encryption"] = networks[i].encryption > 0;
    }
    doc["count"] = count;

    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiWifiConnect(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    if (index + len < total) return; // wait for complete body
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        request->send(400, "application/json", "{\"error\":\"invalid JSON\"}");
        return;
    }

    const char* ssid = doc["ssid"] | "";
    const char* password = doc["password"] | "";

    if (strlen(ssid) == 0) {
        request->send(400, "application/json", "{\"error\":\"SSID required\"}");
        return;
    }

    Settings& s = config.get();
    strncpy(s.wifi_ssid, ssid, SSID_LEN - 1);
    strncpy(s.wifi_password, password, PASSWORD_LEN - 1);
    s.ap_mode = false;
    s.configured = true;
    config.save();

    request->send(200, "application/json", "{\"success\":true,\"message\":\"reconnecting\"}");

    // Settings are saved — reboot and connect non-blocking at boot.
    // (Previously this blocked up to 30s in connectManual() inside the
    //  HTTP handler context before restarting.)
    delay(1000);
    ESP.restart();
}

void WebServerManager::handleApiWifiTest(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    if (index + len < total) return;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, data, len);
    if (err) {
        request->send(400, "application/json", "{\"error\":\"invalid JSON\"}");
        return;
    }

    const char* ssid = doc["ssid"] | "";
    const char* password = doc["password"] | "";

    if (strlen(ssid) == 0) {
        request->send(400, "application/json", "{\"error\":\"SSID required\"}");
        return;
    }

    // Send response immediately before touching WiFi
    request->send(200, "application/json", "{\"success\":true,\"message\":\"testing\"}");

    // Schedule WiFi test for loop()
    wifi_test_ssid_ = String(ssid);
    wifi_test_pwd_ = String(password);
    wifi_test_was_ap_ = wifiManager.isAPMode();
    wifi_test_pending_ = true;
    wifi_test_started_ = false;
    wifiTestResult = "testing";
}

void WebServerManager::loop() {
    if (!wifi_test_pending_) return;

    if (!wifi_test_started_) {
        wifi_test_started_ = true;
        wifi_test_start_ms_ = millis();
        WiFi.disconnect();
        delay(200);
        WiFi.mode(WIFI_STA);
        WiFi.begin(wifi_test_ssid_.c_str(), wifi_test_pwd_.c_str());
        Serial.printf("WiFi test: connecting to '%s'...\n", wifi_test_ssid_.c_str());
        return;
    }

    // Check if test is still running
    if (millis() - wifi_test_start_ms_ < 15000) {
        wl_status_t status = WiFi.status();
        if (status == WL_CONNECTED) {
            wifiTestResult = String("{\"success\":true,\"ip\":\"") + WiFi.localIP().toString() + "\"}";
            Serial.printf("WiFi test OK, IP: %s\n", WiFi.localIP().toString().c_str());
            WiFi.disconnect();
            delay(200);
            if (wifi_test_was_ap_) {
                wifiManager.startAP();
            } else {
                Settings& s = config.get();
                wifiManager.connectToWifi(s.wifi_ssid, s.wifi_password);
            }
            wifi_test_pending_ = false;
        } else if (status == WL_CONNECT_FAILED) {
            wifiTestResult = "{\"success\":false,\"error\":\"wrong password\"}";
            Serial.println("WiFi test: wrong password");
            WiFi.disconnect();
            delay(200);
            if (wifi_test_was_ap_) {
                wifiManager.startAP();
            } else {
                Settings& s = config.get();
                wifiManager.connectToWifi(s.wifi_ssid, s.wifi_password);
            }
            wifi_test_pending_ = false;
        } else if (status == WL_NO_SSID_AVAIL) {
            wifiTestResult = "{\"success\":false,\"error\":\"network not found\"}";
            Serial.println("WiFi test: network not found");
            WiFi.disconnect();
            delay(200);
            if (wifi_test_was_ap_) {
                wifiManager.startAP();
            } else {
                Settings& s = config.get();
                wifiManager.connectToWifi(s.wifi_ssid, s.wifi_password);
            }
            wifi_test_pending_ = false;
        }
        return;
    }

    // Timeout
    wifiTestResult = "{\"success\":false,\"error\":\"connection timeout\"}";
    Serial.println("WiFi test: timeout");
    WiFi.disconnect();
    delay(200);
    if (wifi_test_was_ap_) {
        wifiManager.startAP();
    } else {
        Settings& s = config.get();
        wifiManager.connectToWifi(s.wifi_ssid, s.wifi_password);
    }
    wifi_test_pending_ = false;
}

void WebServerManager::handleApiWifiTestResult(AsyncWebServerRequest* request) {
    if (wifiTestResult.length() == 0 || wifiTestResult == "testing") {
        request->send(200, "application/json", "{\"status\":\"testing\"}");
    } else {
        // Send result and clear it so polling stops
        String resp = wifiTestResult;
        wifiTestResult = "";
        request->send(200, "application/json", resp);
    }
}

void WebServerManager::handleApiHistory(AsyncWebServerRequest* request) {
    uint32_t hours = 24;
    if (request->hasParam("hours")) {
        hours = request->getParam("hours")->value().toInt();
        if (hours == 0 || hours > 168) hours = 24;
    }

    // Use real time (NTP) if available, otherwise fallback to millis
    uint32_t now_sec = ntpManager.getTimestamp();
    if (now_sec == 0) {
        now_sec = millis() / 1000;
    }
    uint32_t window = hours * 3600;
    uint32_t since = (now_sec > window) ? (now_sec - window) : 0;

    HistoryRecord* buf = new HistoryRecord[500];
    uint16_t count = history.getRecords(buf, 500, since);

    JsonDocument doc;
    JsonArray records = doc["records"].to<JsonArray>();

    for (uint16_t i = 0; i < count; i++) {
        JsonObject r = records.add<JsonObject>();
        r["ts"] = buf[i].timestamp;

        JsonArray vals = r["v"].to<JsonArray>();
        for (uint8_t j = 0; j < MAX_COUNTERS; j++) {
            vals.add(buf[i].values[j]);
        }

        JsonArray temps = r["t"].to<JsonArray>();
        for (uint8_t j = 0; j < MAX_SENSOR_BINDINGS; j++) {
            if (buf[i].temperatures[j] > -100.0f) {
                // 1 decimal place — old records were stored with full DS18B20 precision
                temps.add(roundf(buf[i].temperatures[j] * 10.0f) / 10.0f);
            } else {
                temps.add(nullptr);
            }
        }
    }

    // Counter metadata — all 6 slots, index-aligned with records' v[]/t[] arrays
    const Settings& hs = config.get();
    JsonArray countersMeta = doc["counters"].to<JsonArray>();
    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        JsonObject c = countersMeta.add<JsonObject>();
        c["index"] = i;
        c["name"] = hs.counters[i].name;
        c["type"] = (uint8_t)hs.counters[i].type;
        c["enabled"] = hs.counters[i].enabled;
        c["temperature_bound"] = ds18b20.hasTemperatureForCounter(i);
        if (hs.counters[i].type == COUNTER_ELECTRO) {
            c["unit"] = "кВт·ч";
        } else if (hs.counters[i].type == COUNTER_GAS) {
            c["unit"] = "м3";
        } else if (hs.counters[i].type == COUNTER_HEAT) {
            c["unit"] = "Гкал";
        } else if (hs.counters[i].type == COUNTER_TEMP) {
            c["unit"] = "°C";
        } else {
            c["unit"] = "м3";
        }
    }

    doc["count"] = count;

    delete[] buf;

    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiSensors(AsyncWebServerRequest* request) {
    ds18b20.scanSensors();

    JsonDocument doc;
    const Settings& s = config.get();

    JsonArray sensors = doc["sensors"].to<JsonArray>();
    for (uint8_t i = 0; i < ds18b20.getSensorCount(); i++) {
        const SensorReading& sr = ds18b20.getSensor(i);
        JsonObject obj = sensors.add<JsonObject>();
        obj["id"] = sr.id;
        if (sr.valid) {
            obj["temperature"] = sr.temperature;
        }
        obj["valid"] = sr.valid;

        int8_t bound_to = -1;
        for (uint8_t j = 0; j < MAX_SENSOR_BINDINGS; j++) {
            if (strcmp(s.sensor_bindings[j].sensor_id, sr.id) == 0) {
                bound_to = s.sensor_bindings[j].counter_index;
                break;
            }
        }
        obj["bound_to"] = bound_to;
    }

    doc["count"] = ds18b20.getSensorCount();

    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiStatus(AsyncWebServerRequest* request) {
    JsonDocument doc;

    doc["firmware"] = FIRMWARE_VERSION;

    // Read web version from LittleFS
    String webVer = "N/A";
    File vf = LittleFS.open("/version.json", "r");
    if (vf) {
        JsonDocument vdoc;
        if (!deserializeJson(vdoc, vf)) {
            webVer = vdoc["web"].as<String>();
        }
        vf.close();
    }
    doc["web"] = webVer;

    doc["uptime"] = millis() / 1000;
    doc["free_heap"] = ESP.getFreeHeap();
    doc["wifi_mode"] = wifiManager.isAPMode() ? "AP" : "STA";
    doc["wifi_ssid"] = wifiManager.getSSID();
    doc["wifi_rssi"] = wifiManager.getRSSI();
    doc["ip"] = wifiManager.getIPAddress();
    doc["mac"] = wifiManager.getMACAddress();
    doc["ds18b20_count"] = ds18b20.getSensorCount();
    doc["history_records"] = history.getRecordCount();
    doc["auth_required"] = auth.isAuthRequired();

    String timeStr = ntpManager.getFormattedDate() + " " + ntpManager.getFormattedTime();
    doc["time"] = timeStr.length() > 1 ? timeStr : "N/A";

    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiSystemReset(AsyncWebServerRequest* request) {
    request->send(200, "application/json", "{\"success\":true,\"message\":\"resetting...\"}");
    delay(500);
    config.reset();
    ESP.restart();
}

void WebServerManager::handleApiReboot(AsyncWebServerRequest* request) {
    request->send(200, "application/json", "{\"success\":true,\"message\":\"rebooting...\"}");
    delay(500);
    ESP.restart();
}

void WebServerManager::handleApiDebugNvs(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    // Read raw NVS values for debugging
    nvs_handle_t h;
    if (nvs_open("waterius", NVS_READONLY, &h) == ESP_OK) {
        uint8_t configured = 0;
        nvs_get_u8(h, "configured", &configured);
        doc["configured"] = configured;
        
        for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
            char key[16];
            char obj_key[16];
            
            snprintf(key, sizeof(key), "c%d_val", i);
            snprintf(obj_key, sizeof(obj_key), "c%d_val", i);
            float val = 0;
            size_t len = sizeof(float);
            nvs_get_blob(h, key, &val, &len);
            doc[obj_key] = val;
            
            snprintf(key, sizeof(key), "c%d_imp", i);
            snprintf(obj_key, sizeof(obj_key), "c%d_imp", i);
            uint32_t imp = 0;
            nvs_get_u32(h, key, &imp);
            doc[obj_key] = imp;
            
            snprintf(key, sizeof(key), "c%d_en", i);
            snprintf(obj_key, sizeof(obj_key), "c%d_en", i);
            uint8_t en = 0;
            nvs_get_u8(h, key, &en);
            doc[obj_key] = en;
        }
        nvs_close(h);
    }
    
    // Also show current RAM values
    const Settings& s = config.get();
    doc["ram_configured"] = s.configured;
    doc["save_count"] = config.getSaveCount();
    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "ram_c%d_val", i);
        doc[key] = s.counters[i].current_value;
        snprintf(key, sizeof(key), "ram_c%d_imp", i);
        doc[key] = s.counters[i].impulse_count;
        snprintf(key, sizeof(key), "ram_c%d_en", i);
        doc[key] = s.counters[i].enabled;
    }
    
    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiHistoryClear(AsyncWebServerRequest* request) {
    uint32_t hours = 0;
    if (request->hasParam("hours")) {
        int h = request->getParam("hours")->value().toInt();
        if (h > 0) hours = (uint32_t)h;
    }

    uint16_t removed;
    if (hours == 0) {
        // Clear everything
        removed = history.getRecordCount();
        history.clear();
    } else {
        // Delete records older than N hours (same time base as record stamps)
        uint32_t now_sec = ntpManager.getTimestamp();
        if (now_sec == 0) now_sec = millis() / 1000;
        uint32_t span = hours * 3600;
        uint32_t cutoff = (now_sec > span) ? (now_sec - span) : 0;
        removed = history.clearOlderThan(cutoff);
    }

    JsonDocument doc;
    doc["success"] = true;
    doc["removed"] = removed;
    doc["remaining"] = history.getRecordCount();

    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiDebugHistory(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    // NTP status
    doc["ntp_synced"] = ntpManager.isSynced();
    doc["ntp_timestamp"] = ntpManager.getTimestamp();
    doc["millis_sec"] = millis() / 1000;
    
    // Settings
    const Settings& s = config.get();
    doc["history_interval_sec"] = s.history_interval_sec;
    
    // LittleFS status
    doc["littlefs_total"] = LittleFS.totalBytes();
    doc["littlefs_used"] = LittleFS.usedBytes();
    doc["littlefs_free"] = LittleFS.totalBytes() - LittleFS.usedBytes();
    
    // History status
    doc["history_count"] = history.getRecordCount();
    doc["history_head"] = history.getHead();
    doc["update_count"] = history.getUpdateCount();
    doc["add_count"] = history.getAddCount();
    doc["last_add_ok"] = history.getLastAddOk();
    
    // Check LittleFS files
    doc["idx_exists"] = littlefsFileExists("/hist_idx.json");
    int file_count = 0;
    File root = LittleFS.open("/");
    if (root) {
        File f = root.openNextFile();
        while (f && file_count < 20) {
            String name = f.name();
            if (name.startsWith("hist_")) file_count++;
            f = root.openNextFile();
        }
        root.close();
    }
    doc["hist_files_found"] = file_count;
    
    // Read first 5 records
    HistoryRecord* buf = new HistoryRecord[5];
    uint16_t count = history.getRecords(buf, 5, 0);
    doc["first_records_count"] = count;
    
    JsonArray records = doc["first_records"].to<JsonArray>();
    for (uint16_t i = 0; i < count; i++) {
        JsonObject r = records.add<JsonObject>();
        r["ts"] = buf[i].timestamp;
        JsonArray vals = r["v"].to<JsonArray>();
        for (uint8_t j = 0; j < MAX_COUNTERS; j++) {
            vals.add(buf[i].values[j]);
        }
    }
    delete[] buf;
    
    String output;
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void WebServerManager::handleApiNtpSync(AsyncWebServerRequest* request) {
    const Settings& s = config.get();
    ntpManager.reconfigure(s.ntp_server, s.ntp_interval_sec, s.ntp_offset_sec);
    // Force immediate sync
    struct tm timeinfo;
    bool ok = getLocalTime(&timeinfo, 5000);
    if (ok) {
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
        String resp = "{\"success\":true,\"time\":\"";
        resp += buf;
        resp += "\"}";
        request->send(200, "application/json", resp);
    } else {
        request->send(200, "application/json", "{\"success\":false,\"error\":\"NTP sync failed\"}");
    }
}

void WebServerManager::handleNotFound(AsyncWebServerRequest* request) {
    // API paths that weren't matched — return 404, don't serve index.html
    if (request->url().startsWith("/api/")) {
        request->send(404, "application/json", "{\"error\":\"not found\"}");
        return;
    }

    if (!checkAuth(request) && request->url() != "/login.html") {
        request->redirect("/login.html");
        return;
    }

    if (LittleFS.exists(request->url())) {
        request->send(LittleFS, request->url());
    } else {
        request->send(LittleFS, "/index.html");
    }
}
