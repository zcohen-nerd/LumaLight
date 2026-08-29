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
 *   - veryLongPress() : Hold for TOUCH_VERY_LONG_MS (default 5s, clears WiFi creds)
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
     * Check if a very long press was detected (~5 seconds).
     * Used to trigger the WiFi credential clear.
     * @return true once per very-long-press event (clears after read)
     */
    bool veryLongPress();

}
