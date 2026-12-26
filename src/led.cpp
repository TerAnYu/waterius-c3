#include "led.h"

LedController led;

LedController::LedController()
    : wifi_connected_(false), ap_mode_(false), led_state_(false),
      last_toggle_ms_(0), client_flash_end_ms_(0), client_flash_active_(false),
      button_hold_(false),
      confirm_active_(false), confirm_done_(false),
      confirm_start_ms_(0), confirm_last_toggle_ms_(0) {}

void LedController::begin() {
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);
}

void LedController::setWifiConnected(bool connected) {
    wifi_connected_ = connected;
}

void LedController::setAPMode(bool ap) {
    if (ap_mode_ != ap) {
        ap_mode_ = ap;
        last_toggle_ms_ = millis();
    }
}

void LedController::notifyClientConnected() {
    client_flash_active_ = true;
    client_flash_end_ms_ = millis() + 500;  // 0.5 second flash
    led_state_ = true;
    digitalWrite(LED_PIN, HIGH);
}

void LedController::setButtonHold(bool active) {
    button_hold_ = active;
    if (active) {
        // Immediately interrupt the current pattern
        confirm_active_ = false;
        led_state_ = false;
        digitalWrite(LED_PIN, LOW);
        last_toggle_ms_ = millis();
    }
}

void LedController::startConfirmBlink() {
    uint32_t now = millis();
    confirm_active_ = true;
    confirm_done_ = false;
    confirm_start_ms_ = now;
    confirm_last_toggle_ms_ = now;
    led_state_ = true;
    digitalWrite(LED_PIN, HIGH);
}

void LedController::cancelConfirmBlink() {
    confirm_active_ = false;
    confirm_done_ = false;
    led_state_ = false;
    digitalWrite(LED_PIN, LOW);
    last_toggle_ms_ = millis();
}

void LedController::update() {
    uint32_t now = millis();

    // Client flash has top priority
    if (client_flash_active_) {
        if (now >= client_flash_end_ms_) {
            client_flash_active_ = false;
            led_state_ = false;
            digitalWrite(LED_PIN, LOW);
            last_toggle_ms_ = now;
        }
        return;
    }

    // Confirmation sequence: 1 blink per second, done after 2 blinks
    if (confirm_active_) {
        uint32_t elapsed = now - confirm_start_ms_;
        if (elapsed >= (uint32_t)LED_CONFIRM_BLINKS * LED_CONFIRM_HALF_MS * 2) {
            confirm_active_ = false;
            confirm_done_ = true;
            led_state_ = false;
            digitalWrite(LED_PIN, LOW);
            last_toggle_ms_ = now;
            return;
        }
        if (now - confirm_last_toggle_ms_ >= LED_CONFIRM_HALF_MS) {
            confirm_last_toggle_ms_ = now;
            led_state_ = !led_state_;
            digitalWrite(LED_PIN, led_state_ ? HIGH : LOW);
        }
        return;
    }

    // Button held: suppress normal patterns (LED off unless confirm is blinking)
    if (button_hold_) {
        return;
    }

    // AP mode: 250 ms on / 500 ms off
    if (ap_mode_) {
        uint32_t interval = led_state_ ? LED_AP_ON_MS : LED_AP_OFF_MS;
        if (now - last_toggle_ms_ >= interval) {
            led_state_ = !led_state_;
            digitalWrite(LED_PIN, led_state_ ? HIGH : LOW);
            last_toggle_ms_ = now;
        }
        return;
    }

    // STA heartbeat: 0.5s on, 0.5s off
    if (wifi_connected_) {
        if (now - last_toggle_ms_ >= LED_STA_TOGGLE_MS) {
            led_state_ = !led_state_;
            digitalWrite(LED_PIN, led_state_ ? HIGH : LOW);
            last_toggle_ms_ = now;
        }
    } else {
        // WiFi not connected: LED off
        if (led_state_) {
            led_state_ = false;
            digitalWrite(LED_PIN, LOW);
        }
    }
}
