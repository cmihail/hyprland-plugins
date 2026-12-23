#pragma once

// Another plugin took this press and may send it again, which would run the command twice.
// Releases still pass so that a window drag always ends.
inline bool shouldIgnoreButtonEvent(bool cancelled, bool pressed) {
    return cancelled && pressed;
}
