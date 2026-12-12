/**
 * =============================================================================
 * LumaLight Main Application
 * =============================================================================
 * 
 * ESP32-based telepresence lamp that syncs colors with paired lamps via MQTT.
 * 
 * Features:
 *   - 48 WS2812B LEDs in concentric rings
 *   - Capacitive touch for local control
 *   - WiFi connectivity with auto-reconnect
 *   - MQTT sync via HiveMQ Cloud (TLS)
 *   - OTA firmware updates
 *   - Multiple color modes and animations
 * 
 * Gestures:
 *   - Single tap: Cycle through color modes
 *   - Double tap: Cycle brightness levels
 *   - Very long press (5s, release when it blinks blue): Clear WiFi credentials & reboot into setup
 * 
 * =============================================================================
 */

#include <Arduino.h>
#include <WiFi.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

#include "config.h"
#include "leds.h"
#include "touch.h"
#include "wifi_provisioning.h"
#include "ota.h"
#include "mqtt_client.h"
#include "storage.h"
#include "device_config.h"

// =====================================================
// Mode definitions
// =====================================================
enum Mode {
    MODE_COLOR1 = 0,
    MODE_COLOR2,
    MODE_COLOR3,
    MODE_COLOR4,
    MODE_COLOR5,
    MODE_COLOR6,
    MODE_COLOR7,
    MODE_COLOR8,
    MODE_COLOR9,
    MODE_COLOR10,
    MODE_COLOR11,
    MODE_COLOR12,
    MODE_COLOR13,
    MODE_COLOR14,
    MODE_COLOR15,
    MODE_COUNT
};

static Mode currentMode = MODE_COLOR1;
static const uint8_t BRIGHTNESS_LEVELS[] = {22, 44, 66, 88};  // ~35% of original (ambient)
static const uint8_t BRIGHTNESS_COUNT = sizeof(BRIGHTNESS_LEVELS) / sizeof(BRIGHTNESS_LEVELS[0]);
static uint8_t brightnessIndex = 1; // start at 44

// Keep the storage-layer validation bounds (config.h) in sync with these.
static_assert(MODE_COUNT == COLOR_MODE_COUNT, "COLOR_MODE_COUNT in config.h is out of sync with the Mode enum");
static_assert(BRIGHTNESS_COUNT == BRIGHTNESS_LEVEL_COUNT, "BRIGHTNESS_LEVEL_COUNT in config.h is out of sync with BRIGHTNESS_LEVELS");

static unsigned long lastHeartbeat = 0;

// Color the lamp is meant to show, whatever status display is on the LEDs
static uint8_t shownR = 0, shownG = 0, shownB = 0;

// Put the current color back after a status display
static void repaint() {
    Leds::cancelArrivalAnimation();
    Leds::setAll(shownR, shownG, shownB);
    Leds::update();
}

static const char* modeName(Mode m) {
    switch (m) {
        case MODE_COLOR1: return "COLOR_1";
        case MODE_COLOR2: return "COLOR_2";
        case MODE_COLOR3: return "COLOR_3";
        case MODE_COLOR4: return "COLOR_4";
        case MODE_COLOR5: return "COLOR_5";
        case MODE_COLOR6: return "COLOR_6";
        case MODE_COLOR7: return "COLOR_7";
        case MODE_COLOR8: return "COLOR_8";
        case MODE_COLOR9: return "COLOR_9";
        case MODE_COLOR10: return "COLOR_10";
        case MODE_COLOR11: return "COLOR_11";
        case MODE_COLOR12: return "COLOR_12";
        case MODE_COLOR13: return "COLOR_13";
        case MODE_COLOR14: return "COLOR_14";
        case MODE_COLOR15: return "COLOR_15";
        default: return "UNKNOWN";
    }
}

static void applyMode(Mode m, bool publish = true) {
    Serial.printf("[MODE] applyMode called with mode=%d (%s)\n", m, modeName(m));
    
    // Track current color for MQTT publishing
    uint8_t r = 0, g = 0, b = 0;

    switch (m) {
        case MODE_COLOR1: // warm orange
            r = 255; g = 140; b = 0;
            break;
        case MODE_COLOR2: // cyan
            r = 0; g = 255; b = 200;
            break;
        case MODE_COLOR3: // magenta
            r = 255; g = 0; b = 200;
            break;
        case MODE_COLOR4: // red
            r = 255; g = 0; b = 0;
            break;
        case MODE_COLOR5: // lime green
            r = 0; g = 255; b = 0;
            break;
        case MODE_COLOR6: // pure blue
            r = 0; g = 0; b = 255;
            break;
        case MODE_COLOR7: // yellow
            r = 255; g = 255; b = 0;
            break;
        case MODE_COLOR8: // white
            r = 255; g = 255; b = 255;
            break;
        case MODE_COLOR9: // coral
            r = 255; g = 127; b = 80;
            break;
        case MODE_COLOR10: // mint green
            r = 62; g = 255; b = 189;
            break;
        case MODE_COLOR11: // violet
            r = 148; g = 0; b = 211;
            break;
        case MODE_COLOR12: // teal
            r = 0; g = 128; b = 128;
            break;
        case MODE_COLOR13: // hot pink
            r = 255; g = 105; b = 180;
            break;
        case MODE_COLOR14: // amber
            r = 255; g = 191; b = 0;
            break;
        case MODE_COLOR15: // royal blue
            r = 65; g = 105; b = 225;
            break;
        default:
            r = 0; g = 0; b = 0;
            break;
    }

    Serial.printf("[MODE] Setting LEDs to RGB(%d, %d, %d)\n", r, g, b);
    
    // Apply color locally. This is the newest color, so an arrival animation
    // still running must not finish on top of it.
    shownR = r; shownG = g; shownB = b;
    repaint();

    // Publish to MQTT for paired lamps, only on user action: re-applying the
    // current color (boot, reconnect) must not override the pair's color.
    // While offline the change is held and sent once the broker is back.
    if (publish) {
        Serial.printf("[MODE] Publishing color to MQTT...\n");
        Mqtt::publishColor((uint8_t)m, r, g, b);
    }

    Serial.printf("[MODE] Set to %s\n", modeName(m));
}

// Color received from the broker: track and persist its mode so taps continue
// from it and a reboot restores it, then show it. The arrival animation means
// "your partner just did something", so it is skipped for our own color and
// when a reconnect only repeats the color we already show.
static void onRemoteColor(int modeIndex, uint8_t r, uint8_t g, uint8_t b, bool own, bool replay) {
    bool sameColor = (r == shownR && g == shownG && b == shownB);
    shownR = r; shownG = g; shownB = b;

    if (modeIndex >= 0 && modeIndex < MODE_COUNT) {
        currentMode = static_cast<Mode>(modeIndex);
        Storage::saveColorMode((uint8_t)currentMode);
    }
    if (own || (replay && sameColor)) {
        repaint();
    } else {
        Leds::playArrivalAnimation(r, g, b);
    }
}

static void nextMode() {
    // Cycle through color modes
    currentMode = static_cast<Mode>(currentMode + 1);
    if (currentMode == MODE_COUNT) {
        currentMode = MODE_COLOR1;
    }
    applyMode(currentMode);
    
    // Save to NVS (debounced)
    Storage::saveColorMode((uint8_t)currentMode);
}

static void cycleBrightness() {
    brightnessIndex = (brightnessIndex + 1) % BRIGHTNESS_COUNT;
    uint8_t level = BRIGHTNESS_LEVELS[brightnessIndex];
    Leds::setBrightness(level);
    Leds::update();
    Serial.printf("[BRIGHTNESS] Set to %u\n", level);
    
    // Save to NVS (debounced)
    Storage::saveBrightness(brightnessIndex);
}

// =====================================================
// Setup
// =====================================================
#define BOOT_BUTTON_PIN 0  // GPIO0 is the BOOT button on most ESP32 dev boards

void setup() {
    // TRADEOFF: Disabling the brownout detector stops LED inrush current from
    // resetting the board, but it also masks genuine power sag and risks flash
    // corruption during NVS/OTA writes. The preferred fix is hardware (bulk
    // capacitor on the LED supply, lower boot brightness). Kept disabled here
    // because boot already starts dim and the supply is otherwise stable.
    WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);
    
    Serial.begin(SERIAL_BAUD_RATE);
    delay(200);

    // Load device identity/broker/credentials (portal-provisioned NVS
    // values, or secrets.h fallbacks) before anything that consumes them.
    DeviceConfig::init();

    Serial.println("====================================");
    Serial.println("LumaLight Telepresence Lamp");
    Serial.printf("Version: %s (%s)\n", LUMALIGHT_VERSION, LUMALIGHT_BUILD_DATE);
    Serial.printf("Device: %s | Pair: %s\n",
                  DeviceConfig::deviceName(),
                  DeviceConfig::pairId()[0] ? DeviceConfig::pairId() : "(unset)");
    Serial.println("====================================\n");

    // Initialize LEDs early so we can give visual feedback
    Leds::init();
    Leds::setBrightness(44);  // ~35% of original boot brightness
    Leds::setAll(0, 0, 0);
    Leds::update();

    // Start WiFi provisioning FIRST so connecting overlaps the reset window
    // and touch calibration below instead of waiting behind them.
    WifiProv::begin();

    // =========================================================
    // HARDWARE RESET CHECK: Hold BOOT button to reset WiFi
    // We check AFTER boot completes. User should:
    // 1. Power on the device normally
    // 2. Within 2 seconds, press and HOLD the BOOT button
    // 3. Keep holding until blue flashes confirm reset
    // =========================================================
    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
    
    Serial.println("[BOOT] Checking for WiFi reset request (hold BOOT button now)...");
    
    // Show yellow to indicate "reset window open"
    Leds::setAll(255, 200, 0);
    Leds::update();
    
    // Check for 2 seconds if button is pressed
    unsigned long checkStart = millis();
    bool resetRequested = false;
    while (millis() - checkStart < 2000) {
        if (digitalRead(BOOT_BUTTON_PIN) == LOW) {
            // Button is pressed, wait for it to be held for 500ms to confirm
            unsigned long holdStart = millis();
            while (digitalRead(BOOT_BUTTON_PIN) == LOW && millis() - holdStart < 500) {
                delay(10);
            }
            if (digitalRead(BOOT_BUTTON_PIN) == LOW) {
                resetRequested = true;
                break;
            }
        }
        delay(50);
    }
    
    if (resetRequested) {
        Serial.println("[BOOT] *** BOOT BUTTON HELD - CLEARING WIFI CREDENTIALS ***");
        // Visual feedback - flash blue rapidly
        for (int i = 0; i < 5; i++) {
            Leds::setAll(0, 0, 255); Leds::update(); delay(100);
            Leds::setAll(0, 0, 0);   Leds::update(); delay(100);
        }
        // Clear credentials
        WifiProv::clearCreds(); // This will reboot the device
        // Should not reach here, but just in case:
        ESP.restart();
    }
    
    Serial.println("[BOOT] Normal boot proceeding...");
    Leds::setAll(0, 0, 0);
    Leds::update();

    // Initialize storage to load saved settings
    Storage::init();
    Storage::Settings savedSettings = Storage::load();
    
    if (savedSettings.isValid) {
        Serial.println("[BOOT] Restoring saved settings...");
        brightnessIndex = savedSettings.brightnessIndex;
        currentMode = static_cast<Mode>(savedSettings.colorMode);
        Serial.printf("[BOOT] Restored: brightness=%d, mode=%s\n", 
                      BRIGHTNESS_LEVELS[brightnessIndex], modeName(currentMode));
    } else {
        Serial.println("[BOOT] No saved settings, using defaults");
    }

    // LEDs were already initialized above; just apply the restored brightness.
    Leds::setBrightness(BRIGHTNESS_LEVELS[brightnessIndex]);
    Leds::setAll(0, 0, 0);
    Leds::update();

    Touch::init();
    OTA::init();
    Mqtt::setColorCallback(onRemoteColor);
    Mqtt::init();  // Initialize MQTT (connects after WiFi is ready)

    // First-time setup: restore the purple portal indicator (the reset
    // window painted over it). Otherwise show the saved color right away.
    if (WifiProv::inPortalMode() && !WifiProv::hasSavedCreds()) {
        WifiProv::refreshLeds();
    } else {
        applyMode(currentMode, /*publish=*/false);
    }
}

// =====================================================
// Loop
// =====================================================
static bool wasConnected = false;       // Track connection state changes
static bool everConnected = false;      // True once WiFi has connected since boot
static bool wasFallbackPortal = false;  // Track portal-with-saved-creds transitions
static bool wasResetArmed = false;      // Track the "release to clear WiFi" cue
static bool wasOtaError = false;        // Track the failed-update display
static unsigned long lastSyncOk = 0;    // Last time sync was working (or WiFi came up)

void loop() {
    // Always update touch and wifi provisioning state machines
    Touch::update();
    WifiProv::loop();

    // Handle VERY LONG PRESS (credential clear) regardless of network state.
    if (Touch::veryLongPress()) {
        Serial.println("[INPUT] VERY LONG press detected -> Clearing WiFi Creds");
        WifiProv::clearCreds();
        return;
    }

    bool connected = WifiProv::isConnected();
    // Portal with no saved creds = first-time setup: purple status display,
    // color/brightness gestures disabled. With saved creds the portal is a
    // background fallback and the lamp keeps working locally.
    bool setupPortal = WifiProv::inPortalMode() && !WifiProv::hasSavedCreds();
    bool fallbackPortal = WifiProv::inPortalMode() && WifiProv::hasSavedCreds();

    if (connected) {
        // If we just connected, put the current color back
        if (!wasConnected) {
            wasConnected = true;
            everConnected = true;
            lastSyncOk = millis();
            Leds::stopOfflineIndicator();
            Serial.println("[BOOT] WiFi connected - restoring color");
            Serial.printf("[BOOT] Current mode is: %s\n", modeName(currentMode));
            repaint();
        }

        // Service network-dependent modules
        Mqtt::loop();
        OTA::loop();

        // WiFi is fine but the sync server isn't: show the same offline pulse,
        // after a grace period so brief reconnects stay invisible.
        if (!Mqtt::isEnabled() || Mqtt::isConnected()) {
            lastSyncOk = millis();
            if (Leds::isOfflineIndicatorActive()) {
                Leds::stopOfflineIndicator();
                repaint();
            }
        } else if (millis() - lastSyncOk >= MQTT_OFFLINE_CUE_MS) {
            Leds::startOfflineIndicator();
        }

        // If OTA is active, keep CPU focused on OTA handler
        if (OTA::isUpdateInProgress()) {
            return;
        }
    } else {
        wasConnected = false;

        // Just fell back to the portal with saved creds: restore the color
        // display (the failed connect attempt may have painted status colors).
        if (fallbackPortal && !wasFallbackPortal) {
            repaint();
        }

        // Offline but provisioned: show the subtle offline pulse. Skipped
        // during the initial boot connect so the yellow status stays clean.
        if (!setupPortal && WifiProv::hasSavedCreds() &&
            (everConnected || !WifiProv::isConnecting())) {
            Leds::startOfflineIndicator();
        }
    }
    wasFallbackPortal = fallbackPortal;

    // Hold-to-reset cue: blinking blue means letting go now clears WiFi (solid
    // blue would be invisible in the blue color mode). If the hold runs too
    // long instead (stuck pad), go back to the normal display.
    bool resetArmed = Touch::veryLongPressArmed();
    if (resetArmed) {
        Leds::cancelArrivalAnimation();
        Leds::setAll(0, 0, (millis() / 200) % 2 ? 255 : 0);
        Leds::update();
    } else if (wasResetArmed) {
        if (setupPortal) {
            WifiProv::refreshLeds();
        } else {
            repaint();
        }
    }
    wasResetArmed = resetArmed;

    // Failed update shows red briefly, then the color comes back
    bool otaError = OTA::isShowingError();
    if (wasOtaError && !otaError) {
        repaint();
    }
    wasOtaError = otaError;

    // Local touch controls stay active even without WiFi; only first-time
    // setup disables them (drained so taps don't fire after setup finishes).
    if (setupPortal) {
        Touch::singleTap();
        Touch::doubleTap();
    } else if (Touch::doubleTap()) {
        cycleBrightness();
    } else if (Touch::singleTap()) {
        nextMode();
    }

    // Process debounced NVS saves
    Storage::loop();

    // Update animations (paused while a status display is showing)
    if (!resetArmed && !otaError) {
        Leds::updateAnimations();
    }

    // Heartbeat diagnostics
    unsigned long now = millis();
    if (now - lastHeartbeat >= HEARTBEAT_LOG_INTERVAL_MS) {
        lastHeartbeat = now;
        Serial.printf("[HEARTBEAT] Mode: %s, IP: %s, RSSI: %d, FreeHeap: %u\n",
                      modeName(currentMode),
                      WiFi.localIP().toString().c_str(),
                      WiFi.RSSI(),
                      ESP.getFreeHeap());
    }
}
