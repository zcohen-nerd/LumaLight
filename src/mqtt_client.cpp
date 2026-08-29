/**
 * =============================================================================
 * LumaLight MQTT Client Implementation
 * =============================================================================
 * 
 * Secure MQTT communication with HiveMQ Cloud using TLS.
 * Provides color synchronization between paired lamps and heartbeat monitoring.
 * 
 * =============================================================================
 */

#include "mqtt_client.h"
#include "config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "wifi_provisioning.h"
#include "device_config.h"

namespace Mqtt {

    // =========================================================================
    // Let's Encrypt Root CA Certificate (ISRG Root X1)
    // Valid until 2035. Used by HiveMQ Cloud.
    // =========================================================================
    static const char* ROOT_CA PROGMEM = R"EOF(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)EOF";

    // =========================================================================
    // Internal State
    // =========================================================================
    static WiFiClientSecure wifiClient;
    static PubSubClient mqttClient(wifiClient);
    
    // Topics (built at runtime)
    static char topicColor[64];         // lumalight/<PAIR_ID>/color
    static char topicStatus[64];        // lumalight/<DEVICE_ID>/status
    
    // Timing
    static unsigned long lastReconnectAttempt = 0;
    static unsigned long lastHeartbeat = 0;
    
    // Client ID (unique per device)
    static char clientId[48];

    // Last-Will payload published (retained) by the broker if we drop unexpectedly
    static char willPayload[96];
    
    // Connection state tracking
    static bool wasConnected = false;

    // Handler for colors received from the paired lamp (set by main.cpp)
    static ColorCallback colorCallback = nullptr;

    // =========================================================================
    // Forward Declarations
    // =========================================================================
    static void onMessage(char* topic, byte* payload, unsigned int length);
    static bool reconnect();
    static void publishHeartbeat();

    // =========================================================================
    // MQTT Message Callback
    // =========================================================================
    static void onMessage(char* topic, byte* payload, unsigned int length) {
        // Safety check
        if (payload == nullptr || length == 0) {
            Serial.println("[MQTT] Received empty payload, ignoring");
            return;
        }

        if (colorCallback == nullptr) {
            return;  // No handler registered yet
        }

        // Null-terminate the payload for string operations
        char msg[MQTT_BUFFER_SIZE];
        size_t copyLen = (length < sizeof(msg) - 1) ? length : sizeof(msg) - 1;
        memcpy(msg, payload, copyLen);
        msg[copyLen] = '\0';
        
        Serial.printf("[MQTT] Received on %s: %s\n", topic, msg);
        
        // Parse JSON using ArduinoJson
        JsonDocument doc;
        DeserializationError error = deserializeJson(doc, msg);
        
        if (error) {
            Serial.printf("[MQTT] JSON parse error: %s\n", error.c_str());
            return;
        }
        
        // Check if this message is from ourselves (echo suppression)
        const char* source = doc["source"] | "";
        if (strcmp(source, DeviceConfig::deviceName()) == 0) {
            Serial.println("[MQTT] Ignoring own message (echo)");
            return;
        }
        
        // Extract and validate color values
        if (!doc["r"].is<int>() || !doc["g"].is<int>() || !doc["b"].is<int>()) {
            Serial.println("[MQTT] Missing color fields in message");
            return;
        }
        
        int r = doc["r"] | -1;
        int g = doc["g"] | -1;
        int b = doc["b"] | -1;
        
        if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) {
            Serial.println("[MQTT] Invalid color values (out of range)");
            return;
        }

        // Optional mode index so the receiver can track/persist the sender's
        // mode (kept optional for compatibility with older payloads).
        int modeIndex = -1;
        if (doc["mode"].is<int>()) {
            int m = doc["mode"];
            if (m >= 0 && m < COLOR_MODE_COUNT) {
                modeIndex = m;
            }
        }

        Serial.printf("[MQTT] Applying color from %s: R=%d, G=%d, B=%d (mode=%d)\n",
                      source, r, g, b, modeIndex);

        colorCallback(modeIndex, (uint8_t)r, (uint8_t)g, (uint8_t)b);
    }

    // =========================================================================
    // Non-blocking Reconnect
    // =========================================================================
    static bool reconnect() {
        if (mqttClient.connected()) {
            Serial.println("[MQTT] Already connected");
            return true;
        }
        
        unsigned long now = millis();
        if (now - lastReconnectAttempt < MQTT_RECONNECT_MS) {
            return false;  // Not time to retry yet
        }
        lastReconnectAttempt = now;
        
        Serial.println("[MQTT] ========================================");
        Serial.printf("[MQTT] Attempting connection...\n");
        Serial.printf("[MQTT]   Host: %s:%d\n", DeviceConfig::mqttHost(), MQTT_PORT);
        Serial.printf("[MQTT]   Client ID: %s\n", clientId);
        Serial.printf("[MQTT]   Username: %s\n", DeviceConfig::mqttUsername());
        Serial.printf("[MQTT]   Color Topic: %s\n", topicColor);
        Serial.printf("[MQTT]   Status Topic: %s\n", topicStatus);

        // Attempt connection with username/password and a retained Last-Will so
        // the broker marks us offline if we drop without a clean disconnect.
        bool connected = mqttClient.connect(clientId,
                                            DeviceConfig::mqttUsername(), DeviceConfig::mqttPassword(),
                                            topicStatus, 0, true, willPayload);
        Serial.printf("[MQTT] Connection attempt result: %s\n", connected ? "SUCCESS" : "FAILED");
        
        if (connected) {
            Serial.println("[MQTT] ✓ Connected to broker!");

            // Subscribe to color topic. The broker immediately delivers the
            // retained color message (if any), which re-syncs this lamp to
            // the pair's last color after a reboot.
            Serial.printf("[MQTT] Subscribing to: %s\n", topicColor);
            if (mqttClient.subscribe(topicColor)) {
                Serial.println("[MQTT] ✓ Subscribed successfully");
            } else {
                Serial.println("[MQTT] ✗ Subscribe FAILED!");
            }
            
            // Publish online status
            Serial.println("[MQTT] Publishing heartbeat...");
            publishHeartbeat();
            Serial.println("[MQTT] ========================================");
            
            return true;
        } else {
            int state = mqttClient.state();
            Serial.printf("[MQTT] ✗ Connection FAILED, state=%d ", state);
            
            // Decode error state
            switch (state) {
                case -4: Serial.println("(TIMEOUT)"); break;
                case -3: Serial.println("(CONNECTION_LOST)"); break;
                case -2: Serial.println("(CONNECT_FAILED)"); break;
                case -1: Serial.println("(DISCONNECTED)"); break;
                case  1: Serial.println("(BAD_PROTOCOL)"); break;
                case  2: Serial.println("(BAD_CLIENT_ID)"); break;
                case  3: Serial.println("(UNAVAILABLE)"); break;
                case  4: Serial.println("(BAD_CREDENTIALS)"); break;
                case  5: Serial.println("(UNAUTHORIZED)"); break;
                default: Serial.println("(UNKNOWN)"); break;
            }
            Serial.println("[MQTT] ========================================");
            return false;
        }
    }

    // =========================================================================
    // Heartbeat Publishing
    // =========================================================================
    static void publishHeartbeat() {
        if (!mqttClient.connected()) return;
        
        // Build heartbeat JSON
        JsonDocument doc;
        doc["device"] = DeviceConfig::deviceName();
        doc["pair"] = DeviceConfig::pairId();
        doc["version"] = LUMALIGHT_VERSION;
        doc["uptime"] = millis() / 1000;
        doc["rssi"] = WiFi.RSSI();
        doc["heap"] = ESP.getFreeHeap();
        doc["status"] = "online";
        
        char payload[MQTT_BUFFER_SIZE];
        serializeJson(doc, payload, sizeof(payload));
        
        // Retained so a subscriber joining later sees current presence, and so the
        // online status overwrites a retained "offline" Last-Will after reconnect.
        if (mqttClient.publish(topicStatus, payload, true)) {
            Serial.printf("[MQTT] Heartbeat sent to %s\n", topicStatus);
        }
    }

    // =========================================================================
    // Public API
    // =========================================================================
    
    void init() {
        Serial.println("[MQTT] Initializing...");
        Serial.printf("[MQTT] Version: %s\n", LUMALIGHT_VERSION);
        
        // Build topics from the runtime configuration
        snprintf(topicColor, sizeof(topicColor), "lumalight/%s/color", DeviceConfig::pairId());
        snprintf(topicStatus, sizeof(topicStatus), "lumalight/%s/status", DeviceConfig::deviceName());

        // Build unique client ID using MAC
        snprintf(clientId, sizeof(clientId), "luma-%s-%08X",
                 DeviceConfig::deviceName(), (uint32_t)ESP.getEfuseMac());

        // Build the Last-Will payload (published retained by the broker on unexpected drop)
        snprintf(willPayload, sizeof(willPayload),
                 "{\"device\":\"%s\",\"status\":\"offline\"}", DeviceConfig::deviceName());

        Serial.printf("[MQTT] Device: %s | Pair: %s\n",
                      DeviceConfig::deviceName(), DeviceConfig::pairId());
        Serial.printf("[MQTT] Client ID: %s\n", clientId);
        Serial.printf("[MQTT] Color Topic: %s\n", topicColor);
        Serial.printf("[MQTT] Status Topic: %s\n", topicStatus);
        Serial.printf("[MQTT] Broker: %s:%d\n", DeviceConfig::mqttHost(), MQTT_PORT);

        // Configure TLS with root CA
        wifiClient.setCACert(ROOT_CA);
        // Cap the TLS handshake so a wedged broker can't stall the main loop
        // (touch/animations) for long during reconnect attempts.
        wifiClient.setHandshakeTimeout(10);

        // Configure MQTT client. PubSubClient keeps the host POINTER (no
        // copy), so it must be the stable DeviceConfig-owned string.
        mqttClient.setServer(DeviceConfig::mqttHost(), MQTT_PORT);
        mqttClient.setCallback(onMessage);
        mqttClient.setBufferSize(MQTT_BUFFER_SIZE);
        
        Serial.println("[MQTT] Initialized (will connect when WiFi is ready)");
    }
    
    void loop() {
        // Don't attempt MQTT if WiFi is not connected
        if (!WifiProv::isConnected()) {
            wasConnected = false;
            return;
        }
        
        // Without a broker, pair ID, and credentials there is nothing to
        // connect to; stay quiet (no TLS attempts every few seconds) until
        // provisioned via the setup portal.
        if (!DeviceConfig::hasMqttConfig()) {
            static bool warnedNoCreds = false;
            if (!warnedNoCreds) {
                warnedNoCreds = true;
                Serial.println("[MQTT] Sync not configured (needs broker, pair ID, and credentials) - set via the setup portal");
            }
            return;
        }

        // Handle reconnection (non-blocking)
        if (!mqttClient.connected()) {
            if (wasConnected) {
                Serial.println("[MQTT] Connection lost, will attempt reconnect...");
                wasConnected = false;
            }
            reconnect();
            return;
        }
        
        // Track connection state
        if (!wasConnected) {
            wasConnected = true;
        }
        
        // Process incoming messages
        mqttClient.loop();
        
        // Periodic heartbeat
        unsigned long now = millis();
        if (now - lastHeartbeat >= MQTT_HEARTBEAT_MS) {
            lastHeartbeat = now;
            publishHeartbeat();
        }
    }
    
    void setColorCallback(ColorCallback cb) {
        colorCallback = cb;
    }

    void publishColor(uint8_t mode, uint8_t r, uint8_t g, uint8_t b) {
        if (!mqttClient.connected()) {
            Serial.println("[MQTT] Cannot publish - not connected");
            return;
        }

        // Build JSON payload using ArduinoJson
        JsonDocument doc;
        doc["mode"] = mode;
        doc["r"] = r;
        doc["g"] = g;
        doc["b"] = b;
        doc["source"] = DeviceConfig::deviceName();

        char payload[128];
        serializeJson(doc, payload, sizeof(payload));
        
        Serial.printf("[MQTT] Publishing to %s: %s\n", topicColor, payload);

        // Retained so a paired lamp that joins later syncs to the last color
        // without needing a live publish.
        if (mqttClient.publish(topicColor, payload, true)) {
            Serial.println("[MQTT] Publish successful");
        } else {
            Serial.println("[MQTT] Publish failed");
        }
    }
    
    bool isConnected() {
        return mqttClient.connected();
    }
}
