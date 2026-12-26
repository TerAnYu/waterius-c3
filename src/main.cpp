#include <Arduino.h>
#include "config.h"
#include "pulse_counter.h"
#include "ds18b20.h"
#include "wifi_manager.h"
#include "auth.h"
#include "ota_server.h"
#include "web_server.h"
#include "history.h"
#include "led.h"
#include "ntp_manager.h"

#define BOOT_BUTTON_PIN 9
#define BOOT_RESET_HOLD_MS 5000  // Hold for 5 seconds to factory reset

static uint32_t boot_press_ms_ = 0;
static bool boot_pressed_ = false;
static bool boot_handled_ = false;
static bool ap_confirm_pending_ = false;
static bool confirm_started_ = false;    // confirm blink started for current press
static bool confirm_cancelled_ = false;  // press cancelled a pending sequence — don't restart it

void factoryResetWithBlink() {
    // Blink LED 5 times to indicate factory reset, then erase all data
    pinMode(LED_BUILTIN, OUTPUT);
    for (int i = 0; i < 5; i++) {
        digitalWrite(LED_BUILTIN, HIGH);
        delay(100);
        digitalWrite(LED_BUILTIN, LOW);
        delay(100);
    }
    config.reset();
    ESP.restart();
}

void checkBootButton() {
    bool pressed = (digitalRead(BOOT_BUTTON_PIN) == LOW);

    if (pressed && !boot_pressed_) {
        // Button just pressed
        boot_pressed_ = true;
        boot_press_ms_ = millis();
        boot_handled_ = false;
        confirm_started_ = false;

        // Immediately interrupt whatever the LED is doing now —
        // only button-related blinking is shown while held
        led.setButtonHold(true);

        // Press during confirmation sequence cancels it
        if (ap_confirm_pending_) {
            led.cancelConfirmBlink();
            ap_confirm_pending_ = false;
            confirm_cancelled_ = true;
        } else {
            confirm_cancelled_ = false;
        }
    } else if (pressed && boot_pressed_ && !boot_handled_) {
        // Button still held
        uint32_t held = millis() - boot_press_ms_;

        // Long press - factory reset (cancel confirm, 5 blinks, then erase)
        if (held >= BOOT_RESET_HOLD_MS) {
            boot_handled_ = true;
            if (ap_confirm_pending_) {
                led.cancelConfirmBlink();
                ap_confirm_pending_ = false;
            }
            factoryResetWithBlink();
        } else if (!confirm_started_ && !confirm_cancelled_ && held >= 50) {
            // Debounced press: interrupt whatever the LED is doing now and
            // start the 1 Hz confirmation blink immediately (while still held).
            // AP switch happens after the 2nd blink, once the button is released
            // (holding >= 5 s takes the factory-reset path instead).
            confirm_started_ = true;
            led.startConfirmBlink();
            ap_confirm_pending_ = true;
        }
    } else if (!pressed && boot_pressed_) {
        // Button released — resume normal LED patterns
        boot_pressed_ = false;
        led.setButtonHold(false);
    }

    // Confirmation finished (2 blinks) and button released - switch to AP mode
    if (ap_confirm_pending_ && !pressed && led.confirmBlinkDone()) {
        ap_confirm_pending_ = false;
        wifiManager.startAP();
    }
}

void setup() {
    // Initialize BOOT button
    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
    
    config.begin();

    // Check if BOOT button is held during boot (for factory reset)
    uint32_t boot_start = millis();
    while (digitalRead(BOOT_BUTTON_PIN) == LOW) {
        if (millis() - boot_start >= BOOT_RESET_HOLD_MS) {
            factoryResetWithBlink();
        }
        delay(10);
    }

    // Start WiFi AP immediately for fast access
    wifiManager.begin();

    Settings& s = config.get();

    pulseCounters.begin();
    ds18b20.begin(10);  // OneWire always on GPIO 10
    auth.begin();
    history.begin();
    led.begin();
    ntpManager.begin(s.ntp_server, s.ntp_interval_sec, s.ntp_offset_sec);
    webServer.begin();
    otaServer.begin();
}

void loop() {
    checkBootButton();
    wifiManager.update();
    led.setWifiConnected(wifiManager.isConnected());
    led.setAPMode(wifiManager.isAPMode());
    pulseCounters.update();
    ds18b20.update();
    history.update();
    ntpManager.loop();
    webServer.loop();
    otaServer.loop();
    led.update();
    yield();
}
