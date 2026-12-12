/**
 * =============================================================================
 * LumaLight OTA Update Module
 * =============================================================================
 * 
 * Over-the-air firmware updates via ArduinoOTA.
 * 
 * Features:
 *   - Password-protected updates
 *   - LED feedback during update progress
 *   - Error handling with visual indicators
 * 
 * LED Feedback:
 *   - Blue: Update starting
 *   - Cyan (increasing): Progress indicator
 *   - Green flash: Success
 *   - Red for a few seconds: Error (not shown for a wrong password)
 * 
 * =============================================================================
 */

#include "ota.h"
#include "config.h"
#include "device_config.h"
#include <ArduinoOTA.h>
#include <WiFi.h>
#include "leds.h"

namespace OTA {

    static bool initialized = false;
    static bool updateInProgress = false;
    static bool errorShowing = false;
    static unsigned long errorTime = 0;

    void init() {
        if (initialized) return;

        // Never run OTA without a password: no password provisioned (portal
        // or secrets.h fallback) means OTA stays off entirely.
        if (!DeviceConfig::hasOtaPassword()) {
            Serial.println("[OTA] Disabled: no OTA password configured (set one via the setup portal)");
            return;
        }
        initialized = true;

        Serial.println("[OTA] Initializing...");
        Serial.printf("[OTA] Hostname: %s\n", DeviceConfig::deviceName());

        // Set hostname and password (provisioned via portal, or secrets.h fallback)
        ArduinoOTA.setHostname(DeviceConfig::deviceName());
        ArduinoOTA.setPassword(DeviceConfig::otaPassword());

        // ==================
        // OTA Event Handlers
        // ==================

        // Called when OTA update starts
        ArduinoOTA.onStart([]() {
            updateInProgress = true;
            Serial.println("[OTA] Update started!");
            
            // Flash all LEDs blue to indicate OTA in progress
            Leds::setAll(0, 0, 255);
            Leds::update();
        });

        // Called when OTA update completes (device reboots immediately after)
        ArduinoOTA.onEnd([]() {
            updateInProgress = false;
            Serial.println("[OTA] Update completed!");

            // Solid green to signal success; the imminent reboot clears it.
            Leds::setAll(0, 255, 0);
            Leds::update();
        });

        // Called periodically during update to show progress
        ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
            // Callback fires per chunk, many times per percent; remember the
            // last percent reported so each 10% step is logged exactly once.
            static uint8_t lastReported = 255;
            uint8_t percent = (progress * 100) / total;

            // Map progress to brightness for visual feedback
            uint8_t brightness = (percent * 255) / 100;

            // Show progress as cyan color intensity
            Leds::setAll(0, brightness, 255);
            Leds::update();

            if (percent % 10 == 0 && percent != lastReported) {
                lastReported = percent;
                Serial.printf("[OTA] Progress: %u%%\n", percent);
            }
        });

        // Called if an error occurs during OTA
        ArduinoOTA.onError([](ota_error_t error) {
            updateInProgress = false;
            Serial.printf("[OTA] Error: ");

            // A wrong password never started an update, and anyone on the
            // network can send one, so don't disturb the lamp for it.
            if (error == OTA_AUTH_ERROR) {
                Serial.println("Auth Failed");
                return;
            }

            // Solid red to signal failure (non-blocking: no delay in callback).
            // main.cpp restores the color once isShowingError() ends.
            Leds::setAll(255, 0, 0);
            Leds::update();
            errorShowing = true;
            errorTime = millis();

            if (error == OTA_BEGIN_ERROR) {
                Serial.println("Begin Failed");
            } else if (error == OTA_CONNECT_ERROR) {
                Serial.println("Connect Failed");
            } else if (error == OTA_RECEIVE_ERROR) {
                Serial.println("Receive Failed");
            } else if (error == OTA_END_ERROR) {
                Serial.println("End Failed");
            }
        });

        ArduinoOTA.begin();
        Serial.println("[OTA] Ready for updates");
    }

    void loop() {
        if (!initialized) return;

        // ArduinoOTA handles its own timing internally
        // This must be called frequently (every loop iteration ideally)
        ArduinoOTA.handle();
    }

    bool isUpdateInProgress() {
        return updateInProgress;
    }

    bool isShowingError() {
        if (errorShowing && millis() - errorTime >= OTA_ERROR_SHOW_MS) {
            errorShowing = false;
        }
        return errorShowing;
    }
}

