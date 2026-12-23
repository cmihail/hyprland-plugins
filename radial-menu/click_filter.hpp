#pragma once

// Decides what happens to each press of the chord buttons while the menu is closed. The first press
// is held back until the press that completes a chord (menu or notifications) or the window ends
// (replayed to the app). It has no Hyprland dependencies so it can be unit tested.

#include <cmath>
#include <cstdint>

namespace RadialMenu {

struct SPoint {
    double x = 0;
    double y = 0;
};

inline double distance(SPoint a, SPoint b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

struct SClickFilterConfig {
    uint32_t buttonA = 273;
    uint32_t buttonB = 274;
    // The notifications chord. Both are 0 when it is off.
    uint32_t notificationsA = 0;
    uint32_t notificationsB = 0;
    uint32_t windowMs       = 80;
    double   dragThreshold  = 8;
};

// What the caller must do after feeding an event.
struct SClickDecision {
    bool consume = false;
    // Re-send the held press now, before the current event.
    bool replayPress       = false;
    bool armTimer          = false;
    bool disarmTimer       = false;
    bool openMenu          = false;
    bool openNotifications = false;
};

class CClickFilter {
  public:
    enum class eState {
        IDLE,
        HELD,     // first chord press consumed, waiting for the other button
        PASSING,  // held press replayed, events pass until the held button is released
    };

    SClickFilterConfig config;

    eState state() const {
        return m_state;
    }
    uint32_t heldButton() const {
        return m_button;
    }
    uint32_t heldPressTimeMs() const {
        return m_pressTimeMs;
    }

    bool isChordButton(uint32_t button) const {
        return button != 0 &&
               (button == config.buttonA || button == config.buttonB ||
                button == config.notificationsA || button == config.notificationsB);
    }

    SClickDecision onPress(uint32_t button, uint32_t timeMs, SPoint pos) {
        SClickDecision d;
        switch (m_state) {
            case eState::IDLE:
                if (isChordButton(button)) {
                    d.consume     = true;
                    d.armTimer    = true;
                    m_button      = button;
                    m_pressTimeMs = timeMs;
                    m_pressPos    = pos;
                    m_state       = eState::HELD;
                }
                return d;

            case eState::HELD: {
                d.disarmTimer = true;
                // The timer can fire late, so the event time decides.
                const bool inWindow = timeMs - m_pressTimeMs <= config.windowMs;
                const bool menu = isPair(button, config.buttonA, config.buttonB);
                const bool notifications =
                    isPair(button, config.notificationsA, config.notificationsB);
                if (inWindow && (menu || notifications)) {
                    d.consume           = true;
                    d.openMenu          = menu;
                    d.openNotifications = !menu;
                    m_state             = eState::IDLE;
                    return d;
                }
                d.replayPress = true;
                m_state       = eState::PASSING;
                return d;
            }

            case eState::PASSING: return d;
        }
        return d;
    }

    SClickDecision onRelease(uint32_t button, uint32_t timeMs) {
        SClickDecision d;
        if (m_state == eState::IDLE || button != m_button)
            return d;
        if (m_state == eState::HELD) {
            // A quick click: the app gets the press now and this release after it.
            d.replayPress = true;
            d.disarmTimer = true;
        }
        m_state = eState::IDLE;
        return d;
    }

    SClickDecision onMotion(SPoint pos) {
        SClickDecision d;
        if (m_state == eState::HELD && distance(pos, m_pressPos) > config.dragThreshold) {
            d.replayPress = true;
            d.disarmTimer = true;
            m_state       = eState::PASSING;
        }
        return d;
    }

    SClickDecision onTimeout() {
        SClickDecision d;
        if (m_state == eState::HELD) {
            d.replayPress = true;
            m_state       = eState::PASSING;
        }
        return d;
    }

    void reset() {
        m_state = eState::IDLE;
    }

  private:
    // Whether button and the held one are the chord a + b.
    bool isPair(uint32_t button, uint32_t a, uint32_t b) const {
        return (m_button == a && button == b) || (m_button == b && button == a);
    }

    eState   m_state       = eState::IDLE;
    uint32_t m_button      = 0;
    uint32_t m_pressTimeMs = 0;
    SPoint   m_pressPos;
};

}
