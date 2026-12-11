#pragma once

// Decides what happens to each press of the two chord buttons while the menu is closed. The first
// press is held back until the other button is pressed (menu) or the window ends (replayed to the
// app). It has no Hyprland dependencies so it can be unit tested.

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
    uint32_t buttonA       = 273;
    uint32_t buttonB       = 274;
    uint32_t windowMs      = 80;
    double   dragThreshold = 8;
};

// What the caller must do after feeding an event.
struct SClickDecision {
    bool consume = false;
    // Re-send the held press now, before the current event.
    bool replayPress = false;
    bool armTimer    = false;
    bool disarmTimer = false;
    bool openMenu    = false;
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
        return button == config.buttonA || button == config.buttonB;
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
                if (isChordButton(button) && button != m_button && inWindow) {
                    d.consume  = true;
                    d.openMenu = true;
                    m_state    = eState::IDLE;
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
    eState   m_state       = eState::IDLE;
    uint32_t m_button      = 0;
    uint32_t m_pressTimeMs = 0;
    SPoint   m_pressPos;
};

}
