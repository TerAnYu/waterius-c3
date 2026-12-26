#ifndef LED_H
#define LED_H

#include <Arduino.h>

#define LED_PIN 8  // ESP32-C3 built-in LED on GPIO8

// AP mode pattern: 250 ms on / 500 ms off
#define LED_AP_ON_MS 250
#define LED_AP_OFF_MS 500

// STA connected heartbeat: 500 ms on / 500 ms off
#define LED_STA_TOGGLE_MS 500

// AP-switch confirmation: 1 blink per second, 2 blinks total
#define LED_CONFIRM_HALF_MS 500
#define LED_CONFIRM_BLINKS 2

class LedController {
public:
    LedController();
    void begin();
    void update();

    void setWifiConnected(bool connected);
    void setAPMode(bool ap);
    void notifyClientConnected();

    // While BOOT button is held, normal patterns are suppressed
    // (only button-related blinking is shown)
    void setButtonHold(bool active);

    // Confirmation sequence before switching to AP mode
    void startConfirmBlink();
    void cancelConfirmBlink();
    bool confirmBlinkDone() const { return confirm_done_; }

private:
    bool wifi_connected_;
    bool ap_mode_;
    bool led_state_;
    uint32_t last_toggle_ms_;
    uint32_t client_flash_end_ms_;
    bool client_flash_active_;
    bool button_hold_;

    bool confirm_active_;
    bool confirm_done_;
    uint32_t confirm_start_ms_;
    uint32_t confirm_last_toggle_ms_;
};

extern LedController led;

#endif
