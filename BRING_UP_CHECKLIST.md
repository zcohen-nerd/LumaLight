# LumaLight Hardware Bring-up Checklist

Use this when assembling a new lamp to verify all subsystems quickly and safely.

## Power & Wiring
- [ ] 5V supply for the LEDs, 3.3V for the ESP32; grounds tied together.
- [ ] WS2812B DIN connected to **GPIO5** (see `LED_PIN` in `include/config.h`).
- [ ] Touch pad connected to **GPIO27** (`TOUCH_PIN`).
- [ ] LED strip orientation: pixel 0 is the start of the outer ring.

## Firmware Prep
- [ ] Stock firmware needs no edits — lamp name, pair ID, broker, and credentials are all entered in the setup portal.
- [ ] Optional: copy `include/secrets.h.example` to `secrets.h` (gitignored) to preconfigure your own lamps for bench flashing.
- [ ] Flash over USB and open the serial monitor (115200):

```bash
pio run -e esp32dev --target upload --target monitor
```

## Boot & LEDs
- [ ] Power-on shows steady yellow for ~2s (BOOT-button reset window), then either purple (no WiFi creds — expected on a fresh board) or the saved color.
- [ ] No flicker at any brightness; if the board resets at high brightness, check the 5V supply and bulk capacitor (note: the brownout detector is disabled in firmware — see the comment in `src/main.cpp`).

## Touch (GPIO27)
- [ ] Serial shows `[TOUCH] Init baseline: ~50` (value depends on pad; note it).
- [ ] Single tap cycles through the 15 colors.
- [ ] Double tap cycles brightness 22 → 44 → 66 → 88.
- [ ] Hold 5s: lamp blinks blue. Let go: a few more blue flashes, WiFi credentials cleared, reboot into purple setup mode.
- [ ] Hold past 8s (or rest something on the pad): blinking stops, color returns, WiFi is **not** cleared. Touch works again about a second after letting go.
- [ ] If touch misbehaves, watch the `[TOUCH] raw/baseline` logs and tune `TOUCH_MARGIN` in `include/config.h`.

## WiFi Setup Portal
- [ ] In purple mode, join `LumaLight-SETUP-XXXX` (password `lumalight`) from a phone.
- [ ] Setup page appears; network list fills in as the scan completes.
- [ ] Submit with a **wrong** WiFi password once: page must report "Could not connect" and let you retry.
- [ ] Fill in lamp name, pair ID, MQTT broker/credentials, and an OTA password, then submit with the correct WiFi password: page reports "Connected!", lamp reboots, green flash, saved color appears.
- [ ] Re-open the portal later (hold touch 5s, let go when it blinks blue): the page shows the current name/pair/broker as placeholders.

## Sync (needs a second lamp or an MQTT client)
- [ ] Serial shows `[MQTT] ✓ Connected to broker!`.
- [ ] Tap this lamp: the paired lamp plays the flash + ring-wipe arrival animation and lands on the same color.
- [ ] Reboot this lamp: it re-syncs to the pair's last color (retained message).
- [ ] Tap both lamps at the same moment: both settle on the same color.

## Offline Behavior
- [ ] Unplug the router's internet but leave WiFi on: touch stays responsive, with no pauses.
- [ ] Still without internet: the red pulse starts after ~30s and stops once the internet is back.
- [ ] Restart the router without touching either lamp: no arrival animation when the lamp reconnects.
- [ ] With WiFi off, join the setup network and press Save: the page asks you to tap the lamp first.
- [ ] Leave a phone joined to the setup network and restore WiFi: the lamp still reconnects on its own.
- [ ] Change the color while offline, then reconnect: the paired lamp follows.
- [ ] Kill the WiFi (unplug router or AP): inner ring pulses red, touch still changes colors.
- [ ] Restore WiFi: lamp reconnects on its own within ~1–2 minutes, pulse stops.

## OTA
- [ ] With the lamp on the network, run an OTA upload (PowerShell shown; see README for bash):

```powershell
$env:LUMALIGHT_OTA_IP = "<lamp IP from serial logs>"
$env:LUMALIGHT_OTA_PASSWORD = "<device's OTA password>"
pio run -e esp32dev-ota --target upload
```

- [ ] LEDs: blue at start, cyan brightening with progress, green on completion, reboot into new firmware.
- [ ] If serial shows `[OTA] Disabled: no OTA password configured`, provision one via the portal first.
- [ ] Try an upload with a wrong password: it is refused and the lamp's color doesn't change.

## Logs Worth Capturing
- Touch baseline value for this pad (for future threshold tuning)
- WiFi RSSI at the lamp's final location (aim for better than −80 dBm)
- Free heap from the `[HEARTBEAT]` line after an hour of uptime
