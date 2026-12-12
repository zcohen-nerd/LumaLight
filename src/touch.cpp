/**
 * =============================================================================
 * LumaLight Touch Sensor Module
 * =============================================================================
 * 
 * Capacitive touch gesture detection with adaptive baseline tracking.
 *
 * Gestures (thresholds configurable in config.h):
 *   - Single tap: Quick touch < TOUCH_TAP_MAX_MS (default 500ms)
 *   - Double tap: Two taps within TOUCH_DOUBLE_WINDOW_MS (default 400ms)
 *   - Very long press: Hold for TOUCH_VERY_LONG_MS (default 5s), then let go
 *     before TOUCH_STUCK_RESET_MS (default 8s). Clears WiFi creds, so it only
 *     counts on release: a stuck or covered sensor never lets go in time.
 *
 * Features:
 *   - Adaptive baseline (rolling average of idle readings)
 *   - Hysteresis for clean touch/release detection
 *   - Stuck-state recovery (re-baselines after TOUCH_STUCK_RESET_MS)
 *   - Configurable thresholds via config.h
 * 
 * =============================================================================
 */

#include "touch.h"
#include "config.h"
#include <driver/touch_pad.h>

namespace Touch {

    // State machine
    enum GestureState { IDLE, TOUCHING };
    static GestureState state = IDLE;

    // Timing
    static unsigned long touchStartTime = 0;
    static unsigned long lastTapTime = 0;
    static unsigned long pendingSingleTime = 0;

    // Gesture flags (cleared after read)
    static bool single = false;
    static bool dbl = false;
    static bool veryLongp = false;
    static bool pendingSingle = false;

    // Very long press released, waiting to confirm the finger is really gone
    static bool pendingVeryLong = false;
    static unsigned long pendingVeryLongTime = 0;

    // Held long enough that letting go now triggers the very long press
    static bool veryLongArmed = false;

    static unsigned long lastUpdateTime = 0;

    // Most recent touch of any length, for touchedWithin()
    static bool everTouched = false;
    static unsigned long lastTouchTime = 0;

    // Adaptive baseline
    static uint16_t baseline = 0;

    // Rolling average baseline (10 seconds of samples when idle)
    // At ~100 samples/sec, 10 seconds = 1000 samples, but we'll use 100 for memory
    static const int BASELINE_WINDOW_SIZE = 100;  // Store 100 samples
    static const int BASELINE_SAMPLE_INTERVAL_MS = 100;  // Sample every 100ms = 10 sec window
    static uint16_t baselineWindow[100];  // Circular buffer
    static int baselineWindowIndex = 0;
    static int baselineWindowCount = 0;  // How many valid samples we have
    static unsigned long lastBaselineSample = 0;
    static const int UNCOVERED_SAMPLES = 5;  // 0.5s of high readings = pad uncovered
    static int uncoveredCount = 0;
    
    // Debug timing
    static unsigned long lastDebugPrint = 0;

    void init() {
        // Configure ESP32 touch peripheral for good sensitivity
        // Use moderate measurement cycles - max cycles caused too much noise
        touchSetCycles(0xFFFF, 0x1000);  // Original stable settings
        touch_pad_set_voltage(TOUCH_HVOLT_2V7, TOUCH_LVOLT_0V5, TOUCH_HVOLT_ATTEN_0V);
        
        // Give hardware MORE time to stabilize after config (was 50ms, now 500ms)
        delay(500);
        
        // Take multiple samples over longer period and average to get stable baseline
        uint32_t sum = 0;
        for (int i = 0; i < 20; i++) {
            sum += touchRead(TOUCH_PIN);
            delay(25);  // 500ms total sampling
        }
        baseline = sum / 20;
        Serial.printf("[TOUCH] Init baseline: %d\n", baseline);
        Serial.printf("[TOUCH] Thresholds - Tap: %dms, Double: %dms, VeryLong: %dms\n",
                      TOUCH_TAP_MAX_MS, TOUCH_DOUBLE_WINDOW_MS, TOUCH_VERY_LONG_MS);
    }

    void update() {
        int value = touchRead(TOUCH_PIN);

        unsigned long now = millis();

        // Debug output (configurable interval, 0 to disable)
        #if TOUCH_DEBUG_INTERVAL_MS > 0
        if (now - lastDebugPrint >= TOUCH_DEBUG_INTERVAL_MS) {
            lastDebugPrint = now;
            Serial.printf("[TOUCH] raw=%d, baseline=%d, state=%d\n",
                          value, baseline, state);
        }
        #endif

        if (baseline == 0) baseline = value;

        // If the main loop stalled mid-touch, the finger may have lifted and
        // returned unseen, so the measured duration means nothing. Drop it.
        if (state == TOUCHING && now - lastUpdateTime > TOUCH_MAX_GAP_MS) {
            Serial.println("[TOUCH] Sampling gap during touch, gesture discarded");
            state = IDLE;
            veryLongArmed = false;
        }
        lastUpdateTime = now;

        // Detect touch: value significantly below baseline
        bool touching = (value < (int)(baseline - TOUCH_MARGIN));
        // Release: require value to come back up by TOUCH_RELEASE_MARGIN counts
        // (adds hysteresis to prevent chatter around the threshold).
        bool released = (value >= (int)(baseline - TOUCH_MARGIN + TOUCH_RELEASE_MARGIN));

        // ADAPTIVE BASELINE: When idle (not touching), collect samples into rolling window
        // and update baseline to be the average of the last 10 seconds of idle readings.
        // This allows the sensor to adapt to atmospheric/environmental changes over time.
        if (state == IDLE && !touching) {
            // Only sample at intervals to spread samples across 10 seconds
            if (now - lastBaselineSample >= BASELINE_SAMPLE_INTERVAL_MS) {
                lastBaselineSample = now;

                // A reading well above baseline means the baseline was learned
                // with the pad covered (stuck recovery, hand on it at power-on).
                // Start over from the uncovered level; averaging up to it would
                // leave taps undetected for about 10 seconds.
                bool uncovered = value >= (int)(baseline + TOUCH_MARGIN - TOUCH_RELEASE_MARGIN);
                uncoveredCount = uncovered ? uncoveredCount + 1 : 0;
                if (uncoveredCount >= UNCOVERED_SAMPLES) {
                    Serial.printf("[TOUCH] Pad uncovered, baseline %d -> %d\n", baseline, value);
                    uncoveredCount = 0;
                    baselineWindowIndex = 0;
                    baselineWindowCount = 0;
                    baseline = value;
                }

                // Add current reading to circular buffer
                baselineWindow[baselineWindowIndex] = value;
                baselineWindowIndex = (baselineWindowIndex + 1) % BASELINE_WINDOW_SIZE;
                if (baselineWindowCount < BASELINE_WINDOW_SIZE) {
                    baselineWindowCount++;
                }
                
                // Calculate new baseline as average of all samples in window
                if (baselineWindowCount >= 10) {  // Need at least 10 samples (1 second)
                    uint32_t sum = 0;
                    for (int i = 0; i < baselineWindowCount; i++) {
                        sum += baselineWindow[i];
                    }
                    uint16_t newBaseline = sum / baselineWindowCount;
                    
                    // Only update if baseline changed significantly (reduces log spam)
                    if (abs((int)newBaseline - (int)baseline) >= 2) {
                        Serial.printf("[TOUCH] Baseline updated: %d -> %d (from %d samples)\n", 
                                      baseline, newBaseline, baselineWindowCount);
                        baseline = newBaseline;
                    } else {
                        baseline = newBaseline;  // Still update, just don't log
                    }
                }
            }
        }
        
        // STUCK STATE RECOVERY: If stuck in TOUCHING for too long, accept the
        // current reading as the new idle level and return to IDLE. This handles
        // cases where baseline drifted or something is resting on the pad. Must be
        // longer than the very-long-press gesture or that gesture becomes unreachable.
        static_assert(TOUCH_STUCK_RESET_MS > TOUCH_VERY_LONG_MS,
                      "Stuck-state recovery would fire before the very-long-press gesture");
        if (state == TOUCHING && (now - touchStartTime > TOUCH_STUCK_RESET_MS)) {
            Serial.printf("[TOUCH] STUCK STATE DETECTED (%dms) - raw=%d, baseline=%d, forcing IDLE\n",
                          TOUCH_STUCK_RESET_MS, value, baseline);
            baseline = value;  // Reset baseline to current reading
            // Drop the old samples too, or their average would pull the baseline
            // straight back up and the pad would read as touched again.
            baselineWindowIndex = 0;
            baselineWindowCount = 0;
            state = IDLE;
            veryLongArmed = false;
            return;  // `touching` was computed from the old baseline
        }

        if (state == IDLE) {
            if (touching) {
                state = TOUCHING;
                touchStartTime = now;
                everTouched = true;
                lastTouchTime = now;
                Serial.printf("[TOUCH] >>> TOUCH DETECTED raw=%d, threshold=%d <<<\n", value, baseline - TOUCH_MARGIN);
            }
        } else if (state == TOUCHING) {
            unsigned long duration = now - touchStartTime;
            
            if (released) {
                // Released - determine gesture type
                unsigned long duration_ms = duration;  // for logging
                Serial.printf("[TOUCH] >>> RELEASED after %lums <<<\n", duration_ms);
                
                if (duration < TOUCH_TAP_MAX_MS) {
                    // Short tap
                    if (now - lastTapTime < TOUCH_DOUBLE_WINDOW_MS) {
                        dbl = true;
                        pendingSingle = false; // Cancel pending single
                        Serial.println("[TOUCH] >>> DOUBLE TAP <<<");
                    } else {
                        pendingSingle = true;
                        pendingSingleTime = now;
                        Serial.println("[TOUCH] >>> TAP pending (waiting for double) <<<");
                    }
                    lastTapTime = now;
                } else if (duration >= TOUCH_VERY_LONG_MS) {
                    pendingVeryLong = true;
                    pendingVeryLongTime = now;
                }

                state = IDLE;
                veryLongArmed = false;
            } else {
                // Still touching - cue the user that letting go now resets WiFi
                if (!veryLongArmed && duration >= TOUCH_VERY_LONG_MS) {
                    veryLongArmed = true;
                    Serial.println("[TOUCH] Very long press armed - release now to clear WiFi credentials");
                }
            }
        }

        // Confirm a very long press only once the pad has stayed clear, so a
        // reading hovering around the threshold can't wipe the credentials.
        if (pendingVeryLong) {
            if (touching) {
                pendingVeryLong = false;
                Serial.println("[TOUCH] Very long press cancelled (touched again)");
            } else if (now - pendingVeryLongTime >= TOUCH_VERY_LONG_CONFIRM_MS) {
                pendingVeryLong = false;
                veryLongp = true;
                Serial.println("[TOUCH] VERY LONG press confirmed (WiFi credential clear)");
            }
        }

        // Resolve pending single tap after double-tap window expires
        if (pendingSingle && (now - pendingSingleTime >= TOUCH_DOUBLE_WINDOW_MS)) {
            single = true;
            pendingSingle = false;
            Serial.println("[TOUCH] >>> SINGLE TAP CONFIRMED <<<");
        }
    }

    bool singleTap() { 
        bool t = single; 
        single = false; 
        return t; 
    }
    
    bool doubleTap() { 
        bool t = dbl; 
        dbl = false; 
        return t; 
    }
    
    bool veryLongPress() {
        bool t = veryLongp;
        veryLongp = false;
        return t;
    }

    bool veryLongPressArmed() {
        return veryLongArmed || pendingVeryLong;
    }

    bool touchedWithin(unsigned long ms) {
        return everTouched && millis() - lastTouchTime < ms;
    }
}
