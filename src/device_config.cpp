/**
 * =============================================================================
 * LumaLight Device Configuration Implementation
 * =============================================================================
 *
 * NVS-backed identity/broker/credentials with compile-time fallbacks.
 * Values are loaded once at boot; portal saves reboot the device, which
 * picks up the new values on the next init().
 *
 * =============================================================================
 */

#include "device_config.h"
#include "config.h"
#include <Preferences.h>

namespace DeviceConfig {

    static const char* PREF_NAMESPACE = "devcfg";

    static String devName;
    static String pair;
    static String host;
    static String mqttUser;
    static String mqttPass;
    static String otaPass;

    void init() {
        Preferences prefs;
        // Read-only open fails harmlessly on first boot (namespace not yet created)
        if (prefs.begin(PREF_NAMESPACE, true)) {
            devName  = prefs.getString("dev_name", "");
            pair     = prefs.getString("pair_id", "");
            host     = prefs.getString("mqtt_host", "");
            mqttUser = prefs.getString("mqtt_user", "");
            mqttPass = prefs.getString("mqtt_pass", "");
            otaPass  = prefs.getString("ota_pass", "");
            prefs.end();
        }

        // Compile-time fallbacks (optional secrets.h) for bench-flashed lamps
        if (devName.length()  == 0) devName  = DEVICE_ID;
        if (pair.length()     == 0) pair     = PAIR_ID;
        if (host.length()     == 0) host     = MQTT_HOST;
        if (mqttUser.length() == 0) mqttUser = MQTT_USERNAME;
        if (mqttPass.length() == 0) mqttPass = MQTT_PASSWORD;
        if (otaPass.length()  == 0) otaPass  = OTA_PASSWORD;

        // Last-resort device name: unique out of the box, and matching the
        // "LumaLight-SETUP-XXXX" AP suffix (ESP.getEfuseMac() returns the
        // base MAC with the first octet in the least significant byte, so
        // bytes 4 and 5 are the same ones the AP SSID uses).
        if (devName.length() == 0) {
            uint64_t mac = ESP.getEfuseMac();
            char buf[16];
            snprintf(buf, sizeof(buf), "Luma-%02X%02X",
                     (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
            devName = buf;
        }

        // Status only - never log credential values
        Serial.printf("[CFG] Device: %s | Pair: %s | Broker: %s\n",
                      devName.c_str(),
                      pair.length() ? pair.c_str() : "(unset)",
                      host.length() ? host.c_str() : "(unset)");
        Serial.printf("[CFG] MQTT user: %s | MQTT pass: %s | OTA pass: %s\n",
                      mqttUser.length() ? "set" : "missing",
                      mqttPass.length() ? "set" : "missing",
                      otaPass.length()  ? "set" : "missing");
    }

    const char* deviceName()   { return devName.c_str(); }
    const char* pairId()       { return pair.c_str(); }
    const char* mqttHost()     { return host.c_str(); }
    const char* mqttUsername() { return mqttUser.c_str(); }
    const char* mqttPassword() { return mqttPass.c_str(); }
    const char* otaPassword()  { return otaPass.c_str(); }

    bool hasMqttConfig() {
        return host.length() > 0 && pair.length() > 0 &&
               mqttUser.length() > 0 && mqttPass.length() > 0;
    }

    bool hasOtaPassword() {
        return otaPass.length() > 0;
    }

    bool save(const char* newDeviceName, const char* newPairId,
              const char* newMqttHost, const char* newMqttUser,
              const char* newMqttPass, const char* newOtaPass) {
        struct Field {
            const char* key;
            const char* value;
            String* cache;
        };
        Field fields[] = {
            { "dev_name",  newDeviceName, &devName  },
            { "pair_id",   newPairId,     &pair     },
            { "mqtt_host", newMqttHost,   &host     },
            { "mqtt_user", newMqttUser,   &mqttUser },
            { "mqtt_pass", newMqttPass,   &mqttPass },
            { "ota_pass",  newOtaPass,    &otaPass  },
        };

        bool anyChange = false;
        for (const Field& f : fields) {
            if (f.value != nullptr && f.value[0] != '\0') anyChange = true;
        }
        if (!anyChange) return true;  // Nothing to change

        Preferences prefs;
        if (!prefs.begin(PREF_NAMESPACE, false)) {
            Serial.println("[CFG] ERROR: NVS open failed; configuration not saved");
            return false;
        }
        Serial.print("[CFG] Updated:");
        for (const Field& f : fields) {
            if (f.value != nullptr && f.value[0] != '\0') {
                prefs.putString(f.key, f.value);
                *f.cache = f.value;
                Serial.printf(" %s", f.key);
            }
        }
        prefs.end();
        Serial.println();
        return true;
    }
}
