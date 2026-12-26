#include "config.h"
#include "history.h"
#include <nvs_flash.h>
#include <nvs.h>

static nvs_handle_t nvs_hdl = 0;

Config config;

Config::Config() : last_history_ms_(0), save_count_(0) {}

// Helper functions for NVS operations with immediate commit
static void nvs_put_bool(nvs_handle_t h, const char* key, bool value) {
    nvs_set_u8(h, key, value ? 1 : 0);
    nvs_commit(h);
}

static void nvs_put_u8(nvs_handle_t h, const char* key, uint8_t value) {
    nvs_set_u8(h, key, value);
    nvs_commit(h);
}

static void nvs_put_u16(nvs_handle_t h, const char* key, uint16_t value) {
    nvs_set_u16(h, key, value);
    nvs_commit(h);
}

static void nvs_put_i8(nvs_handle_t h, const char* key, int8_t value) {
    nvs_set_i8(h, key, value);
    nvs_commit(h);
}

static void nvs_put_i32(nvs_handle_t h, const char* key, int32_t value) {
    nvs_set_i32(h, key, value);
    nvs_commit(h);
}

static void nvs_put_u32(nvs_handle_t h, const char* key, uint32_t value) {
    nvs_set_u32(h, key, value);
    nvs_commit(h);
}

static void nvs_put_float(nvs_handle_t h, const char* key, float value) {
    nvs_set_blob(h, key, &value, sizeof(float));
    nvs_commit(h);
}

static void nvs_put_string(nvs_handle_t h, const char* key, const char* value) {
    nvs_set_str(h, key, value);
    nvs_commit(h);
}

static bool nvs_get_bool(nvs_handle_t h, const char* key, bool default_val) {
    uint8_t val = default_val ? 1 : 0;
    size_t len = sizeof(uint8_t);
    if (nvs_get_u8(h, key, &val) != ESP_OK) return default_val;
    return val != 0;
}

static uint8_t nvs_get_u8_safe(nvs_handle_t h, const char* key, uint8_t default_val) {
    uint8_t val = default_val;
    if (nvs_get_u8(h, key, &val) != ESP_OK) return default_val;
    return val;
}

static uint16_t nvs_get_u16_safe(nvs_handle_t h, const char* key, uint16_t default_val) {
    uint16_t val = default_val;
    if (nvs_get_u16(h, key, &val) != ESP_OK) return default_val;
    return val;
}

static int8_t nvs_get_i8_safe(nvs_handle_t h, const char* key, int8_t default_val) {
    int8_t val = default_val;
    if (nvs_get_i8(h, key, &val) != ESP_OK) return default_val;
    return val;
}

static int32_t nvs_get_i32_safe(nvs_handle_t h, const char* key, int32_t default_val) {
    int32_t val = default_val;
    if (nvs_get_i32(h, key, &val) != ESP_OK) return default_val;
    return val;
}

static uint32_t nvs_get_u32_safe(nvs_handle_t h, const char* key, uint32_t default_val) {
    uint32_t val = default_val;
    if (nvs_get_u32(h, key, &val) != ESP_OK) return default_val;
    return val;
}

static float nvs_get_float_safe(nvs_handle_t h, const char* key, float default_val) {
    float val = default_val;
    size_t len = sizeof(float);
    if (nvs_get_blob(h, key, &val, &len) != ESP_OK) return default_val;
    return val;
}

static void nvs_get_string_safe(nvs_handle_t h, const char* key, char* buf, size_t buf_size, const char* default_val) {
    size_t len = buf_size;
    if (nvs_get_str(h, key, buf, &len) != ESP_OK) {
        strncpy(buf, default_val, buf_size - 1);
        buf[buf_size - 1] = '\0';
    }
}

void Config::begin() {
    // Initialize NVS
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    
    // Open NVS handle
    nvs_open("waterius", NVS_READWRITE, &nvs_hdl);
    load();
}

void Config::load() {
    if (!nvs_get_bool(nvs_hdl, "configured", false)) {
        setDefaults();
        return;
    }

    settings_.configured = true;
    settings_.ap_mode = nvs_get_bool(nvs_hdl, "ap_mode", true);

    nvs_get_string_safe(nvs_hdl, "wifi_ssid", settings_.wifi_ssid, SSID_LEN, "");
    nvs_get_string_safe(nvs_hdl, "wifi_pwd", settings_.wifi_password, PASSWORD_LEN, "");
    nvs_get_string_safe(nvs_hdl, "hostname", settings_.hostname, HOSTNAME_LEN, "waterius-c3");
    nvs_get_string_safe(nvs_hdl, "login", settings_.login, LOGIN_LEN, "admin");
    nvs_get_string_safe(nvs_hdl, "pwd_hash", settings_.password_hash, 65, "");

    settings_.onewire_gpio = nvs_get_u8_safe(nvs_hdl, "ow_gpio", 10);
    settings_.history_interval_sec = nvs_get_u16_safe(nvs_hdl, "hist_int", 300);

    nvs_get_string_safe(nvs_hdl, "ntp_server", settings_.ntp_server, NTP_SERVER_LEN, "pool.ntp.org");
    if (strlen(settings_.ntp_server) == 0) {
        strncpy(settings_.ntp_server, "pool.ntp.org", NTP_SERVER_LEN - 1);
        settings_.ntp_server[NTP_SERVER_LEN - 1] = '\0';
    }
    settings_.ntp_interval_sec = nvs_get_u16_safe(nvs_hdl, "ntp_int", 60);
    settings_.ntp_offset_sec = nvs_get_i32_safe(nvs_hdl, "ntp_off", 25200);

    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "c%d_gpio", i);
        settings_.counters[i].gpio_pin = nvs_get_u8_safe(nvs_hdl, key, i);

        snprintf(key, sizeof(key), "c%d_type", i);
        settings_.counters[i].type = (CounterType)nvs_get_u8_safe(nvs_hdl, key, 0);

        snprintf(key, sizeof(key), "c%d_iw", i);
        settings_.counters[i].impulse_weight = nvs_get_float_safe(nvs_hdl, key, (i < 2) ? 10.0f : 1600.0f);

        snprintf(key, sizeof(key), "c%d_val", i);
        settings_.counters[i].current_value = nvs_get_float_safe(nvs_hdl, key, 0.0f);

        snprintf(key, sizeof(key), "c%d_imp", i);
        settings_.counters[i].impulse_count = nvs_get_u32_safe(nvs_hdl, key, 0);

        snprintf(key, sizeof(key), "c%d_name", i);
        const char* defaults[] = {"Холодная вода", "Горячая вода", "Электричество", "Газ", "Тепло", "Вода 2"};
        nvs_get_string_safe(nvs_hdl, key, settings_.counters[i].name, COUNTER_NAME_LEN, defaults[i < 6 ? i : 0]);
        if (strlen(settings_.counters[i].name) == 0) {
            strncpy(settings_.counters[i].name, defaults[i < 6 ? i : 0], COUNTER_NAME_LEN - 1);
        }

        snprintf(key, sizeof(key), "c%d_en", i);
        settings_.counters[i].enabled = nvs_get_bool(nvs_hdl, key, true);

        snprintf(key, sizeof(key), "c%d_color", i);
        const char* def_colors[] = {"#4a90d9", "#d9534f", "#5cb85c", "#f0ad4e", "#5bc0de", "#9b59b6"};
        nvs_get_string_safe(nvs_hdl, key, settings_.counters[i].color, 8, def_colors[i]);

        snprintf(key, sizeof(key), "c%d_db", i);
        settings_.counters[i].digits_before = nvs_get_u8_safe(nvs_hdl, key, 6);
        snprintf(key, sizeof(key), "c%d_da", i);
        settings_.counters[i].digits_after = nvs_get_u8_safe(nvs_hdl, key, 3);
    }

    for (uint8_t i = 0; i < MAX_SENSOR_BINDINGS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "sb%d_id", i);
        nvs_get_string_safe(nvs_hdl, key, settings_.sensor_bindings[i].sensor_id, SENSOR_ID_LEN, "");
        snprintf(key, sizeof(key), "sb%d_ci", i);
        settings_.sensor_bindings[i].counter_index = nvs_get_i8_safe(nvs_hdl, key, -1);
    }
}

void Config::save() {
    nvs_put_bool(nvs_hdl, "configured", settings_.configured);
    nvs_put_bool(nvs_hdl, "ap_mode", settings_.ap_mode);

    nvs_put_string(nvs_hdl, "wifi_ssid", settings_.wifi_ssid);
    nvs_put_string(nvs_hdl, "wifi_pwd", settings_.wifi_password);
    nvs_put_string(nvs_hdl, "hostname", settings_.hostname);
    nvs_put_string(nvs_hdl, "login", settings_.login);
    nvs_put_string(nvs_hdl, "pwd_hash", settings_.password_hash);

    nvs_put_u8(nvs_hdl, "ow_gpio", settings_.onewire_gpio);
    nvs_put_u16(nvs_hdl, "hist_int", settings_.history_interval_sec);

    nvs_put_string(nvs_hdl, "ntp_server", settings_.ntp_server);
    nvs_put_u16(nvs_hdl, "ntp_int", settings_.ntp_interval_sec);
    nvs_put_i32(nvs_hdl, "ntp_off", settings_.ntp_offset_sec);

    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "c%d_gpio", i);
        nvs_put_u8(nvs_hdl, key, settings_.counters[i].gpio_pin);

        snprintf(key, sizeof(key), "c%d_type", i);
        nvs_put_u8(nvs_hdl, key, (uint8_t)settings_.counters[i].type);

        snprintf(key, sizeof(key), "c%d_iw", i);
        nvs_put_float(nvs_hdl, key, settings_.counters[i].impulse_weight);

        snprintf(key, sizeof(key), "c%d_val", i);
        nvs_put_float(nvs_hdl, key, settings_.counters[i].current_value);

        snprintf(key, sizeof(key), "c%d_imp", i);
        nvs_put_u32(nvs_hdl, key, settings_.counters[i].impulse_count);

        snprintf(key, sizeof(key), "c%d_name", i);
        nvs_put_string(nvs_hdl, key, settings_.counters[i].name);

        snprintf(key, sizeof(key), "c%d_en", i);
        nvs_put_bool(nvs_hdl, key, settings_.counters[i].enabled);

        snprintf(key, sizeof(key), "c%d_color", i);
        nvs_put_string(nvs_hdl, key, settings_.counters[i].color);

        snprintf(key, sizeof(key), "c%d_db", i);
        nvs_put_u8(nvs_hdl, key, settings_.counters[i].digits_before);
        snprintf(key, sizeof(key), "c%d_da", i);
        nvs_put_u8(nvs_hdl, key, settings_.counters[i].digits_after);
    }

    for (uint8_t i = 0; i < MAX_SENSOR_BINDINGS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "sb%d_id", i);
        nvs_put_string(nvs_hdl, key, settings_.sensor_bindings[i].sensor_id);
        snprintf(key, sizeof(key), "sb%d_ci", i);
        nvs_put_i8(nvs_hdl, key, settings_.sensor_bindings[i].counter_index);
    }
}

void Config::saveCounters() {
    if (nvs_hdl == 0) return;
    save_count_++;
    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        char key[16];
        snprintf(key, sizeof(key), "c%d_val", i);
        nvs_put_float(nvs_hdl, key, settings_.counters[i].current_value);
        snprintf(key, sizeof(key), "c%d_imp", i);
        nvs_put_u32(nvs_hdl, key, settings_.counters[i].impulse_count);
    }
}

void Config::saveCounter(uint8_t index) {
    if (nvs_hdl == 0 || index >= MAX_COUNTERS) return;
    save_count_++;
    char key[16];
    snprintf(key, sizeof(key), "c%d_val", index);
    nvs_put_float(nvs_hdl, key, settings_.counters[index].current_value);
    snprintf(key, sizeof(key), "c%d_imp", index);
    nvs_put_u32(nvs_hdl, key, settings_.counters[index].impulse_count);
}

void Config::setDefaults() {
    memset(&settings_, 0, sizeof(settings_));
    settings_.ap_mode = true;
    settings_.configured = false;
    strncpy(settings_.hostname, "waterius-c3", HOSTNAME_LEN - 1);
    strncpy(settings_.login, "admin", LOGIN_LEN - 1);
    settings_.password_hash[0] = '\0';

    const uint8_t default_pins[] = {0, 1, 3, 5, 6, 7};
    const float default_weights[] = {10.0f, 10.0f, 1600.0f, 1.0f, 1.0f, 10.0f};
    const char* default_names[] = {"Холодная вода", "Горячая вода", "Электричество", "Газ", "Тепло", "Вода 2"};
    const CounterType default_types[] = {COUNTER_WATER, COUNTER_WATER, COUNTER_ELECTRO, COUNTER_GAS, COUNTER_HEAT, COUNTER_WATER};
    const char* default_colors[] = {"#4a90d9", "#d9534f", "#5cb85c", "#f0ad4e", "#5bc0de", "#9b59b6"};

    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        settings_.counters[i].gpio_pin = default_pins[i];
        settings_.counters[i].type = default_types[i];
        settings_.counters[i].impulse_weight = default_weights[i];
        settings_.counters[i].current_value = 0.0f;
        settings_.counters[i].impulse_count = 0;
        strncpy(settings_.counters[i].name, default_names[i], COUNTER_NAME_LEN - 1);
        settings_.counters[i].enabled = (i < 2);  // Only cold and hot water enabled by default
        strncpy(settings_.counters[i].color, default_colors[i], 7);
        settings_.counters[i].digits_before = 6;
        settings_.counters[i].digits_after = 3;
    }

    settings_.onewire_gpio = 10;
    settings_.history_interval_sec = 300;

    strncpy(settings_.ntp_server, "pool.ntp.org", NTP_SERVER_LEN - 1);
    settings_.ntp_interval_sec = 60;
    settings_.ntp_offset_sec = 0;

    for (uint8_t i = 0; i < MAX_SENSOR_BINDINGS; i++) {
        settings_.sensor_bindings[i].sensor_id[0] = '\0';
        settings_.sensor_bindings[i].counter_index = -1;
    }
}

void Config::updateCounter(uint8_t index, float value, uint32_t impulses) {
    if (index >= MAX_COUNTERS) return;
    
    // Check for overflow - reset to 0 if max value exceeded
    uint8_t db = settings_.counters[index].digits_before;
    uint8_t da = settings_.counters[index].digits_after;
    float max_val = 1.0f;
    for (uint8_t i = 0; i < db; i++) max_val *= 10.0f;
    max_val -= (1.0f / powf(10.0f, da));  // e.g., 999.999 for 3.3
    
    if (value >= max_val) {
        value = 0.0f;
    }
    
    settings_.counters[index].current_value = value;
    settings_.counters[index].impulse_count = impulses;

    // Record history with minimum interval to avoid blocking loop
    uint32_t now = millis();
    if (now - last_history_ms_ >= HISTORY_INTERVAL_MS) {
        history.addRecord();
        last_history_ms_ = now;
    }

    // Persist immediately after each counted impulse — no data loss on power cut
    saveCounter(index);
}

void Config::reset() {
    // Clear NVS
    nvs_close(nvs_hdl);
    nvs_flash_deinit();
    nvs_flash_erase();
    nvs_flash_init();
    nvs_open("waterius", NVS_READWRITE, &nvs_hdl);
    
    // Clear LittleFS (history files)
    history.clear();
    
    setDefaults();
    save();
}
