#include "wifi_provisioning.h"
#include "leds.h"
#include "config.h"
#include "device_config.h"
#include "touch.h"
#include <ArduinoJson.h>

namespace WifiProv {

    // Forward declarations for private functions
    static void startPortal();

    // =====================================================
    // Constants & Globals
    // =====================================================
    static const char* PREF_NAMESPACE = "net";

    static Preferences prefs;
    static WebServer server(80);
    static DNSServer dnsServer;

    static ProvState currentState = PROV_BOOT;
    static unsigned long connectStartTime = 0;

    // Cached credentials so we can transparently reconnect if WiFi drops.
    static String savedSsid;
    static String savedPass;

    // Paint the yellow "connecting" status only on the first attempt after
    // boot; later retries stay quiet so the lamp keeps showing its color.
    static bool firstConnectAttempt = true;

    // Portal-with-saved-creds fallback: retry the saved network periodically
    // so a transient outage (router reboot) doesn't strand the lamp in the
    // portal until someone power-cycles it. Use of the setup page defers the
    // retry; see notePortalUse().
    static unsigned long portalWaitStart = 0;
    static unsigned long portalWaitMs = 0;

    // server.on() appends handlers on every call; register routes only once
    // even though the portal may start/stop repeatedly during retry cycles.
    static bool routesConfigured = false;

    // Live credential test (PROV_TESTING): the portal stays up in AP+STA
    // while we try the submitted network, so the page can report the result.
    enum TestPhase { TEST_NONE, TEST_RUNNING, TEST_OK, TEST_FAIL };
    static TestPhase testPhase = TEST_NONE;
    static String pendingSsid;
    static String pendingPass;
    static unsigned long testStartTime = 0;
    static unsigned long testOkTime = 0;  // success time; reboot a few seconds later

    // HTML Content. Submission goes through fetch() so the page stays loaded:
    // the device live-tests the WiFi credentials while the page polls /status,
    // and a wrong password is reported inline with the form still filled in.
    static const char* HTML_PAGE = R"HTML(
<!DOCTYPE html><html><head><meta name="viewport" content="width=device-width, initial-scale=1">
<style>body{font-family:sans-serif;padding:20px;background:#222;color:#fff}
input,select,button{width:100%;padding:10px;margin:10px 0;box-sizing:border-box;border-radius:4px;border:1px solid #555;background:#444;color:#fff}
button{background:#007bff;border:none;cursor:pointer;font-weight:bold}
button:hover{background:#0056b3}
button:disabled{background:#555;cursor:default}
.card{background:#333;padding:20px;border-radius:8px;max-width:400px;margin:0 auto;box-shadow:0 4px 6px rgba(0,0,0,0.3)}
h2{margin-top:0;text-align:center;color:#007bff}
h3{margin:20px 0 0;padding-top:15px;border-top:1px solid #555;color:#aaa;font-size:0.95em}
#status{text-align:center;margin-top:10px;color:#aaa;font-size:0.9em}
</style></head><body><div class="card">
<h2>LumaLight Setup</h2>
<form id="f">
<label>Network Name (SSID)</label>
<select id="ssid" name="ssid" onchange="document.getElementById('custom_ssid').value=this.value">
<option value="">Scanning...</option>
</select>
<input type="text" id="custom_ssid" name="custom_ssid" placeholder="Or type SSID manually">
<label>Password</label>
<input type="password" name="pass" placeholder="WiFi Password">
<h3>Lamp Identity (optional)</h3>
<label>Lamp Name</label>
<input type="text" id="dev_name" name="dev_name" placeholder="e.g. Living-Room-Lamp" pattern="[A-Za-z0-9_-]{1,32}" title="Letters, numbers, - and _ only (max 32)">
<label>Pair ID (same on every lamp that syncs)</label>
<input type="text" id="pair_id" name="pair_id" placeholder="e.g. our-lamps" pattern="[A-Za-z0-9_-]{1,32}" title="Letters, numbers, - and _ only (max 32)">
<h3>Sync &amp; Updates (optional)</h3>
<label>MQTT Broker</label>
<input type="text" id="mqtt_host" name="mqtt_host" placeholder="xxxx.s1.eu.hivemq.cloud">
<label>MQTT Username</label>
<input type="text" id="mqtt_user" name="mqtt_user" placeholder="Not set">
<label>MQTT Password</label>
<input type="password" id="mqtt_pass" name="mqtt_pass" placeholder="Not set">
<label>Update (OTA) Password</label>
<input type="password" id="ota_pass" name="ota_pass" placeholder="Not set">
<button type="submit" id="btn">Save & Connect</button>
</form>
<div id="status"></div>
<script>
const $=id=>document.getElementById(id);
function setStatus(t){$('status').innerText=t;}
// Tell the lamp someone is typing, so it doesn't close the portal to retry WiFi
let lastPing=0;
document.addEventListener('input',()=>{
  if(Date.now()-lastPing>10000){lastPing=Date.now();fetch('/status').catch(e=>{});}
});
function resetBtn(){$('btn').disabled=false;$('btn').innerText='Save & Connect';}
fetch('/config').then(r=>r.json()).then(c=>{
  if(c.device)$('dev_name').placeholder='Current: '+c.device;
  if(c.pair)$('pair_id').placeholder='Current: '+c.pair;
  if(c.host)$('mqtt_host').placeholder='Current: '+c.host;
  const keep='Set - leave blank to keep';
  if(c.user_set)$('mqtt_user').placeholder=keep;
  if(c.pass_set)$('mqtt_pass').placeholder=keep;
  if(c.ota_set)$('ota_pass').placeholder=keep;
}).catch(e=>{});
let scanTries=0;
function loadNetworks(){
  fetch('/scan').then(r=>r.json()).then(data=>{
    if(data.length>0){
      const sel=$('ssid');
      sel.innerHTML='<option value="">Select Network...</option>';
      data.forEach(n=>{
        let opt=document.createElement('option');
        opt.value=n.ssid;
        opt.text=`${n.ssid} (${n.rssi}dBm)`;
        sel.appendChild(opt);
      });
      setStatus(`Found ${data.length} networks`);
    }else if(++scanTries<12){
      setStatus('Scanning for networks...');
      setTimeout(loadNetworks,1500);
    }else{
      setStatus('No networks found - refresh to rescan');
    }
  }).catch(e=>{
    if(++scanTries<12){setTimeout(loadNetworks,1500);}
    else{setStatus('Scan failed - refresh to retry');}
  });
}
loadNetworks();
function pollStatus(){
  fetch('/status').then(r=>r.json()).then(d=>{
    if(d.phase==='ok'){
      setStatus('Connected! The lamp is restarting - reconnect your phone to your normal WiFi.');
    }else if(d.phase==='fail'){
      setStatus('Could not connect - check the WiFi password and try again.');
      resetBtn();
    }else{
      setTimeout(pollStatus,1000);
    }
  }).catch(e=>setTimeout(pollStatus,1500));
}
$('f').addEventListener('submit',e=>{
  e.preventDefault();
  $('btn').disabled=true;$('btn').innerText='Saving...';
  fetch('/save',{method:'POST',body:new URLSearchParams(new FormData($('f')))})
  .then(r=>{
    if(!r.ok)return r.text().then(t=>{throw new Error(t||('HTTP '+r.status))});
    return r.json();
  })
  .then(d=>{
    if(d.testing){
      setStatus('Trying to connect... this can take up to 20 seconds. If this page stops responding, reconnect to the LumaLight-SETUP network.');
      setTimeout(pollStatus,2000);
    }else{
      setStatus('Saved! The lamp is rebooting.');
    }
  })
  .catch(err=>{
    setStatus('Error: '+err.message);
    resetBtn();
  });
});
</script></div></body></html>
)HTML";

    // =====================================================
    // Private Helper Functions
    // =====================================================

    static void updateLeds() {
        switch (currentState) {
            case PROV_CONNECTING:
                // Static yellow on the initial connect only; quiet on retries
                // (the main app keeps showing the color + offline pulse then).
                if (firstConnectAttempt) {
                    Leds::setAll(255, 200, 0);
                    Leds::update();
                }
                break;
            case PROV_PORTAL:
                // Steady purple for first-time setup. The fallback portal
                // (saved creds exist) leaves the LEDs to the main app.
                if (savedSsid.length() == 0) {
                    Leds::setAll(128, 0, 128);
                    Leds::update();
                }
                break;
            case PROV_CONNECTED:
                // Handled by main app (usually off or last color)
                break;
            default:
                break;
        }
    }

    // Someone is using the setup page: hold off WiFi retries for a while. Only
    // for requests made by the page's script. Phones load "/" by themselves to
    // probe for a captive portal, which must not keep the lamp offline.
    static void notePortalUse() {
        portalWaitStart = millis();
        portalWaitMs = WIFI_PORTAL_IN_USE_MS;
    }

    static void handleRoot() {
        server.send(200, "text/html", HTML_PAGE);
    }

    static void handleScan() {
        notePortalUse();
        int n = WiFi.scanComplete();
        if (n == -2) {
            // Scan not triggered yet, trigger it
            WiFi.scanNetworks(true);
            server.send(200, "application/json", "[]");
        } else if (n == -1) {
            // Scan in progress
            server.send(200, "application/json", "[]");
        } else {
            // Scan done - build with ArduinoJson so SSIDs with quotes/backslashes
            // are escaped instead of producing malformed JSON.
            JsonDocument doc;
            JsonArray arr = doc.to<JsonArray>();
            for (int i = 0; i < n; ++i) {
                JsonObject net = arr.add<JsonObject>();
                net["ssid"] = WiFi.SSID(i);
                net["rssi"] = WiFi.RSSI(i);
            }
            String json;
            serializeJson(doc, json);
            server.send(200, "application/json", json);
            WiFi.scanDelete(); // Clean up
        }
    }

    // Lamp name / pair ID feed MQTT topics and the hostname, so restrict to
    // safe characters (no '/', '+', '#', spaces, quotes...).
    static bool isValidIdField(const String& s) {
        for (size_t i = 0; i < s.length(); ++i) {
            char c = s[i];
            if (!isalnum((unsigned char)c) && c != '-' && c != '_') return false;
        }
        return true;
    }

    static void handleSave() {
        notePortalUse();

        // First-time setup is open, but a lamp that is already set up only
        // accepts changes from someone who can touch it.
        if (savedSsid.length() > 0 && !Touch::touchedWithin(PORTAL_TOUCH_CONFIRM_MS)) {
            server.send(403, "text/plain", "Tap the lamp to confirm it's you, then press Save again within a minute");
            return;
        }

        String ssid = server.arg("custom_ssid");
        if (ssid.length() == 0) ssid = server.arg("ssid");
        String pass = server.arg("pass");
        String newName = server.arg("dev_name");
        String newPair = server.arg("pair_id");
        String newHost = server.arg("mqtt_host");
        String mqttUser = server.arg("mqtt_user");
        String mqttPass = server.arg("mqtt_pass");
        String otaPass = server.arg("ota_pass");

        // 802.11 limits for SSID/passphrase; sane bounds for the rest.
        if (ssid.length() > 32 || pass.length() > 64 ||
            newName.length() > 32 || newPair.length() > 32 || newHost.length() > 64 ||
            mqttUser.length() > 64 || mqttPass.length() > 64 || otaPass.length() > 64) {
            server.send(400, "text/plain", "A field exceeds the maximum length");
            return;
        }
        if (!isValidIdField(newName) || !isValidIdField(newPair)) {
            server.send(400, "text/plain", "Lamp name and pair ID may only use letters, numbers, - and _");
            return;
        }
        if (newHost.indexOf(' ') >= 0) {
            server.send(400, "text/plain", "Broker hostname must not contain spaces");
            return;
        }

        // A new SSID is required for first-time setup; in the fallback portal
        // (saved creds exist) a blank SSID means "keep the current network",
        // so identity/sync settings can be updated on their own.
        bool haveNewSsid = ssid.length() > 0;
        if (!haveNewSsid && savedSsid.length() == 0) {
            server.send(400, "text/plain", "SSID missing");
            return;
        }

        // Save identity/broker/credentials first (blank fields keep current
        // values) so a WiFi failure below doesn't lose them.
        if (!DeviceConfig::save(newName.c_str(), newPair.c_str(), newHost.c_str(),
                                mqttUser.c_str(), mqttPass.c_str(), otaPass.c_str())) {
            server.send(500, "text/plain", "Storage error; please retry");
            return;
        }

        if (haveNewSsid) {
            // Live-test the credentials before persisting: keep the AP and
            // portal up (AP+STA) while trying to join; the page polls /status
            // for the verdict. NVS write happens in loop() on success only.
            pendingSsid = ssid;
            pendingPass = pass;
            Serial.printf("[Prov] Testing creds: SSID='%s'\n", ssid.c_str());

            server.send(200, "application/json", "{\"testing\":true}");

            WiFi.mode(WIFI_AP_STA);
            WiFi.setHostname(DeviceConfig::deviceName());
            WiFi.begin(pendingSsid.c_str(), pendingPass.c_str());
            currentState = PROV_TESTING;
            testPhase = TEST_RUNNING;
            testStartTime = millis();
        } else {
            // Identity/sync-only update: no WiFi to test; reboot to apply.
            server.send(200, "application/json", "{\"testing\":false}");
            delay(1000); // Give time for response to flush
            ESP.restart();
        }
    }

    // Current non-secret configuration, so the setup page can show what the
    // lamp already has (secrets are reported only as set/not-set).
    static void handleConfig() {
        notePortalUse();
        JsonDocument doc;
        doc["device"] = DeviceConfig::deviceName();
        doc["pair"] = DeviceConfig::pairId();
        doc["host"] = DeviceConfig::mqttHost();
        doc["user_set"] = strlen(DeviceConfig::mqttUsername()) > 0;
        doc["pass_set"] = strlen(DeviceConfig::mqttPassword()) > 0;
        doc["ota_set"] = DeviceConfig::hasOtaPassword();
        String json;
        serializeJson(doc, json);
        server.send(200, "application/json", json);
    }

    static void handleStatus() {
        notePortalUse();
        JsonDocument doc;
        const char* phase = "idle";
        switch (testPhase) {
            case TEST_RUNNING: phase = "testing"; break;
            case TEST_OK:      phase = "ok";      break;
            case TEST_FAIL:    phase = "fail";    break;
            default: break;
        }
        doc["phase"] = phase;
        doc["ip"] = WiFi.localIP().toString();
        String json;
        serializeJson(doc, json);
        server.send(200, "application/json", json);
    }

    static void startConnecting() {
        WiFi.mode(WIFI_STA);
        WiFi.setHostname(DeviceConfig::deviceName());
        WiFi.begin(savedSsid.c_str(), savedPass.c_str());

        currentState = PROV_CONNECTING;
        connectStartTime = millis();
        updateLeds();
    }

    // =====================================================
    // Public API
    // =====================================================

    void begin() {
        Serial.println("[Prov] Begin");

        // Keep the WiFi library from saving its own copy of the credentials in
        // flash. Must come before any other WiFi call.
        WiFi.persistent(false);

        // Load creds
        String ssid = "";
        String pass = "";
        if (prefs.begin(PREF_NAMESPACE, true)) { // Read-only
            ssid = prefs.getString("ssid", "");
            pass = prefs.getString("pass", "");
            prefs.end();
        } else {
            Serial.println("[Prov] NVS open failed (no saved creds yet?); starting portal");
        }

        // Check if we have valid creds
        if (ssid.length() > 0) {
            Serial.printf("[Prov] Found saved creds for '%s'. Connecting...\n", ssid.c_str());

            savedSsid = ssid;
            savedPass = pass;

            startConnecting();
        } else {
            Serial.println("[Prov] No saved creds. Starting Portal.");
            startPortal();
        }
    }

    static void startPortal() {
        currentState = PROV_PORTAL;
        portalWaitStart = millis();
        portalWaitMs = WIFI_PORTAL_RETRY_MS;

        WiFi.mode(WIFI_AP);

        // Create unique SSID based on MAC
        uint8_t mac[6];
        WiFi.macAddress(mac);
        char apSSID[32];
        snprintf(apSSID, sizeof(apSSID), "LumaLight-SETUP-%02X%02X", mac[4], mac[5]);

        Serial.printf("[Prov] Starting AP: %s (password: %s)\n", apSSID, PROV_AP_PASSWORD);
        WiFi.softAP(apSSID, PROV_AP_PASSWORD); // WPA2-protected so the WiFi password isn't typed over an open network

        // DNS Server for captive portal (redirect all to AP IP)
        dnsServer.setErrorReplyCode(DNSReplyCode::NoError);
        dnsServer.start(53, "*", WiFi.softAPIP());

        // Web Server (routes registered once; see routesConfigured)
        if (!routesConfigured) {
            routesConfigured = true;
            server.on("/", HTTP_GET, handleRoot);
            server.on("/scan", HTTP_GET, handleScan);
            server.on("/save", HTTP_POST, handleSave);
            server.on("/status", HTTP_GET, handleStatus);
            server.on("/config", HTTP_GET, handleConfig);

            // Captive portal catch-all
            server.onNotFound([]() {
                server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
                server.send(302, "text/plain", "");
            });
        }

        server.begin();

        // Trigger initial scan
        WiFi.scanNetworks(true);

        updateLeds();
    }

    static void stopPortal() {
        server.stop();
        dnsServer.stop();
        WiFi.softAPdisconnect(true);
    }

    void loop() {
        if (currentState == PROV_CONNECTING) {
            if (WiFi.status() == WL_CONNECTED) {
                Serial.printf("[Prov] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
                currentState = PROV_CONNECTED;

                // Flash green on the first successful connect after boot; on
                // silent retries just let the main app take over the LEDs.
                if (firstConnectAttempt) {
                    Leds::setAll(0, 255, 0);
                    Leds::update();
                    delay(500);
                    Leds::setAll(0, 0, 0);
                    Leds::update();
                }
                firstConnectAttempt = false;
            } else if (millis() - connectStartTime > WIFI_CONNECT_TIMEOUT_MS) {
                Serial.println("[Prov] Connection timed out. Switching to Portal Mode.");
                firstConnectAttempt = false;
                WiFi.disconnect(); // Explicitly stop trying to connect
                startPortal();
            }
        }
        else if (currentState == PROV_PORTAL) {
            dnsServer.processNextRequest();
            server.handleClient();

            // Fallback portal (saved creds exist): periodically retry the
            // saved network so the lamp recovers on its own after a router
            // reboot. Waits longer if someone recently used the portal page,
            // so an active re-setup isn't interrupted.
            if (savedSsid.length() > 0 &&
                millis() - portalWaitStart >= portalWaitMs) {
                Serial.printf("[Prov] Retrying saved network '%s'...\n", savedSsid.c_str());
                stopPortal();
                startConnecting();
            }
        }
        else if (currentState == PROV_TESTING) {
            // Keep the portal responsive so the page can poll /status
            dnsServer.processNextRequest();
            server.handleClient();

            if (testPhase == TEST_RUNNING) {
                if (WiFi.status() == WL_CONNECTED) {
                    // Credentials verified - NOW persist them
                    if (prefs.begin(PREF_NAMESPACE, false)) {
                        prefs.putString("ssid", pendingSsid);
                        prefs.putString("pass", pendingPass);
                        prefs.end();
                        testPhase = TEST_OK;
                        testOkTime = millis();
                        Serial.println("[Prov] Test OK - credentials saved. Rebooting shortly...");
                    } else {
                        Serial.println("[Prov] ERROR: NVS open failed; credentials not saved");
                        WiFi.disconnect();
                        testPhase = TEST_FAIL;
                        currentState = PROV_PORTAL;
                        notePortalUse();
                    }
                } else if (millis() - testStartTime > WIFI_CONNECT_TIMEOUT_MS) {
                    Serial.println("[Prov] Test connect failed. Back to portal.");
                    WiFi.disconnect();
                    testPhase = TEST_FAIL;
                    currentState = PROV_PORTAL;
                    notePortalUse();
                }
            } else if (testPhase == TEST_OK && millis() - testOkTime >= 4000) {
                // Grace period so the page can display the success message
                ESP.restart();
            }
        }
        else if (currentState == PROV_CONNECTED) {
            // We were connected; if WiFi dropped, fall back to CONNECTING and
            // re-issue WiFi.begin() so we re-establish the link (the SDK also
            // auto-reconnects, but this makes recovery explicit and observable).
            if (WiFi.status() != WL_CONNECTED && savedSsid.length() > 0) {
                Serial.println("[Prov] WiFi connection lost. Reconnecting...");
                startConnecting();
            }
        }
    }

    bool isConnected() {
        return (currentState == PROV_CONNECTED && WiFi.status() == WL_CONNECTED);
    }

    bool inPortalMode() {
        return (currentState == PROV_PORTAL || currentState == PROV_TESTING);
    }

    bool isConnecting() {
        return (currentState == PROV_CONNECTING);
    }

    bool hasSavedCreds() {
        return savedSsid.length() > 0;
    }

    void refreshLeds() {
        updateLeds();
    }

    void clearCreds() {
        Serial.println("[Prov] Clearing saved credentials and rebooting.");
        if (prefs.begin(PREF_NAMESPACE, false)) {
            prefs.clear();
            prefs.end();
        } else {
            Serial.println("[Prov] ERROR: NVS open failed; could not clear credentials");
        }

        // Earlier firmware let the WiFi library keep its own copy; erase it too.
        if (prefs.begin("nvs.net80211", false)) {
            prefs.clear();
            prefs.end();
        }

        // Visual feedback for clearing
        Leds::setAll(0, 0, 255); Leds::update(); delay(150);
        Leds::setAll(0, 0, 0);   Leds::update(); delay(150);
        Leds::setAll(0, 0, 255); Leds::update(); delay(150);
        Leds::setAll(0, 0, 0);   Leds::update(); delay(150);
        Leds::setAll(0, 0, 255); Leds::update(); delay(150);

        ESP.restart();
    }

} // namespace WifiProv
