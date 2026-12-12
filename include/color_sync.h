/**
 * =============================================================================
 * LumaLight Color Sync Rules
 * =============================================================================
 *
 * Decides which color wins when lamps change at the same time or while
 * disconnected. Pure logic: no Arduino, MQTT, or LED dependencies, and no
 * locking (mqtt_client.cpp guards it with a mutex).
 *
 * The rule is "the last message the broker delivers wins", which every lamp
 * sees in the same order:
 *   - A local change stays pending until the broker echoes it back to us, so
 *     changes made offline are sent once the connection returns.
 *   - While a change is pending, incoming colors are ignored: our message has
 *     not been delivered yet, so it will land after them and win everywhere.
 *   - Once nothing is pending, every incoming color is applied, except repeats
 *     of the change already showing (the broker replays the last one on every
 *     reconnect).
 *
 * Times are millis() values; comparisons are safe across rollover.
 *
 * =============================================================================
 */

#pragma once

#include <stdint.h>

class ColorSync {
public:
    struct Color {
        int mode;           // Color-mode index, or -1 if unknown
        uint8_t r, g, b;
        uint32_t id;        // Identifies one specific change (0 = no id)
        bool own;           // True if this lamp sent it
        bool replay;        // Set by received(): probably not a new change
    };

    // Echo wait before re-sending, and how often to try on one connection.
    // The total must outlast MQTT's ~30s dead-link detection, which instead
    // ends in a reconnect and a fresh set of attempts.
    static const uint32_t RESEND_MS = 10000;
    static const uint8_t MAX_ATTEMPTS = 5;

    // Delay after connecting before sending, so the retained color arrives
    // while our change is still pending rather than after it is confirmed.
    static const uint32_t SETTLE_MS = 1000;

    // Colors arriving this soon after connecting are most likely the broker's
    // retained copy, not something the partner did just now.
    static const uint32_t REPLAY_MS = 5000;

    /** The user picked a color on this lamp. Replaces any earlier change. */
    void localChange(const Color& c, uint32_t now) {
        pending = c;
        hasPending = true;
        attempts = 0;
        nextSendAt = now;
        shownId = 0;
        // A remote color not shown yet is now older than the user's choice.
        hasIncoming = false;
    }

    /** A broker connection was (re)established. */
    void connected(uint32_t now) {
        connectedAt = now;
        settling = true;
        settleUntil = now + SETTLE_MS;
        attempts = 0;
        nextSendAt = now;
    }

    /** Call while connected. Returns true if `out` should be published now. */
    bool takeOutgoing(uint32_t now, Color& out) {
        if (settling) {
            if (!reached(now, settleUntil)) return false;
            settling = false;
        }
        if (!hasPending || !reached(now, nextSendAt)) return false;

        if (attempts >= MAX_ATTEMPTS) {
            // Connected but never echoed (e.g. no publish permission). Give
            // up, or this lamp would ignore its partner forever.
            hasPending = false;
            return false;
        }
        attempts++;
        nextSendAt = now + RESEND_MS;
        out = pending;
        return true;
    }

    /** A color arrived from the broker (ours or a partner's). */
    void received(const Color& c, uint32_t now) {
        if (hasPending) {
            if (c.id != 0 && c.id == pending.id) {
                hasPending = false;
                shownId = c.id;
            }
            return;
        }
        if (c.id != 0 && c.id == shownId) return;
        shownId = c.id;
        incoming = c;
        incoming.replay = (now - connectedAt) < REPLAY_MS;
        hasIncoming = true;
    }

    /** Returns true if `out` should be shown on this lamp. */
    bool takeIncoming(Color& out) {
        if (!hasIncoming) return false;
        hasIncoming = false;
        out = incoming;
        return true;
    }

private:
    static bool reached(uint32_t now, uint32_t when) {
        return (int32_t)(now - when) >= 0;
    }

    Color pending = {};
    Color incoming = {};
    bool hasPending = false;
    bool hasIncoming = false;
    bool settling = false;
    uint8_t attempts = 0;
    uint32_t nextSendAt = 0;
    uint32_t settleUntil = 0;
    uint32_t connectedAt = 0;
    uint32_t shownId = 0;   // Id of the change on display (0 = none or unknown)
};
