/**
 * =============================================================================
 * LumaLight OTA Update Module
 * =============================================================================
 * 
 * Over-the-Air firmware update support via Arduino OTA.
 * 
 * Features:
 *   - WiFi-based firmware updates from Arduino IDE or PlatformIO
 *   - Password-protected updates
 *   - Progress indication via LEDs
 *   - Safe update handling
 * 
 * Configuration: hostname is the device name and the password comes from
 * the setup portal / secrets.h fallback (see device_config.h). Without a
 * password, OTA stays disabled.
 * 
 * Usage:
 *   OTA::init();                    // Call once after WiFi init
 *   OTA::loop();                    // Call every loop iteration
 *   if (OTA::isUpdateInProgress()) { ... }
 * 
 * To upload:
 *   1. Ensure device is on same network
 *   2. Select network port in IDE
 *   3. Upload (password: OTA_PASSWORD)
 * 
 * =============================================================================
 */

#pragma once
#include <Arduino.h>

namespace OTA {

    /**
     * Initialize OTA update handler.
     * Call once in setup() after WiFi is connected.
     */
    void init();
    
    /**
     * Process OTA events.
     * Call every loop iteration. Non-blocking.
     */
    void loop();
    
    /**
     * Check if an OTA update is currently in progress.
     * When true, main loop should yield to OTA handler.
     * @return true if update is being received
     */
    bool isUpdateInProgress();

    /**
     * Check if the LEDs are showing a failed update (a few seconds of red).
     * The caller should restore the normal display once this turns false.
     */
    bool isShowingError();

}

