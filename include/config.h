/**
 * =============================================================================
 * LumaLight Configuration
 * =============================================================================
 *
 * Hardware and behavior configuration - the same for every lamp.
 * Stock firmware needs NO edits here: everything device-specific (device
 * name, pair ID, MQTT broker/credentials, OTA password) is provisioned at
 * runtime through the WiFi setup portal and stored in NVS (see
 * device_config.h).
 *
 * The gitignored secrets.h is an OPTIONAL set of compile-time fallbacks for
 * bench-flashing your own lamps preconfigured - copy secrets.h.example if
 * you want one.
 *
 * For paired lamps:
 *   - Both lamps share the same pair ID
 *   - Each lamp has a unique device name
 *   - Both use the same MQTT broker and credentials
 *
 * =============================================================================
 */

#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#endif

// Empty fallbacks when secrets.h is absent or defines are missing.
// Empty means "not configured": the value comes from the setup portal
// (NVS), and features that need it stay disabled until it's set. A blank
// device name defaults to "Luma-XXXX" derived from the chip MAC.
#ifndef DEVICE_ID
#define DEVICE_ID               ""
#endif
#ifndef PAIR_ID
#define PAIR_ID                 ""
#endif
#ifndef MQTT_HOST
#define MQTT_HOST               ""
#endif
#ifndef MQTT_USERNAME
#define MQTT_USERNAME           ""
#endif
#ifndef MQTT_PASSWORD
#define MQTT_PASSWORD           ""
#endif
#ifndef OTA_PASSWORD
#define OTA_PASSWORD            ""
#endif

// =============================================================================
// FIRMWARE VERSION
// =============================================================================
#define LUMALIGHT_VERSION       "0.95"
#define LUMALIGHT_BUILD_DATE    __DATE__

// =============================================================================
// WIFI CONFIGURATION
// =============================================================================
// Device name / hostname / pair ID are set in the portal (device_config.h).

// WPA2 password for the setup access point shown during provisioning.
// Must be at least 8 characters. Share this with whoever configures the lamp.
#define PROV_AP_PASSWORD        "lumalight"

// How long to wait for a WiFi connection before falling back to the portal.
#define WIFI_CONNECT_TIMEOUT_MS 15000

// While in portal mode WITH saved credentials (i.e., we fell back here after
// a failed connect), retry the saved network this often. This is what
// recovers the lamp automatically after a router reboot. A phone merely
// joined to the setup AP doesn't hold retries off (phones rejoin known
// networks by themselves), but someone using the setup page does.
#define WIFI_PORTAL_RETRY_MS    60000
#define WIFI_PORTAL_IN_USE_MS   180000      // Wait after the last use of the page

// While WiFi credentials are saved, the portal only accepts changes this soon
// after someone touched the lamp. The setup AP password is public, so this is
// what stops a passer-by from reconfiguring the lamp during a WiFi outage.
#define PORTAL_TOUCH_CONFIRM_MS 60000

// =============================================================================
// MQTT CONFIGURATION
// =============================================================================
// Broker host and credentials come from the setup portal (NVS) or the
// secrets.h fallbacks. The broker must speak TLS on MQTT_PORT with a
// certificate chaining to ISRG Root X1 / Let's Encrypt (HiveMQ Cloud does).

#define MQTT_PORT               8883        // TLS port

// MQTT timing
#define MQTT_RECONNECT_MS       5000        // Wait after the first failed connection attempt
#define MQTT_RECONNECT_MAX_MS   60000       // Wait doubles per failure up to this
#define MQTT_HEARTBEAT_MS       30000       // Heartbeat publish interval (30 sec)
#define MQTT_OFFLINE_CUE_MS     30000       // Show the offline pulse after this long without the broker
#define MQTT_BUFFER_SIZE        256         // PubSubClient buffer size

// =============================================================================
// OTA UPDATE CONFIGURATION
// =============================================================================
// The OTA hostname is the device name; the password comes from the setup
// portal (NVS) or the secrets.h fallback. With no password configured,
// OTA is disabled entirely.

#define OTA_ERROR_SHOW_MS       3000        // How long a failed update shows red

// =============================================================================
// LED HARDWARE CONFIGURATION
// =============================================================================

#define LED_PIN                 5           // GPIO for WS2812B data line
#define LED_COUNT               48          // Total LEDs in strip

// Ring layout (concentric rings)
#define LED_OUTER_START         0
#define LED_OUTER_COUNT         24
#define LED_MID_START           24
#define LED_MID_COUNT           16
#define LED_INNER_START         40
#define LED_INNER_COUNT         8

// Number of selectable brightness levels (see BRIGHTNESS_LEVELS in main.cpp)
#define BRIGHTNESS_LEVEL_COUNT  4

// Number of selectable color modes (see Mode enum in main.cpp)
#define COLOR_MODE_COUNT        15

// =============================================================================
// TOUCH SENSOR CONFIGURATION
// =============================================================================

#define TOUCH_PIN               27          // GPIO for capacitive touch

// Touch detection thresholds (calibrated for ~50 baseline)
// Touch drops to ~40, so margin of 8 gives threshold of 42
#define TOUCH_MARGIN            8           // Counts below baseline to trigger
#define TOUCH_RELEASE_MARGIN    2           // Counts of hysteresis before release

// Gesture timing (milliseconds)
#define TOUCH_TAP_MAX_MS        500         // Max duration for a tap (500ms is comfortable)
#define TOUCH_DOUBLE_WINDOW_MS  400         // Window for double-tap detection
#define TOUCH_VERY_LONG_MS      5000        // Hold, then release, to clear WiFi creds (5 sec)
#define TOUCH_VERY_LONG_CONFIRM_MS 300      // Pad must stay clear this long after that release
#define TOUCH_MAX_GAP_MS        1000        // Discard a touch if sampling stalled longer than this

// Stuck-touch recovery: if TOUCHING persists this long, assume baseline drift
// and force a re-baseline. Also the deadline for releasing a very long press,
// so it MUST be longer than TOUCH_VERY_LONG_MS (enforced by static_assert).
#define TOUCH_STUCK_RESET_MS    8000

// Debug output
#define TOUCH_DEBUG_INTERVAL_MS 1000 // Set to 0 to disable debug output

// =============================================================================
// DIAGNOSTIC SETTINGS
// =============================================================================

#define SERIAL_BAUD_RATE            115200
#define HEARTBEAT_LOG_INTERVAL_MS   50000    // Serial heartbeat log interval
