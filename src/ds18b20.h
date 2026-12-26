#ifndef DS18B20_H
#define DS18B20_H

#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include "config.h"

#define MAX_DS18B20_SENSORS 8
#define SENSOR_READ_INTERVAL_MS 5000

struct SensorReading {
    char id[SENSOR_ID_LEN];
    float temperature;
    bool valid;
    uint32_t last_read_ms;
};

class DS18B20Manager {
public:
    DS18B20Manager();
    void begin(uint8_t gpio_pin);
    void update();

    uint8_t scanSensors();
    uint8_t getSensorCount() const { return sensor_count_; }
    const SensorReading& getSensor(uint8_t index) const;

    float getTemperatureForCounter(uint8_t counter_index) const;
    bool hasTemperatureForCounter(uint8_t counter_index) const;

    void addressToHex(const DeviceAddress& addr, char* hex_str) const;

private:
    OneWire* one_wire_;
    DallasTemperature* sensors_;
    SensorReading readings_[MAX_DS18B20_SENSORS];
    uint8_t sensor_count_;
    uint32_t last_scan_ms_;
    uint8_t gpio_pin_;

    // Non-blocking two-phase read
    enum State : uint8_t { IDLE, WAIT_CONVERSION, READ_RESULTS };
    State state_;
    uint32_t conversion_start_ms_;
};

extern DS18B20Manager ds18b20;

#endif
