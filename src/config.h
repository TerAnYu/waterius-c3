#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>
#include <stdint.h>

#define MAX_COUNTERS 6
#define MAX_SENSOR_BINDINGS 8
#define MAX_SESSIONS 3
#define SSID_LEN 33
#define PASSWORD_LEN 65
#define HOSTNAME_LEN 32
#define LOGIN_LEN 32
#define SENSOR_ID_LEN 17
#define COUNTER_NAME_LEN 32
#define NTP_SERVER_LEN 64

enum CounterType : uint8_t {
    COUNTER_WATER = 0,
    COUNTER_ELECTRO = 1,
    COUNTER_GAS = 2,
    COUNTER_HEAT = 3,
    COUNTER_TEMP = 4
};

struct CounterConfig {
    uint8_t gpio_pin;
    CounterType type;
    float impulse_weight;      // liters per impulse (water) or impulses per kWh (electro)
    float current_value;       // current reading in display units
    uint32_t impulse_count;    // total impulses counted
    char name[COUNTER_NAME_LEN];
    bool enabled;
    char color[8];             // hex color like "#4a90d9"
    uint8_t digits_before;     // digits before decimal point (default 6)
    uint8_t digits_after;      // digits after decimal point (default 3)
};

struct SensorBinding {
    char sensor_id[SENSOR_ID_LEN];  // DS18B20 serial number as hex string
    int8_t counter_index;            // -1 = unbound
};

struct SessionInfo {
    char session_id[37];  // UUID string
    uint32_t created_at;
    bool active;
};

struct Settings {
    // WiFi
    char wifi_ssid[SSID_LEN];
    char wifi_password[PASSWORD_LEN];
    char hostname[HOSTNAME_LEN];

    // Auth
    char login[LOGIN_LEN];
    char password_hash[65];  // SHA-256 hex

    // Counters
    CounterConfig counters[MAX_COUNTERS];

    // DS18B20 bindings
    SensorBinding sensor_bindings[MAX_SENSOR_BINDINGS];
    uint8_t onewire_gpio;

    // History
    uint16_t history_interval_sec;  // seconds between history records

    // NTP
    char ntp_server[NTP_SERVER_LEN];
    uint16_t ntp_interval_sec;  // seconds between NTP syncs
    int32_t ntp_offset_sec;     // UTC offset in seconds (0=UTC, 25200=UTC+7)

    // Flags
    bool ap_mode;  // true = AP mode, false = STA mode
    bool configured;
};

class Config {
public:
    Config();
    void begin();
    void load();
    void save();
    void setDefaults();
    Settings& get() { return settings_; }

    void updateCounter(uint8_t index, float value, uint32_t impulses);
    void saveCounters();
    void saveCounter(uint8_t index);
    void reset();

    uint32_t getSaveCount() const { return save_count_; }

private:
    Settings settings_;
    uint32_t last_history_ms_;
    uint32_t save_count_;
    static const uint32_t HISTORY_INTERVAL_MS = 1000;     // Min 1s between history records
};

extern Config config;

#endif
