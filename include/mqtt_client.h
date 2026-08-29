/**
 * =============================================================================
 * LumaLight MQTT Client Module
 * =============================================================================
 * 
 * Handles secure MQTT communication with HiveMQ Cloud for lamp synchronization.
 * 
 * Features:
 *   - TLS-secured connection to HiveMQ Cloud (port 8883)
 *   - Automatic reconnection with backoff
 *   - Color synchronization between paired lamps
 *   - Heartbeat publishing for presence detection
 *   - Echo suppression (ignores own messages)
 * 
 * Topics (identity from device_config.h):
 *   - lumalight/<pair id>/color        : Color sync (pub/sub)
 *   - lumalight/<device name>/status   : Device status/heartbeat (pub only)
 * 
 * Usage:
 *   Mqtt::init();           // Call after WiFi init
 *   Mqtt::loop();           // Call every loop iteration
 *   Mqtt::publishColor(r, g, b);  // Publish color change
 * 
 * =============================================================================
 */

#pragma once
#include <Arduino.h>

namespace Mqtt {

    /**
     * Callback invoked when a color arrives from the paired lamp.
     * modeIndex is the sender's color-mode index (0..COLOR_MODE_COUNT-1),
     * or -1 if the message carried no valid mode.
     */
    typedef void (*ColorCallback)(int modeIndex, uint8_t r, uint8_t g, uint8_t b);

    /**
     * Register the handler for colors received from the paired lamp.
     * Call before loop() starts; messages are ignored until one is set.
     */
    void setColorCallback(ColorCallback cb);

    /**
     * Initialize MQTT client and configure topics.
     * Call this once in setup() after WiFi is initialized.
     */
    void init();

    /**
     * Process MQTT events and handle reconnection.
     * Call this every loop iteration. Non-blocking.
     */
    void loop();

    /**
     * Publish a color change to paired lamps.
     * @param mode Color-mode index this color corresponds to
     * @param r Red component (0-255)
     * @param g Green component (0-255)
     * @param b Blue component (0-255)
     */
    void publishColor(uint8_t mode, uint8_t r, uint8_t g, uint8_t b);
    
    /**
     * Check if MQTT is currently connected.
     * @return true if connected to broker
     */
    bool isConnected();

}
