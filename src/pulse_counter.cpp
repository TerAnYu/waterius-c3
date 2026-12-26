#include "pulse_counter.h"

uint32_t PulseCounterManager::impulse_counts_[MAX_COUNTERS] = {0, 0, 0, 0, 0, 0};
bool PulseCounterManager::last_raw_[MAX_COUNTERS] = {false, false, false, false, false, false};
bool PulseCounterManager::stable_closed_[MAX_COUNTERS] = {false, false, false, false, false, false};
uint32_t PulseCounterManager::last_change_ms_[MAX_COUNTERS] = {0, 0, 0, 0, 0, 0};
bool PulseCounterManager::pins_initialized_[MAX_COUNTERS] = {false, false, false, false, false, false};

PulseCounterManager pulseCounters;

PulseCounterManager::PulseCounterManager() {}

void PulseCounterManager::begin() {
    Settings& s = config.get();

    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        if (!s.counters[i].enabled) continue;

        uint8_t pin = s.counters[i].gpio_pin;
        pinMode(pin, INPUT_PULLUP);

        impulse_counts_[i] = s.counters[i].impulse_count;

        // Seed debounce state from the current pin level
        last_raw_[i] = (digitalRead(pin) == LOW);
        stable_closed_[i] = last_raw_[i];
        last_change_ms_[i] = millis();

        pins_initialized_[i] = true;
    }
}

void PulseCounterManager::update() {
    Settings& s = config.get();
    uint32_t now = millis();

    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        if (!s.counters[i].enabled) continue;

        // Polled debounce: count ONLY stable closures (HIGH->LOW).
        // Release (LOW->HIGH) updates the state but never increments,
        // so bounce on either edge cannot produce double counts.
        // Asymmetric thresholds: closure needs DEBOUNCE_CLOSE_MS of stability,
        // release only DEBOUNCE_OPEN_MS — so after a stalled closure (flow
        // stopped with reed closed) even a brief release re-arms counting.
        if (pins_initialized_[i]) {
            bool raw = (digitalRead(s.counters[i].gpio_pin) == LOW);
            if (raw != last_raw_[i]) {
                last_raw_[i] = raw;
                last_change_ms_[i] = now;
            } else if (raw != stable_closed_[i]) {
                uint32_t need = raw ? DEBOUNCE_CLOSE_MS : DEBOUNCE_OPEN_MS;
                if ((now - last_change_ms_[i]) >= need) {
                    stable_closed_[i] = raw;
                    if (raw) {
                        impulse_counts_[i]++;  // closure counted once
                    }
                }
            }
        }

        uint32_t current_impulses = impulse_counts_[i];
        if (current_impulses != s.counters[i].impulse_count) {
            float value = s.counters[i].current_value;
            float weight = s.counters[i].impulse_weight;

            if (s.counters[i].type == COUNTER_ELECTRO) {
                value = (float)current_impulses / weight;
            } else {
                uint32_t delta = current_impulses - s.counters[i].impulse_count;
                value += (float)delta * weight / 1000.0f;
            }

            config.updateCounter(i, value, current_impulses);
        }
    }
}

void PulseCounterManager::stop() {
    for (uint8_t i = 0; i < MAX_COUNTERS; i++) {
        pins_initialized_[i] = false;
    }
}

uint32_t PulseCounterManager::getImpulses(uint8_t channel) const {
    if (channel >= MAX_COUNTERS) return 0;
    return impulse_counts_[channel];
}

float PulseCounterManager::getDisplayValue(uint8_t channel) const {
    return config.get().counters[channel].current_value;
}
