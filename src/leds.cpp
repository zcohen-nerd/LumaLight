#include "leds.h"
#include "config.h"
#include <Adafruit_NeoPixel.h>
#include <cmath>

namespace Leds {

    // Use Adafruit_NeoPixel - the exact library that works in user's test
    // LED_PIN is defined in config.h (GPIO5)
    Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

    // Default brightness; can be raised/lowered by gestures or status cues.
    static uint8_t globalBrightness = 180;

    // Store base colors for brightness reapplication
    static uint8_t baseR[NUM_LEDS];
    static uint8_t baseG[NUM_LEDS];
    static uint8_t baseB[NUM_LEDS];

    // =====================================================
    // Animation Priority System
    // =====================================================
    // Higher priority = takes precedence
    // PRIORITY_NONE = 0 (no animation running)
    // PRIORITY_SYNC = 2 (color sync from paired lamp)
    // PRIORITY_SYSTEM = 3 (OTA, offline indicator, errors)
    static AnimationPriority currentPriority = PRIORITY_NONE;

    // =====================================================
    // Message Arrival Animation State
    // =====================================================
    static bool arrivalAnimActive = false;
    static unsigned long arrivalAnimStart = 0;
    static uint8_t arrivalTargetR = 0;
    static uint8_t arrivalTargetG = 0;
    static uint8_t arrivalTargetB = 0;
    static uint8_t arrivalPhase = 0; // 0=flash, 1=wipe, 2=done

    // =====================================================
    // Offline Indicator State
    // =====================================================
    static bool offlineIndicatorActive = false;
    static unsigned long offlineIndicatorStart = 0;

    static void applyBrightness() {
        for (uint16_t i = 0; i < NUM_LEDS; i++) {
            uint8_t r = (baseR[i] * globalBrightness) / 255;
            uint8_t g = (baseG[i] * globalBrightness) / 255;
            uint8_t b = (baseB[i] * globalBrightness) / 255;
            strip.setPixelColor(i, strip.Color(r, g, b));
        }
    }

    void init() {
        strip.begin();
        strip.setBrightness(255); // We handle brightness manually
        for (uint16_t i = 0; i < NUM_LEDS; i++) {
            baseR[i] = 0;
            baseG[i] = 0;
            baseB[i] = 0;
        }
        strip.clear();
        strip.show();
    }

    void setAll(uint8_t r, uint8_t g, uint8_t b) {
        for (uint16_t i = 0; i < NUM_LEDS; i++) {
            baseR[i] = r;
            baseG[i] = g;
            baseB[i] = b;
        }
        applyBrightness();
    }

    void setRing(uint8_t ring, uint8_t r, uint8_t g, uint8_t b) {
        uint16_t start = 0;
        uint16_t count = 0;

        switch (ring) {
            case 0: start = OUTER_START; count = OUTER_COUNT; break;
            case 1: start = MID_START; count = MID_COUNT; break;
            case 2: start = INNER_START; count = INNER_COUNT; break;
            default:
                Serial.printf("ERROR: Invalid ring index %d\n", ring);
                return;
        }

        for (uint16_t i = start; i < start + count; i++) {
            baseR[i] = r;
            baseG[i] = g;
            baseB[i] = b;
            uint8_t sr = (r * globalBrightness) / 255;
            uint8_t sg = (g * globalBrightness) / 255;
            uint8_t sb = (b * globalBrightness) / 255;
            strip.setPixelColor(i, strip.Color(sr, sg, sb));
        }
    }

    void setBrightness(uint8_t level) {
        globalBrightness = level;
        applyBrightness();
    }

    void update() {
        strip.show();
    }

    // =====================================================
    // Message Arrival Animation
    // =====================================================

    void playArrivalAnimation(uint8_t r, uint8_t g, uint8_t b) {
        // Store the target color to transition to after animation
        arrivalTargetR = r;
        arrivalTargetG = g;
        arrivalTargetB = b;

        // Stop any ongoing system animation
        stopOfflineIndicator();

        arrivalAnimActive = true;
        arrivalAnimStart = millis();
        arrivalPhase = 0;
        currentPriority = PRIORITY_SYNC;

        Serial.printf("[LED] Arrival animation started for color (%d,%d,%d)\n", r, g, b);
    }

    void cancelArrivalAnimation() {
        arrivalAnimActive = false;
        if (currentPriority == PRIORITY_SYNC) {
            currentPriority = PRIORITY_NONE;
        }
    }

    bool isArrivalAnimationActive() {
        return arrivalAnimActive;
    }

    void updateArrivalAnimation() {
        if (!arrivalAnimActive) return;

        unsigned long elapsed = millis() - arrivalAnimStart;

        // Phase 0: Quick flash white (0-100ms)
        if (arrivalPhase == 0) {
            if (elapsed < 100) {
                // Flash white with brightness pulse
                float flashIntensity = sin((float)elapsed / 100.0f * M_PI);
                uint8_t brightness = (uint8_t)(128 + 127 * flashIntensity);
                setAll(brightness, brightness, brightness);
                update();
            } else {
                arrivalPhase = 1;
                arrivalAnimStart = millis(); // Reset timer for next phase
            }
            return;
        }

        // Phase 1: Ring wipe from outer to inner (100-400ms)
        if (arrivalPhase == 1) {
            const uint16_t wipeTime = 300;

            if (elapsed < wipeTime) {
                float progress = (float)elapsed / (float)wipeTime;

                // Wipe from outer ring inward
                if (progress < 0.33f) {
                    // Outer ring fills
                    float ringProgress = progress / 0.33f;
                    uint16_t ledsToLight = (uint16_t)(OUTER_COUNT * ringProgress);
                    setAll(0, 0, 0);
                    for (uint16_t i = 0; i < ledsToLight; i++) {
                        baseR[OUTER_START + i] = arrivalTargetR;
                        baseG[OUTER_START + i] = arrivalTargetG;
                        baseB[OUTER_START + i] = arrivalTargetB;
                    }
                } else if (progress < 0.66f) {
                    // Outer done, mid ring fills
                    float ringProgress = (progress - 0.33f) / 0.33f;
                    uint16_t ledsToLight = (uint16_t)(MID_COUNT * ringProgress);
                    setRing(0, arrivalTargetR, arrivalTargetG, arrivalTargetB);
                    for (uint16_t i = 0; i < ledsToLight; i++) {
                        baseR[MID_START + i] = arrivalTargetR;
                        baseG[MID_START + i] = arrivalTargetG;
                        baseB[MID_START + i] = arrivalTargetB;
                    }
                } else {
                    // Outer & mid done, inner ring fills
                    float ringProgress = (progress - 0.66f) / 0.34f;
                    uint16_t ledsToLight = (uint16_t)(INNER_COUNT * ringProgress);
                    setRing(0, arrivalTargetR, arrivalTargetG, arrivalTargetB);
                    setRing(1, arrivalTargetR, arrivalTargetG, arrivalTargetB);
                    for (uint16_t i = 0; i < ledsToLight; i++) {
                        baseR[INNER_START + i] = arrivalTargetR;
                        baseG[INNER_START + i] = arrivalTargetG;
                        baseB[INNER_START + i] = arrivalTargetB;
                    }
                }
                applyBrightness();
                update();
            } else {
                // Animation complete - set final solid color
                setAll(arrivalTargetR, arrivalTargetG, arrivalTargetB);
                update();
                arrivalAnimActive = false;
                currentPriority = PRIORITY_NONE;
                Serial.println("[LED] Arrival animation complete");
            }
            return;
        }
    }

    // =====================================================
    // Offline Indicator Animation
    // =====================================================

    void startOfflineIndicator() {
        if (offlineIndicatorActive) return;

        offlineIndicatorActive = true;
        offlineIndicatorStart = millis();
        currentPriority = PRIORITY_SYSTEM;

        Serial.println("[LED] Offline indicator started");
    }

    void stopOfflineIndicator() {
        if (offlineIndicatorActive) {
            offlineIndicatorActive = false;
            if (currentPriority == PRIORITY_SYSTEM) {
                currentPriority = PRIORITY_NONE;
            }
            Serial.println("[LED] Offline indicator stopped");
        }
    }

    bool isOfflineIndicatorActive() {
        return offlineIndicatorActive;
    }

    void updateOfflineIndicator() {
        if (!offlineIndicatorActive) return;

        unsigned long elapsed = millis() - offlineIndicatorStart;

        // Slow red pulse - 4 second cycle
        // Pulse only the inner ring to be subtle
        const unsigned long cycleDuration = 4000;
        float phase = (float)(elapsed % cycleDuration) / (float)cycleDuration;

        // Sine wave from 0 to 1 and back
        float intensity = (sin(phase * 2.0f * M_PI - M_PI/2.0f) + 1.0f) / 2.0f;

        // Dim red pulse (max brightness 80 to be subtle)
        uint8_t redValue = (uint8_t)(20 + 60 * intensity);

        // Only pulse inner ring, leave others as they were
        setRing(2, redValue, 0, 0);
        update();
    }

    // =====================================================
    // Master Animation Update (call from main loop)
    // =====================================================

    void updateAnimations() {
        // Higher priority animations are checked first.
        if (offlineIndicatorActive && currentPriority == PRIORITY_SYSTEM) {
            updateOfflineIndicator();
            return;
        }

        if (arrivalAnimActive) {
            updateArrivalAnimation();
            return;
        }
    }
}
