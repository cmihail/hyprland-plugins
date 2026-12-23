#define WLR_USE_UNSTABLE

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <wayland-server-protocol.h>

#include <cstring>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopTimer.hpp>
#include <hyprland/src/devices/IPointer.hpp>

#include "click_filter.hpp"
#include "ipc.hpp"

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

using namespace RadialMenu;

inline HANDLE PHANDLE = nullptr;

namespace {

CClickFilter        g_filter;
SP<CEventLoopTimer> g_timer;
bool                g_reinjecting  = false;
bool                g_shuttingDown = false;
std::set<uint32_t>  g_swallowButtons;  // releases to drop because the menu took the press

std::vector<CHyprSignalListener> g_hooks;
bool                             g_reportedError = false;

// An exception escaping a listener would take Hyprland down. Report the first one and reset to a
// safe state.
template <typename F>
void guarded(const char* where, F&& fn) {
    try {
        fn();
    } catch (const std::exception& ex) {
        g_reinjecting = false;
        g_filter.reset();
        if (!g_reportedError) {
            g_reportedError = true;
            const std::string msg = std::string("[radial-menu] error in ") + where + ": " +
                                    ex.what();
            HyprlandAPI::addNotification(PHANDLE, msg, CHyprColor{1.0, 0.3, 0.3, 1.0}, 8000);
        }
    }
}

// Never blocks: a datagram either fits in the daemon's queue now or the send fails.
bool sendToDaemon(const std::string& msg) {
    const std::string path = socketPath();
    if (path.empty() || path.size() >= sizeof(sockaddr_un::sun_path))
        return false;
    const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return false;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, path.c_str(), path.size() + 1);
    const auto*   dest = reinterpret_cast<sockaddr*>(&addr);
    const ssize_t sent = sendto(fd, msg.data(), msg.size(), 0, dest, sizeof(addr));
    close(fd);
    return sent == (ssize_t)msg.size();
}

bool requestMenu(Vector2D global) {
    const auto mon = State::monitorState()->query().vec(global).run();
    if (!mon)
        return false;
    const Vector2D local = global - mon->m_position;
    return sendToDaemon(openMessage(mon->m_name, local.x, local.y));
}

// Sends a held event back through Hyprland's own input path, so keybinds, other plugins and focus
// handling see it as if it had just happened. This plugin's listeners ignore it.
void reinject(uint32_t timeMs, uint32_t button, wl_pointer_button_state state) {
    if (!g_pInputManager)
        return;
    g_reinjecting = true;
    const IPointer::SButtonEvent e = {
        .timeMs = timeMs, .button = button, .state = state, .mouse = true};
    g_pInputManager->onMouseButton(e, nullptr);
    g_reinjecting = false;
}

void replayHeldPress() {
    reinject(g_filter.heldPressTimeMs(), g_filter.heldButton(), WL_POINTER_BUTTON_STATE_PRESSED);
}

void applyDecision(const SClickDecision& d) {
    if (d.disarmTimer && g_timer)
        g_timer->updateTimeout(std::nullopt);
    if (d.replayPress)
        replayHeldPress();
    if (d.armTimer && g_timer) {
        g_timer->updateTimeout(std::chrono::milliseconds(g_filter.config.windowMs));
        g_pEventLoopManager->scheduleRecalc();
    }
}

void onButton(IPointer::SButtonEvent e, Event::SCallbackInfo& info) {
    if (g_reinjecting || info.cancelled || g_shuttingDown || !g_pInputManager)
        return;
    const bool pressed = e.state == WL_POINTER_BUTTON_STATE_PRESSED;

    if (!pressed && g_swallowButtons.erase(e.button)) {
        info.cancelled = true;
        return;
    }

    const auto     pos = g_pInputManager->getMouseCoordsInternal();
    SClickDecision d   = pressed ? g_filter.onPress(e.button, e.timeMs, {pos.x, pos.y})
                                 : g_filter.onRelease(e.button, e.timeMs);
    applyDecision(d);
    if (d.openMenu || d.openNotifications) {
        if (d.openMenu ? requestMenu(pos) : sendToDaemon("notifications")) {
            // The daemon owns the rest of both clicks.
            g_swallowButtons.insert(e.button);
            g_swallowButtons.insert(g_filter.heldButton());
            info.cancelled = true;
        } else {
            // No daemon: pass both presses on.
            replayHeldPress();
        }
        return;
    }
    if (d.consume)
        info.cancelled = true;
}

void onMove(Vector2D, Event::SCallbackInfo&) {
    if (g_reinjecting || g_shuttingDown || !g_pInputManager)
        return;
    const auto pos = g_pInputManager->getMouseCoordsInternal();
    applyDecision(g_filter.onMotion({pos.x, pos.y}));
}

// Reads a chord's two buttons from the Lua stack. Raises a Lua error when they are not usable.
std::pair<uint32_t, uint32_t> checkChord(lua_State* L, int first) {
    const lua_Integer a = luaL_checkinteger(L, first);
    const lua_Integer b = luaL_checkinteger(L, first + 1);
    for (const lua_Integer button : {a, b}) {
        if (button < 0x110 || button > 0x117)
            luaL_error(L, "radial_menu.set_trigger: button %d is not a mouse button (272-279)",
                       (int)button);
    }
    if (a == b)
        luaL_error(L, "radial_menu.set_trigger: the two chord buttons must differ");
    return {(uint32_t)a, (uint32_t)b};
}

// hl.plugin.radial_menu.set_trigger(button_a, button_b, chord_ms[, notif_a, notif_b]), called by
// the daemon through hyprctl eval. Without the last two the notifications chord is off.
int luaSetTrigger(lua_State* L) {
    const auto        menu = checkChord(L, 1);
    const lua_Integer ms   = luaL_checkinteger(L, 3);
    if (ms < 20 || ms > 500)
        return luaL_error(L, "radial_menu.set_trigger: chord_ms %d is outside 20-500", (int)ms);
    std::pair<uint32_t, uint32_t> notifications{0, 0};
    if (!lua_isnoneornil(L, 4))
        notifications = checkChord(L, 4);

    auto& config = g_filter.config;
    if (menu != std::pair{config.buttonA, config.buttonB} ||
        notifications != std::pair{config.notificationsA, config.notificationsB}) {
        // A press held for the old buttons must still reach the app.
        if (g_filter.state() == CClickFilter::eState::HELD)
            replayHeldPress();
        g_filter.reset();
        if (g_timer)
            g_timer->updateTimeout(std::nullopt);
    }
    std::tie(config.buttonA, config.buttonB)               = menu;
    std::tie(config.notificationsA, config.notificationsB) = notifications;
    config.windowMs                                        = ms;
    return 0;
}

}

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;
    if (__hyprland_api_get_hash() != std::string(__hyprland_api_get_client_hash()))
        throw std::runtime_error("[radial-menu] Version mismatch");

    HyprlandAPI::addLuaFunction(PHANDLE, "radial_menu", "set_trigger", luaSetTrigger);

    const auto onTimer = [](SP<CEventLoopTimer>, void*) {
        guarded("timer", [] { applyDecision(g_filter.onTimeout()); });
    };
    g_timer = makeShared<CEventLoopTimer>(std::nullopt, onTimer, nullptr);
    g_pEventLoopManager->addTimer(g_timer);

    auto& ev = Event::bus()->m_events;
    g_hooks.push_back(
        ev.input.mouse.button.listen([](IPointer::SButtonEvent e, Event::SCallbackInfo& info) {
            guarded("button", [&] { onButton(e, info); });
        }));
    g_hooks.push_back(ev.input.mouse.move.listen([](Vector2D p, Event::SCallbackInfo& info) {
        guarded("move", [&] { onMove(p, info); });
    }));

    // A running daemon answers with set_trigger, so a reloaded plugin gets its configured buttons.
    sendToDaemon("hello");

    return {"radial-menu", "Mouse chord detection for rusty-radial-menu", "cmihail", "3.1"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    g_shuttingDown = true;
    g_hooks.clear();
    if (g_timer && g_pEventLoopManager) {
        g_timer->cancel();
        g_pEventLoopManager->removeTimer(g_timer);
    }
    g_timer.reset();
    g_swallowButtons.clear();
    g_filter.reset();
}
