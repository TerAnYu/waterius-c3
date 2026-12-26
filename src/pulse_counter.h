#ifndef PULSE_COUNTER_H
#define PULSE_COUNTER_H

#include <Arduino.h>
#include "config.h"

// Asymmetric debounce for the polled state machine:
// - a CLOSURE must be stable this long to be counted (filters contact bounce)
#define DEBOUNCE_CLOSE_MS 50
// - a RELEASE must be stable this long to re-arm counting. Kept short so that
//   after a stalled closure (reed closed, flow stopped) even a brief release
//   (<50ms) re-arms the counter and the next closure is counted.
#define DEBOUNCE_OPEN_MS 20

class PulseCounterManager {
public:
    PulseCounterManager();
    void begin();
    void update();
    void stop();

    uint32_t getImpulses(uint8_t channel) const;
    float getDisplayValue(uint8_t channel) const;

private:
    // Polled debounce state (no interrupts — see update())
    static uint32_t impulse_counts_[MAX_COUNTERS];
    static bool last_raw_[MAX_COUNTERS];        // last sampled pin level (true = LOW/closed)
    static bool stable_closed_[MAX_COUNTERS];   // debounced state
    static uint32_t last_change_ms_[MAX_COUNTERS];
    static bool pins_initialized_[MAX_COUNTERS];
};

extern PulseCounterManager pulseCounters;

#endif
