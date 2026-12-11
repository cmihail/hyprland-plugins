#pragma once

// Marks a scope in which this plugin is feeding an event back into Hyprland, so its own listener
// can tell that event apart from real input. Nested scopes keep the flag set until the outermost
// one ends.
class CReentryGuard {
  public:
    explicit CReentryGuard(bool& flag) : m_flag(flag), m_previous(flag) {
        m_flag = true;
    }
    ~CReentryGuard() {
        m_flag = m_previous;
    }
    CReentryGuard(const CReentryGuard&)            = delete;
    CReentryGuard& operator=(const CReentryGuard&) = delete;

  private:
    bool& m_flag;
    bool  m_previous;
};
