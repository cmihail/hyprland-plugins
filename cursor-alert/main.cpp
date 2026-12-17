#define WLR_USE_UNSTABLE

#include <cstdlib>
#include <stdexcept>
#include <string>

#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/pointer/cursor/CursorManager.hpp>
#include <hyprland/src/render/Renderer.hpp>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

static std::string g_level = "none";

static int cursorSize() {
    const char* size = std::getenv("XCURSOR_SIZE");
    const int parsed = size ? std::atoi(size) : 0;
    return parsed > 0 ? parsed : 24;
}

// Hyprland keeps the old theme's image until the shape changes, unless the cursor is shown again.
static void redrawCursor() {
    if (!g_pHyprRenderer || !g_pHyprRenderer->shouldRenderCursor())
        return;
    g_pHyprRenderer->setCursorHidden(true);
    g_pHyprRenderer->setCursorHidden(false);
}

static SDispatchResult setAlert(std::string level) {
    if (level != "none" && level != "warning" && level != "error")
        return {.success = false, .error = "cursor-alert: expected none, warning or error"};
    if (level == g_level || !Pointer::Cursor::mgr())
        return {};

    // An empty name loads the theme from the environment, as Hyprland does on startup.
    const std::string theme = level == "none" ? "" : "cursor-alert-" + level;
    Pointer::Cursor::mgr()->changeTheme(theme, cursorSize());
    g_level = level;
    redrawCursor();
    return {};
}

static int luaDispatch(lua_State* L) {
    const char* level = luaL_checkstring(L, 1);
    bool ok = true;
    // lua_error longjmps, so C++ temporaries must be destroyed before it runs
    {
        const auto result = setAlert(level);
        if (!result.success) {
            ok = false;
            lua_pushstring(L, result.error.c_str());
        }
    }
    return ok ? 0 : lua_error(L);
}

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    if (std::string{__hyprland_api_get_hash()} != __hyprland_api_get_client_hash())
        throw std::runtime_error("[cursor-alert] Version mismatch");

    HyprlandAPI::addDispatcherV2(handle, "cursoralert", setAlert);
    HyprlandAPI::addLuaFunction(handle, "cursor_alert", "dispatch", luaDispatch);

    return {"cursor-alert", "Recolors the cursor for warnings and errors", "cmihail", "1.0"};
}

APICALL EXPORT void PLUGIN_EXIT() {
    setAlert("none");
}
