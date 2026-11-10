#pragma once

#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/render/Texture.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/config/values/types/IntValue.hpp>
#include <hyprland/src/config/values/types/FloatValue.hpp>
using Event::SCallbackInfo;

inline HANDLE PHANDLE = nullptr;

class CWindowActionsBar;

struct SWindowActionButton {
    std::string action = "";
    std::string icon_inactive = "";
    std::string icon_active = "";
    std::string command = "";
    std::string condition = "";
    std::string show_if = "";
    CHyprColor  text_color = {0};
    CHyprColor  bg_color = {0};
};

struct SGlobalState {
    std::vector<WP<CWindowActionsBar>> bars;
    std::vector<SWindowActionButton>   buttons;
};

inline UP<SGlobalState> g_pGlobalState;

struct SConfig {
    SP<Config::Values::CIntValue>   buttonSize;
    SP<Config::Values::CIntValue>   actionButton;
    SP<Config::Values::CFloatValue> unhoveredAlpha;
};

inline SConfig g_config;