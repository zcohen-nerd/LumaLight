/**
 * =============================================================================
 * LumaLight Touch Sensor Module
 * =============================================================================
 * 
 * Capacitive touch gesture detection for GPIO27.
 * 
 * Gestures detected:
 *   - singleTap()     : Quick touch (< TOUCH_TAP_MAX_MS, default 500ms)
 *   - doubleTap()     : Two quick taps within TOUCH_DOUBLE_WINDOW_MS
 *   - veryLongPress() : Hold for TOUCH_VERY_LONG_MS (default 5s), then let go
 *                       before TOUCH_STUCK_RESET_MS (default 8s)
 * 
 * Usage:
 *   Touch::init();      // Call once in setup()
 *   Touch::update();    // Call every loop iteration
 *   if (Touch::singleTap()) { ... }
 * 
 * =============================================================================
 */

#pragma once
#include <Arduino.h>

namespace Touch {

    /**
     * Initialize touch sensor and establish baseline.
     * Call once in setup().
     */
    void init();
    
    /**
     * Update touch state machine.
     * Call every loop iteration. Non-blocking.
     */
    void update();
    
    /**
     * Check if a single tap was detected.
     * @return true once per tap event (clears after read)
     */
    bool singleTap();
    
    /**
     * Check if a double tap was detected.
     * @return true once per double-tap event (clears after read)
     */
    bool doubleTap();

    /**
     * Check if a very long press (~5 seconds) was completed by letting go.
     * Used to trigger the WiFi credential clear.
     * @return true once per very-long-press event (clears after read)
     */
    bool veryLongPress();

    /**
     * Check if the pad has been held long enough that letting go now
     * completes a very long press. Used to show the "release now" cue.
     */
    bool veryLongPressArmed();

    /**
     * Check if the pad was touched in the last `ms` milliseconds.
     * Proves someone is physically at the lamp.
     */
    bool touchedWithin(unsigned long ms);

}
