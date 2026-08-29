/**
 * =============================================================================
 * LumaLight NVS Storage
 * =============================================================================
 * 
 * Persistent storage for user preferences using ESP32 Non-Volatile Storage.
 * Saves brightness and color mode across reboots.
 * 
 * Features:
 *   - Automatic save with debouncing (avoids excessive writes)
 *   - Factory reset capability (clears all stored values)
 *   - Safe defaults if storage is corrupted or empty
 * 
 * =============================================================================
 */

#pragma once
#include <Arduino.h>

namespace Storage {

    // =====================================================
    // Stored Settings Structure
    // =====================================================
    struct Settings {
        uint8_t brightnessIndex;    // Index into brightness levels array (0..BRIGHTNESS_LEVEL_COUNT-1)
        uint8_t colorMode;          // Current color mode (0..COLOR_MODE_COUNT-1)
        bool    isValid;            // True if settings were loaded successfully
    };

    // =====================================================
    // Public API
    // =====================================================
    
    /**
     * Initialize NVS storage.
     * Must be called once in setup() before using other functions.
     */
    void init();
    
    /**
     * Load all settings from NVS.
     * Returns a Settings struct with isValid=true if successful.
     * If storage is empty or corrupted, returns defaults with isValid=false.
     */
    Settings load();
    
    /**
     * Save brightness index to NVS.
     * Uses debouncing - actual write happens after SAVE_DEBOUNCE_MS.
     */
    void saveBrightness(uint8_t brightnessIndex);
    
    /**
     * Save color mode to NVS.
     * Uses debouncing - actual write happens after SAVE_DEBOUNCE_MS.
     */
    void saveColorMode(uint8_t mode);

    /**
     * Force immediate save of any pending changes.
     * Called automatically during loop(), but can be called manually
     * before entering deep sleep or during shutdown.
     */
    void flush();
    
    /**
     * Process pending saves.
     * Call this in the main loop() - handles debounced writes.
     */
    void loop();
    
    /**
     * Factory reset - clears all stored settings.
     * Device will use defaults on next boot.
     */
    void factoryReset();
}
