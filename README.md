# LumaLight Telepresence Lamp

An ESP32-based lamp that syncs colors with a paired lamp over MQTT. Change the color on one lamp and the other follows — a quiet way to say "I'm thinking of you" across any distance. Build one for yourself and one for someone you love.

**No code editing required.** Flash the stock firmware, then configure everything — WiFi, lamp name, pairing, MQTT broker, update password — from your phone through the lamp's own setup page.

Firmware version: see `LUMALIGHT_VERSION` in [include/config.h](include/config.h).

## How It Works

Lamps that share a *pair ID* and MQTT broker sync with each other. Tapping one lamp publishes its color to `lumalight/<pair id>/color` (retained); every other lamp on that pair applies it with an arrival animation and remembers it across reboots. Traffic goes over TLS through any MQTT broker with a Let's Encrypt certificate — the free [HiveMQ Cloud](https://www.hivemq.com/mqtt-cloud-broker/) tier works out of the box.

## Hardware

| Component | Specification            | GPIO   |
|-----------|--------------------------|--------|
| MCU       | ESP32-DevKitC            | —      |
| LEDs      | WS2812B, 48 pixels       | GPIO5  |
| Touch     | Capacitive touch pad     | GPIO27 |
| Power     | 5V 3A recommended        | —      |
| LDR       | Light sensor (future)    | GPIO34 |

LED ring layout (concentric):

```
Outer ring: LEDs 0–23  (24 LEDs)
Mid ring:   LEDs 24–39 (16 LEDs)
Inner ring: LEDs 40–47 (8 LEDs)
```

Pin assignments, LED counts, and touch thresholds are in [include/config.h](include/config.h) if your build differs.

## Quick Start

### 1. Flash the firmware

With [PlatformIO](https://platformio.org/) installed:

```bash
pio run -e esp32dev --target upload
```

The platform is pinned (`espressif32 @ 6.12.0`, Arduino core 2.0.17) — the touch driver and its calibration depend on this core, so don't unpin casually.

### 2. Create an MQTT broker (once per pair)

1. Sign up for a free HiveMQ Cloud cluster.
2. Note the cluster URL (looks like `xxxx.s1.eu.hivemq.cloud`).
3. Create a username + password under *Access Management*.

Both lamps use the same cluster and credentials.

### 3. Set up each lamp from your phone

1. Power the lamp on — it glows purple when unconfigured.
2. Join the WiFi network `LumaLight-SETUP-XXXX` (password: `lumalight`).
3. The setup page opens automatically (or browse to `192.168.4.1`).
4. Fill in:
   - **WiFi** — pick your network, enter the password.
   - **Lamp Name** — unique per lamp (e.g. `Living-Room-Lamp`). Defaults to `Luma-XXXX`.
   - **Pair ID** — the same on every lamp that should sync (e.g. `our-lamps`).
   - **MQTT Broker / Username / Password** — from step 2.
   - **Update (OTA) Password** — pick one; needed later for wireless firmware updates.
5. Tap **Save & Connect**. The lamp tests the WiFi connection while you watch — the page reports *Connected!* or *Could not connect — check the WiFi password* with your entries kept for retry.

The page shows the lamp's current values, and blank fields keep them — so you can re-run setup any time to change just one thing. Without MQTT settings the lamp works standalone (no sync); without an OTA password, wireless updates stay disabled.

## Controls

| Gesture | Action |
|---------|--------|
| Single tap | Next color (15 colors, cycles) |
| Double tap (within 400ms) | Cycle brightness: 22 → 44 → 66 → 88 (of 255) |
| Hold 5 seconds, let go when the lamp blinks blue | Clear WiFi credentials and reboot into setup mode |

Holding past 8 seconds cancels the reset, so something resting on the lamp can't clear its WiFi.

Touch works with or without WiFi; it's only disabled during first-time setup. Color and brightness persist across reboots. Clearing WiFi does **not** clear the lamp's name, pairing, or MQTT settings — hand the lamp to a friend and they only re-enter WiFi.

Colors: warm orange, cyan, magenta, red, lime green, blue, yellow, white, coral, mint green, violet, teal, hot pink, amber, royal blue.

## Status Lights

| Light | Meaning |
|-------|---------|
| Steady yellow for ~2s at power-on | Reset window — press and HOLD the BOOT button now to clear WiFi credentials (blue flashes confirm) |
| Yellow after the reset window | First connection attempt in progress |
| Green flash | WiFi connected |
| Steady purple | First-time setup mode |
| Blinking blue while holding | Let go now to clear WiFi credentials |
| Red pulse on the inner ring | Offline: no WiFi, or the sync server has been unreachable for 30 seconds. The lamp still works locally and reconnects automatically |
| Blue, then cyan brightening | OTA firmware update in progress |
| Green / red after OTA | Update succeeded / failed (red clears after 3 seconds) |

## Offline Behavior

- Colors picked while offline are sent when the lamp reconnects (only the latest one). If both lamps changed while apart, the last one to reconnect wins.
- WiFi drops show the inner-ring red pulse; touch keeps working and the lamp reconnects on its own.
- If reconnection fails (router rebooting, moved houses), the lamp opens its setup AP as a fallback while retrying the saved network every 60 seconds — it recovers from a router outage without a power cycle. Retries hold off for up to 3 minutes after someone last used the setup page.
- During an outage the setup page only accepts changes within a minute of someone touching the lamp, so people nearby can't reconfigure it. If it asks, tap the lamp and press Save again.

## OTA Updates

Once a lamp has an OTA password, update it over WiFi:

```bash
# bash / zsh
export LUMALIGHT_OTA_IP=<lamp IP>          # shown in the lamp's serial logs
export LUMALIGHT_OTA_PASSWORD=<OTA password>
pio run -e esp32dev-ota --target upload
```

```powershell
# PowerShell
$env:LUMALIGHT_OTA_IP = "<lamp IP>"
$env:LUMALIGHT_OTA_PASSWORD = "<OTA password>"
pio run -e esp32dev-ota --target upload
```

If serial shows `[OTA] Disabled: no OTA password configured`, set one via the setup portal first — the firmware never runs OTA without a password.

## Bench-Flashing Your Own Lamps (optional)

Building several lamps and tired of typing into the portal? Copy [include/secrets.h.example](include/secrets.h.example) to `secrets.h` (gitignored) and uncomment what you want preconfigured — device name, pair ID, broker, credentials. These act only as fallbacks: anything entered in the portal (stored in NVS) takes precedence.

## MQTT Details

| Topic | Direction | Notes |
|-------|-----------|-------|
| `lumalight/<pair id>/color` | pub/sub | Color sync; retained so a rebooting lamp re-syncs |
| `lumalight/<lamp name>/status` | pub | Heartbeat every 30s, retained; last-will marks the lamp offline |

Color message:

```json
{"mode": 3, "r": 255, "g": 0, "b": 0, "id": 2871604113, "lamp": "246F28AA1001", "source": "Living-Room-Lamp"}
```

`mode` lets the receiver continue tap-cycling from the same position and persist it. `id` is random per change: a lamp re-sends its change until the broker echoes that `id` back, and ignores other colors meanwhile, so all lamps settle on the last color the broker delivered (rules in [include/color_sync.h](include/color_sync.h)). `lamp` is the sender's hardware ID, which is how a lamp recognizes its own messages. `id` and `lamp` are optional for other clients.

Heartbeat: `{"device": "...", "pair": "...", "version": "...", "uptime": ..., "rssi": ..., "heap": ..., "status": "online"}`.

The broker must accept TLS on port 8883 with a certificate chaining to **ISRG Root X1** (Let's Encrypt) — HiveMQ Cloud does. The CA is pinned in [src/mqtt_client.cpp](src/mqtt_client.cpp).

## File Structure

```
LumaLight/
├── include/
│   ├── config.h              # Hardware & behavior config (same for every lamp)
│   ├── secrets.h.example     # Optional compile-time fallbacks for bench flashing
│   ├── device_config.h       # Runtime (NVS) identity/broker/credentials
│   ├── leds.h                # LED control & animations
│   ├── touch.h               # Touch gesture detection
│   ├── wifi_provisioning.h   # WiFi + captive setup portal
│   ├── mqtt_client.h         # MQTT sync (background task)
│   ├── color_sync.h          # Rules for which color wins
│   ├── ota.h                 # OTA updates
│   └── storage.h             # NVS persistence (brightness/mode)
├── src/                      # Implementations (one .cpp per header + main.cpp)
└── platformio.ini            # Build configuration (platform pinned)
```

## Troubleshooting

- **Setup page says "Could not connect"** — the WiFi password is wrong or the network is out of range; fix and resubmit. ESP32 only supports 2.4GHz networks.
- **No networks in the dropdown** — the scan polls automatically for ~20s; if it settles on "No networks found", refresh.
- **Lamps don't sync** — both need the same pair ID, broker, and credentials. Watch serial (115200 baud) for `[MQTT]` state; `Sync not configured` means something is missing — re-open the portal (hold touch 5s, let go when it blinks blue) and check the current values it displays.
- **OTA upload fails** — verify the lamp's IP, same-network requirement, and that both env vars are set correctly.
- **USB flash fails** — close any serial monitor holding the COM port, replug.
- **Touch too sensitive / unresponsive** — watch `[TOUCH]` baseline logs; adjust `TOUCH_MARGIN` in config.h.

## License

MIT — see [LICENSE](LICENSE).
