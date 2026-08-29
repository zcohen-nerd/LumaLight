#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>

namespace WifiProv {

    enum ProvState {
        PROV_BOOT,
        PROV_CONNECTING,
        PROV_CONNECTED,
        PROV_PORTAL,
        PROV_TESTING    // Live-testing credentials submitted via the portal
                        // (AP + portal stay up so the page can report the result)
    };

    /**
     * Initialize WiFi Provisioning.
     * Loads creds from NVS. If found, tries to connect.
     * If not found, starts Portal Mode.
     */
    void begin();

    /**
     * Main loop handler.
     * Manages connection timeouts, portal server, and DNS.
     */
    void loop();

    /**
     * Returns true if connected to WiFi in Station mode.
     */
    bool isConnected();

    /**
     * Returns true while the captive portal experience is active
     * (portal itself, or live-testing credentials submitted through it).
     */
    bool inPortalMode();

    /**
     * Returns true if currently attempting to connect (station mode).
     */
    bool isConnecting();

    /**
     * Returns true if WiFi credentials are saved in NVS.
     * Distinguishes first-time setup (portal, no creds) from a fallback
     * portal after a failed connect (portal, creds saved).
     */
    bool hasSavedCreds();

    /**
     * Re-paint the provisioning status LEDs for the current state
     * (used after boot-time visuals painted over them).
     */
    void refreshLeds();

    /**
     * @brief Clears any saved WiFi credentials from NVS and reboots.
     * On next boot, the device will start the provisioning portal.
     */
    void clearCreds();

} // namespace WifiProv
