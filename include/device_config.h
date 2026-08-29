/**
 * =============================================================================
 * LumaLight Device Configuration
 * =============================================================================
 *
 * Everything that makes a lamp *this* lamp: device name, pair ID, MQTT
 * broker, MQTT credentials, and the OTA password. All of it is provisioned
 * at runtime through the WiFi setup portal and stored in NVS, so stock
 * firmware needs no code edits. Compile-time values from the optional,
 * gitignored secrets.h act as fallbacks for anything not yet provisioned
 * (convenient when bench-flashing your own lamps).
 *
 * Resolution order per value: NVS (portal) -> secrets.h fallback -> default.
 * Defaults: device name derives from the chip MAC ("Luma-XXXX"); everything
 * else is empty, which disables the feature that needs it (MQTT sync, OTA).
 *
 * Stored in its own NVS namespace ("devcfg") so clearing WiFi credentials
 * (5s touch hold / BOOT button) does NOT unpair or unname the lamp.
 *
 * Usage:
 *   DeviceConfig::init();          // Call once in setup(), before WiFi/OTA/MQTT
 *   DeviceConfig::deviceName();    // Never empty
 *
 * =============================================================================
 */

#pragma once
#include <Arduino.h>

namespace DeviceConfig {

    /**
     * Load configuration from NVS with fallbacks.
     * Call once in setup() before WifiProv/OTA/Mqtt initialization.
     */
    void init();

    /** This lamp's name: hostname, MQTT identity, and status topic. Never empty. */
    const char* deviceName();

    /** Shared pair ID for lamps that sync together ("" until configured). */
    const char* pairId();

    /** MQTT broker hostname ("" until configured). */
    const char* mqttHost();

    /** MQTT username ("" until configured). */
    const char* mqttUsername();

    /** MQTT password ("" until configured). */
    const char* mqttPassword();

    /** OTA update password ("" until configured -> OTA stays disabled). */
    const char* otaPassword();

    /** True if broker host, pair ID, username, and password are all present. */
    bool hasMqttConfig();

    /** True if an OTA password is available. */
    bool hasOtaPassword();

    /**
     * Persist new values to NVS. Empty/null fields keep their current value
     * ("leave blank to keep current" semantics in the portal).
     * @return false if NVS could not be opened for writing.
     */
    bool save(const char* newDeviceName, const char* newPairId,
              const char* newMqttHost, const char* newMqttUser,
              const char* newMqttPass, const char* newOtaPass);
}
