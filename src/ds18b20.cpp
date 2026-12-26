#include "ds18b20.h"

DS18B20Manager ds18b20;

DS18B20Manager::DS18B20Manager()
    : one_wire_(nullptr), sensors_(nullptr), sensor_count_(0),
      last_scan_ms_(0), gpio_pin_(3), state_(IDLE), conversion_start_ms_(0) {
    for (uint8_t i = 0; i < MAX_DS18B20_SENSORS; i++) {
        readings_[i].id[0] = '\0';
        readings_[i].temperature = -127.0f;
        readings_[i].valid = false;
        readings_[i].last_read_ms = 0;
    }
}

void DS18B20Manager::begin(uint8_t gpio_pin) {
    gpio_pin_ = gpio_pin;
    pinMode(gpio_pin, INPUT_PULLUP);
    one_wire_ = new OneWire(gpio_pin);
    sensors_ = new DallasTemperature(one_wire_);
    sensors_->begin();
    sensors_->setResolution(12);
    sensors_->setWaitForConversion(false);
    scanSensors();
}

void DS18B20Manager::addressToHex(const DeviceAddress& addr, char* hex_str) const {
    for (uint8_t i = 0; i < 8; i++) {
        sprintf(hex_str + i * 2, "%02X", addr[i]);
    }
    hex_str[16] = '\0';
}

uint8_t DS18B20Manager::scanSensors() {
    if (!sensors_) return 0;

    sensor_count_ = 0;
    DeviceAddress addr;

    sensors_->begin();
    uint8_t found = sensors_->getDeviceCount();

    for (uint8_t i = 0; i < found && sensor_count_ < MAX_DS18B20_SENSORS; i++) {
        if (sensors_->getAddress(addr, i)) {
            char hex[SENSOR_ID_LEN];
            addressToHex(addr, hex);

            bool exists = false;
            for (uint8_t j = 0; j < sensor_count_; j++) {
                if (strcmp(readings_[j].id, hex) == 0) {
                    exists = true;
                    break;
                }
            }

            if (!exists) {
                strncpy(readings_[sensor_count_].id, hex, SENSOR_ID_LEN - 1);
                readings_[sensor_count_].id[SENSOR_ID_LEN - 1] = '\0';
                sensor_count_++;
            }
        }
    }

    return sensor_count_;
}

void DS18B20Manager::update() {
    if (!sensors_) return;
    uint32_t now = millis();

    switch (state_) {
    case IDLE:
        if (now - last_scan_ms_ >= SENSOR_READ_INTERVAL_MS) {
            sensors_->requestTemperatures();
            conversion_start_ms_ = now;
            state_ = WAIT_CONVERSION;
        }
        break;

    case WAIT_CONVERSION:
        if (now - conversion_start_ms_ >= 750) {
            state_ = READ_RESULTS;
        }
        break;

    case READ_RESULTS: {
        DeviceAddress addr;
        uint8_t device_count = sensors_->getDeviceCount();

        for (uint8_t i = 0; i < device_count; i++) {
            if (!sensors_->getAddress(addr, i)) continue;

            char hex[SENSOR_ID_LEN];
            addressToHex(addr, hex);

            float temp = sensors_->getTempCByIndex(i);
            if (temp == DEVICE_DISCONNECTED_C) continue;

            // One decimal place (DS18B20 raw resolution is 0.0625):
            // 27.5625 -> 27.6 in API, history and web
            temp = roundf(temp * 10.0f) / 10.0f;

            for (uint8_t j = 0; j < sensor_count_; j++) {
                if (strcmp(readings_[j].id, hex) == 0) {
                    readings_[j].temperature = temp;
                    readings_[j].valid = true;
                    readings_[j].last_read_ms = now;
                    break;
                }
            }
        }

        last_scan_ms_ = now;
        state_ = IDLE;
        break;
    }
    }
}

const SensorReading& DS18B20Manager::getSensor(uint8_t index) const {
    static SensorReading empty = {"", -127.0f, false, 0};
    if (index >= sensor_count_) return empty;
    return readings_[index];
}

float DS18B20Manager::getTemperatureForCounter(uint8_t counter_index) const {
    const Settings& s = config.get();
    for (uint8_t i = 0; i < MAX_SENSOR_BINDINGS; i++) {
        if (s.sensor_bindings[i].counter_index == (int8_t)counter_index) {
            for (uint8_t j = 0; j < sensor_count_; j++) {
                if (strcmp(readings_[j].id, s.sensor_bindings[i].sensor_id) == 0) {
                    if (readings_[j].valid) {
                        return readings_[j].temperature;
                    }
                }
            }
        }
    }
    return -127.0f;
}

bool DS18B20Manager::hasTemperatureForCounter(uint8_t counter_index) const {
    return getTemperatureForCounter(counter_index) > -100.0f;
}
