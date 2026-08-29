/**
 * =============================================================================
 * LumaLight NVS Storage Implementation
 * =============================================================================
 * 
 * Uses ESP32 Preferences library for reliable key-value storage in flash.
 * Implements debounced saves to minimize flash wear.
 * 
 * =============================================================================
 */

#include "storage.h"
#include "config.h"
#include <Preferences.h>

namespace Storage {

    // =========================================================================
    // Configuration
    // =========================================================================
    static const char* NAMESPACE = "lumalight";     // NVS namespace
    static const uint32_t SAVE_DEBOUNCE_MS = 2000;  // Wait 2s before writing
    static const uint8_t MAGIC_VALUE = 0xAB;        // Validates stored data
    
    // NVS Keys
    static const char* KEY_MAGIC = "magic";
    static const char* KEY_BRIGHTNESS = "bright";
    static const char* KEY_MODE = "mode";

    // =========================================================================
    // Internal State
    // =========================================================================
    static Preferences prefs;
    static bool initialized = false;

    // Pending save state (for debouncing)
    static bool brightnessDirty = false;
    static bool modeDirty = false;

    static uint8_t pendingBrightness = 0;
    static uint8_t pendingMode = 0;

    static unsigned long lastChangeTime = 0;

    // =========================================================================
    // Public API Implementation
    // =========================================================================
    
    void init() {
        if (initialized) return;
        
        Serial.println("[NVS] Initializing storage...");
        
        // Open in read-write mode
        if (!prefs.begin(NAMESPACE, false)) {
            Serial.println("[NVS] ERROR: Failed to initialize Preferences!");
            return;
        }
        
        initialized = true;
        
        // Check if storage has valid data
        uint8_t magic = prefs.getUChar(KEY_MAGIC, 0);
        if (magic == MAGIC_VALUE) {
            Serial.println("[NVS] Storage initialized - valid data found");
        } else {
            Serial.println("[NVS] Storage initialized - no saved data (first boot or reset)");
        }
    }
    
    Settings load() {
        Settings settings;
        settings.isValid = false;
        
        if (!initialized) {
            Serial.println("[NVS] ERROR: Storage not initialized");
            // Return defaults
            settings.brightnessIndex = 1;
            settings.colorMode = 0;
            return settings;
        }

        // Check magic value to validate data
        uint8_t magic = prefs.getUChar(KEY_MAGIC, 0);
        if (magic != MAGIC_VALUE) {
            Serial.println("[NVS] No valid saved settings, using defaults");
            settings.brightnessIndex = 1;
            settings.colorMode = 0;
            return settings;
        }

        // Load saved values
        settings.brightnessIndex = prefs.getUChar(KEY_BRIGHTNESS, 1);
        settings.colorMode = prefs.getUChar(KEY_MODE, 0);
        settings.isValid = true;
        
        // Validate brightness index
        if (settings.brightnessIndex >= BRIGHTNESS_LEVEL_COUNT) {
            settings.brightnessIndex = 1;
        }

        // Validate color mode
        if (settings.colorMode >= COLOR_MODE_COUNT) {
            settings.colorMode = 0;
        }
        
        Serial.printf("[NVS] Loaded: brightness=%d, mode=%d\n",
                      settings.brightnessIndex, settings.colorMode);
        
        return settings;
    }
    
    void saveBrightness(uint8_t brightnessIndex) {
        pendingBrightness = brightnessIndex;
        brightnessDirty = true;
        lastChangeTime = millis();
        Serial.printf("[NVS] Brightness queued for save: %d\n", brightnessIndex);
    }
    
    void saveColorMode(uint8_t mode) {
        pendingMode = mode;
        modeDirty = true;
        lastChangeTime = millis();
        Serial.printf("[NVS] Mode queued for save: %d\n", mode);
    }

    void flush() {
        if (!initialized) return;
        if (!brightnessDirty && !modeDirty) return;

        Serial.println("[NVS] Flushing pending saves...");

        if (brightnessDirty) {
            prefs.putUChar(KEY_BRIGHTNESS, pendingBrightness);
            brightnessDirty = false;
            Serial.printf("[NVS] Saved brightness: %d\n", pendingBrightness);
        }

        if (modeDirty) {
            prefs.putUChar(KEY_MODE, pendingMode);
            modeDirty = false;
            Serial.printf("[NVS] Saved mode: %d\n", pendingMode);
        }

        // Ensure magic value is set (marks data as valid)
        prefs.putUChar(KEY_MAGIC, MAGIC_VALUE);
    }

    void loop() {
        if (!initialized) return;
        if (!brightnessDirty && !modeDirty) return;

        // Check if debounce period has passed
        unsigned long now = millis();
        if (now - lastChangeTime >= SAVE_DEBOUNCE_MS) {
            flush();
        }
    }

    void factoryReset() {
        Serial.println("[NVS] FACTORY RESET - Clearing all stored settings...");

        if (initialized) {
            prefs.clear();
            Serial.println("[NVS] All settings cleared");
        } else {
            // Try to initialize just to clear
            if (prefs.begin(NAMESPACE, false)) {
                prefs.clear();
                prefs.end();
                Serial.println("[NVS] All settings cleared (was not initialized)");
            } else {
                Serial.println("[NVS] ERROR: Could not clear settings");
            }
        }

        // Clear pending saves
        brightnessDirty = false;
        modeDirty = false;
    }
}
