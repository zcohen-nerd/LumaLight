#pragma once
#include <Arduino.h>
#include "config.h"

namespace Leds {

    // =====================================================
    // LED Configuration (single source of truth: config.h)
    // =====================================================
    static const uint16_t NUM_LEDS = LED_COUNT;

    // LED index mapping for 3-ring layout
    static const uint16_t OUTER_START = LED_OUTER_START;
    static const uint16_t OUTER_COUNT = LED_OUTER_COUNT;

    static const uint16_t MID_START = LED_MID_START;
    static const uint16_t MID_COUNT = LED_MID_COUNT;

    static const uint16_t INNER_START = LED_INNER_START;
    static const uint16_t INNER_COUNT = LED_INNER_COUNT;

    // =====================================================
    // Animation Priority System
    // =====================================================
    // Higher values = higher priority (takes precedence)
    enum AnimationPriority {
        PRIORITY_NONE = 0,    // No animation running
        PRIORITY_SYNC = 2,    // Color sync from paired lamp
        PRIORITY_SYSTEM = 3   // System: OTA, offline indicator, errors
    };

    // =====================================================
    // Core LED Control
    // =====================================================
    void init();
    void setAll(uint8_t r, uint8_t g, uint8_t b);
    void setRing(uint8_t ring, uint8_t r, uint8_t g, uint8_t b);
    void update();
    void setBrightness(uint8_t level);

    // =====================================================
    // Message Arrival Animation
    // =====================================================
    // Flash + wipe animation when color received from paired lamp
    void playArrivalAnimation(uint8_t r, uint8_t g, uint8_t b);
    void cancelArrivalAnimation();  // Call before showing a newer color
    bool isArrivalAnimationActive();
    void updateArrivalAnimation();  // Call from main loop if not using updateAnimations()

    // =====================================================
    // Offline Indicator
    // =====================================================
    // Subtle red pulse on inner ring when WiFi or the MQTT broker is unreachable.
    // Stopping it leaves the ring as is; the caller repaints the color.
    void startOfflineIndicator();
    void stopOfflineIndicator();
    bool isOfflineIndicatorActive();
    void updateOfflineIndicator();  // Call from main loop if not using updateAnimations()

    // =====================================================
    // Master Animation Loop
    // =====================================================
    // Call this once per loop iteration to update all active animations.
    // Handles the priority system automatically.
    void updateAnimations();
}
