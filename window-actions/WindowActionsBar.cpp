#include "WindowActionsBar.hpp"

#include <hyprland/src/render/Texture.hpp>
#include <hyprland/src/render/gl/GLTexture.hpp>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/managers/fullscreen/FullscreenController.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/desktop/state/ViewState.hpp>
#include <hyprland/src/desktop/state/ViewHitTester.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/pointer/PointerController.hpp>
#include <hyprland/src/desktop/view/Window.hpp>
#include <hyprland/src/helpers/MiscFunctions.hpp>
#include <hyprland/src/managers/SeatManager.hpp>
#include <hyprland/src/managers/input/InputManager.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/protocols/LayerShell.hpp>
#include <hyprland/src/managers/KeybindManager.hpp>
#include <hyprland/src/managers/eventLoop/EventLoopManager.hpp>
#include <pango/pangocairo.h>
#include <linux/input-event-codes.h>

#include "globals.hpp"
#include "hyprctl_dispatch.hpp"
#include "press_guard.hpp"
#include "WindowActionsPassElement.hpp"

using Render::GL::g_pHyprOpenGL;

CWindowActionsBar::CWindowActionsBar(PHLWINDOW pWindow) : IHyprWindowDecoration(pWindow) {
    m_pWindow = pWindow;

    const auto PMONITOR = pWindow->m_monitor.lock();
    PMONITOR->m_scheduledRecalc = true;

    m_pMouseButtonCallback = Event::bus()->m_events.input.mouse.button.listen(
        [this](IPointer::SButtonEvent e, Event::SCallbackInfo& info) { onMouseButton(info, e); });
    m_pMouseMoveCallback = Event::bus()->m_events.input.mouse.move.listen(
        [this](Vector2D pos, Event::SCallbackInfo& info) { onMouseMove(pos); });
    m_pTouchDownCallback = Event::bus()->m_events.input.touch.down.listen(
        [this](ITouch::SDownEvent e, Event::SCallbackInfo& info) { onTouchDown(info, e); });
    m_pTouchUpCallback = Event::bus()->m_events.input.touch.up.listen(
        [this](ITouch::SUpEvent e, Event::SCallbackInfo& info) { handleUpEvent(info); });

    // Initialize button textures based on config
    size_t buttonCount = g_pGlobalState->buttons.size();
    m_pButtonTextures.resize(buttonCount);
    for (size_t i = 0; i < buttonCount; i++) {
        m_pButtonTextures[i] = makeShared<Render::GL::CGLTexture>();
    }
}

CWindowActionsBar::~CWindowActionsBar() {
    m_pMouseButtonCallback.reset();
    m_pMouseMoveCallback.reset();
    m_pTouchDownCallback.reset();
    m_pTouchUpCallback.reset();
    std::erase(g_pGlobalState->bars, m_self);
}

float CWindowActionsBar::getButtonSize() const {
    return g_config.buttonSize ? static_cast<float>(g_config.buttonSize->value()) : 15.0f;
}

uint32_t CWindowActionsBar::getActionButton() const {
    return g_config.actionButton ? static_cast<uint32_t>(g_config.actionButton->value()) : BTN_LEFT;
}

float CWindowActionsBar::getUnhoveredAlpha() const {
    return g_config.unhoveredAlpha ? g_config.unhoveredAlpha->value() : 1.0f;
}


SDecorationPositioningInfo CWindowActionsBar::getPositioningInfo() {
    SDecorationPositioningInfo info;
    info.policy         = m_hidden ? DECORATION_POSITION_ABSOLUTE : DECORATION_POSITION_ABSOLUTE;
    info.edges          = DECORATION_EDGE_TOP;
    info.priority       = 10000;
    info.reserved       = false;
    info.desiredExtents = {{0, 0}, {0, 0}};
    return info;
}

void CWindowActionsBar::onPositioningReply(const SDecorationPositioningReply& reply) {
    if (reply.assignedGeometry.size() != m_bAssignedBox.size())
        m_bWindowSizeChanged = true;

    m_bAssignedBox = reply.assignedGeometry;
}

std::string CWindowActionsBar::getDisplayName() {
    return "WindowActionsBar";
}

bool CWindowActionsBar::inputIsValid() {
    const auto PWINDOW = m_pWindow.lock();
    if (!PWINDOW || !PWINDOW->m_workspace || !PWINDOW->m_workspace->isVisible() ||
        !g_pInputManager->m_exclusiveLSes.empty())
        return false;

    const auto WINDOWATCURSOR = Desktop::CViewHitTester(*Desktop::viewState()).windowAt(
        g_pInputManager->getMouseCoordsInternal(),
        Desktop::View::RESERVED_EXTENTS | Desktop::View::INPUT_EXTENTS |
        Desktop::View::ALLOW_FLOATING);

    if (WINDOWATCURSOR != PWINDOW)
        return false;

    auto     PMONITOR     = State::monitorState()->query().vec(Pointer::mgr()->position()).run();
    if (!PMONITOR)
        return false;

    PHLLS    foundSurface = nullptr;
    Vector2D surfaceCoords;

    Desktop::CViewHitTester(*Desktop::viewState()).layerSurfaceAt(
        g_pInputManager->getMouseCoordsInternal(),
        &PMONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_TOP], &surfaceCoords,
        &foundSurface);

    if (foundSurface)
        return false;

    Desktop::CViewHitTester(*Desktop::viewState()).layerSurfaceAt(
        g_pInputManager->getMouseCoordsInternal(),
        &PMONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY], &surfaceCoords,
        &foundSurface);

    if (foundSurface)
        return false;

    return true;
}

void CWindowActionsBar::onMouseButton(SCallbackInfo& info, IPointer::SButtonEvent e) {
    if (shouldIgnoreButtonEvent(info.cancelled, e.state == WL_POINTER_BUTTON_STATE_PRESSED))
        return;

    if (!inputIsValid())
        return;

    const auto PWINDOW = m_pWindow.lock();
    const auto COORDS = cursorRelativeToButton();

    if (e.state == WL_POINTER_BUTTON_STATE_PRESSED) {
        int buttonIndex = getButtonIndex(COORDS);
        if (buttonIndex >= 0) {
            // Handle configured buttons
            if (buttonIndex < (int)g_pGlobalState->buttons.size()) {
                const auto& button = g_pGlobalState->buttons[buttonIndex];

                if (e.button == getActionButton()) {
                    executeCommand(button.command);
                    info.cancelled = true;
                    return;
                }

                // For __movewindow__ command, also handle left-click
                if (e.button == BTN_LEFT && button.command == "__movewindow__") {
                    executeCommand(button.command);
                    info.cancelled = true;
                    return;
                }

                if (e.button == BTN_LEFT) {
                    return;
                }
            }
        }
        handleDownEvent(info, std::nullopt);
    } else {
        handleUpEvent(info);
    }
}

void CWindowActionsBar::onTouchDown(SCallbackInfo& info, ITouch::SDownEvent e) {
    if (!inputIsValid())
        return;

    const auto& OUTPUT = e.device->m_boundOutput;
    auto PMONITOR = State::monitorState()->query().name(!OUTPUT.empty() ? OUTPUT : "").run();
    PMONITOR      = PMONITOR ? PMONITOR
                             : State::monitorState()->query().vec(Pointer::mgr()->position()).run();
    Pointer::pointerController()->warpTo({PMONITOR->m_position.x + e.pos.x * PMONITOR->m_size.x,
                                          PMONITOR->m_position.y + e.pos.y * PMONITOR->m_size.y},
                                         true);

    handleDownEvent(info, e);
}

void CWindowActionsBar::onMouseMove(Vector2D coords) {
    // Avoid calling vectorToWindowUnified() here: it walks every window's popup
    // tree (CPopup::breadthfirst), which has crashed on a dangling popup. Do a
    // cheap bar-rect containment check instead and only redraw on hover change.
    const auto PWINDOW = m_pWindow.lock();
    if (!PWINDOW || !PWINDOW->m_workspace || !PWINDOW->m_workspace->isVisible() ||
        !g_pInputManager->m_exclusiveLSes.empty())
        return;

    const auto CURSOR = g_pInputManager->getMouseCoordsInternal();
    if (!assignedBoxGlobal().containsPoint(CURSOR)) {
        if (m_iHoveredButton != -1) {
            m_iHoveredButton = -1;
            damageEntire();
        }
        return;
    }

    if (m_bDragPending && !m_bTouchEv && validMapped(PWINDOW)) {
        m_bDragPending = false;
        handleMovement();
        return;
    }

    const auto COORDS = CURSOR - PWINDOW->positionAnimation()->value();
    const int newHoveredButton = getButtonIndex(COORDS);

    if (newHoveredButton != m_iHoveredButton) {
        m_iHoveredButton = newHoveredButton;
        damageEntire();
    }
}

Vector2D CWindowActionsBar::cursorRelativeToButton() {
    const auto PWINDOW = m_pWindow.lock();
    if (!PWINDOW)
        return {-1, -1};
    const auto COORDS = g_pInputManager->getMouseCoordsInternal();
    return COORDS - PWINDOW->positionAnimation()->value();
}

void CWindowActionsBar::handleDownEvent(SCallbackInfo& info, std::optional<ITouch::SDownEvent> touchEvent) {
    m_bTouchEv = touchEvent.has_value();

    const auto PWINDOW = m_pWindow.lock();
    const auto COORDS = cursorRelativeToButton();

    if (!validMapped(PWINDOW))
        return;

    if (getButtonIndex(COORDS) >= 0) {
        info.cancelled = true;
        m_bCancelledDown = true;
        return;
    }
}

void CWindowActionsBar::handleUpEvent(SCallbackInfo& info) {
    // Simplified check - if window is not the one under cursor, return
    const auto WINDOWATCURSOR = Desktop::CViewHitTester(*Desktop::viewState()).windowAt(
        g_pInputManager->getMouseCoordsInternal(),
        Desktop::View::RESERVED_EXTENTS | Desktop::View::INPUT_EXTENTS |
        Desktop::View::ALLOW_FLOATING);
    if (m_pWindow.lock() != WINDOWATCURSOR)
        return;

    if (m_bDraggingThis) {
        // End the move drag. The legacy `mouse` dispatcher no longer derives
        // press/release from the argument string (it strips the leading char and
        // reads a separate global state), so call changeMouseBindMode directly.
        CKeybindManager::changeMouseBindMode(MBIND_INVALID);
        m_bDraggingThis = false;
        damageEntire(); // Trigger redraw to restore inactive icon and normal opacity
    }

    if (m_bCancelledDown)
        info.cancelled = true;

    m_bCancelledDown = false;
    m_bDragPending = false;
}

void CWindowActionsBar::handleMovement() {
    // Begin the move drag. See handleUpEvent for why we bypass the `mouse` dispatcher.
    CKeybindManager::changeMouseBindMode(MBIND_MOVE);
    m_bDraggingThis = true;
    damageEntire(); // Trigger redraw to show active icon and full opacity
    Log::logger->log(Log::INFO, "[window-actions] Dragging initiated");
}

// Config indices of the buttons shown on this window, in slot order. Hidden buttons leave no gap.
std::vector<size_t> CWindowActionsBar::visibleButtons() {
    std::vector<size_t> visible;
    for (size_t i = 0; i < g_pGlobalState->buttons.size(); i++) {
        const auto& showIf = g_pGlobalState->buttons[i].show_if;
        if (showIf.empty() || getWindowState(showIf))
            visible.push_back(i);
    }
    return visible;
}

int CWindowActionsBar::getButtonIndex(Vector2D coords) {
    const float buttonSize = getButtonSize();
    const auto  visible    = visibleButtons();

    for (size_t slot = 0; slot < visible.size(); slot++) {
        float startX = slot * (buttonSize + BUTTON_SPACING);
        if (coords.x >= startX && coords.x <= startX + buttonSize &&
            coords.y >= 0 && coords.y <= buttonSize) {
            return static_cast<int>(visible[slot]);
        }
    }
    return -1;
}

void CWindowActionsBar::executeCommand(const std::string& configuredCommand) {
    if (configuredCommand.empty())
        return;

    const auto PWINDOW = m_pWindow.lock();
    const auto command = PWINDOW ? expandWindowAddress(configuredCommand, std::format("0x{:x}", (uintptr_t)PWINDOW.get())) : configuredCommand;

    Log::logger->log(Log::INFO, "[window-actions] Executing command: {}", command);

    // Check for special movewindow command
    if (command == "__movewindow__") {
        Log::logger->log(Log::INFO, "[window-actions] Initiating window move");
        m_bDragPending = true;
        return;
    }

    // Focus the window before executing any command to ensure it targets the correct window
    if (PWINDOW) {
        g_pInputManager->m_forcedFocus = PWINDOW;
        g_pInputManager->refocus();
        g_pInputManager->m_forcedFocus.reset();
    }

    if (Config::mgr() && Config::mgr()->type() == Config::CONFIG_LUA && g_pKeybindManager) {
        if (const auto DISPATCH = parseHyprctlDispatch(command); DISPATCH && g_pKeybindManager->m_dispatchers.contains(DISPATCH->dispatcher)) {
            // Deferred because dispatchers like killactive can destroy this decoration
            g_pEventLoopManager->doLater([dispatch = *DISPATCH]() {
                if (!g_pKeybindManager || !g_pKeybindManager->m_dispatchers.contains(dispatch.dispatcher))
                    return;
                const auto RESULT = g_pKeybindManager->m_dispatchers[dispatch.dispatcher](dispatch.args);
                if (!RESULT.success)
                    Log::logger->log(Log::ERR, "[window-actions] dispatcher {} failed: {}", dispatch.dispatcher, RESULT.error);
            });
            return;
        }
    }

    // Use the exec dispatcher to execute the command
    if (g_pKeybindManager && g_pKeybindManager->m_dispatchers.contains("exec")) {
        g_pKeybindManager->m_dispatchers["exec"](command);
    } else {
        Log::logger->log(Log::ERR, "[window-actions] exec dispatcher not found");
    }
}

bool CWindowActionsBar::getWindowState(const std::string& condition) {
    const auto PWINDOW = m_pWindow.lock();
    if (!PWINDOW)
        return false;

    if (condition.empty())
        return false;

    if (condition == "fullscreen") {
        return Fullscreen::controller()->isFullscreen(PWINDOW);
    } else if (condition == "grouped") {
        return PWINDOW->m_group != nullptr;
    } else if (condition == "floating") {
        return PWINDOW->m_isFloating;
    } else if (condition == "maximized") {
        return Fullscreen::controller()->getFullscreenModes(PWINDOW).internal ==
            Fullscreen::FSMODE_MAXIMIZED;
    } else if (condition == "focused") {
        const auto WINDOWATCURSOR = Desktop::CViewHitTester(*Desktop::viewState()).windowAt(
            g_pInputManager->getMouseCoordsInternal(),
            Desktop::View::RESERVED_EXTENTS | Desktop::View::INPUT_EXTENTS |
            Desktop::View::ALLOW_FLOATING);
        return WINDOWATCURSOR == PWINDOW;
    } else if (condition == "pinned") {
        return PWINDOW->m_pinned;
    }

    return false;
}

void CWindowActionsBar::renderText(SP<Render::ITexture> out, const std::string& text,
                                   const CHyprColor& color, const Vector2D& bufferSize,
                                   const float scale, const int fontSize) {
    const auto CAIROSURFACE = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, bufferSize.x, bufferSize.y);
    const auto CAIRO        = cairo_create(CAIROSURFACE);

    cairo_save(CAIRO);
    cairo_set_operator(CAIRO, CAIRO_OPERATOR_CLEAR);
    cairo_paint(CAIRO);
    cairo_restore(CAIRO);

    PangoLayout*          layout = pango_cairo_create_layout(CAIRO);
    PangoFontDescription* fontDesc = pango_font_description_from_string("Sans");

    pango_font_description_set_size(fontDesc, fontSize * PANGO_SCALE);
    pango_layout_set_font_description(layout, fontDesc);
    pango_layout_set_text(layout, text.c_str(), -1);

    int textW, textH;
    pango_layout_get_size(layout, &textW, &textH);
    textW /= PANGO_SCALE;
    textH /= PANGO_SCALE;

    cairo_set_source_rgba(CAIRO, color.r, color.g, color.b, color.a);
    cairo_move_to(CAIRO, (bufferSize.x - textW) / 2.0, (bufferSize.y - textH) / 2.0);
    pango_cairo_show_layout(CAIRO, layout);

    g_object_unref(layout);
    pango_font_description_free(fontDesc);

    const auto DATA = cairo_image_surface_get_data(CAIROSURFACE);
    out->allocate(bufferSize, DRM_FORMAT_ARGB8888);
    glBindTexture(GL_TEXTURE_2D, out->m_texID);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

#ifndef GLES2
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
#endif

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, bufferSize.x, bufferSize.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, DATA);

    cairo_destroy(CAIRO);
    cairo_surface_destroy(CAIROSURFACE);
}

void CWindowActionsBar::renderButtonTexts(const Vector2D& bufferSize, const float scale) {
    const auto PWINDOW = m_pWindow.lock();

    if (!PWINDOW)
        return;

    // Ensure we have the right number of button textures
    if (m_pButtonTextures.size() != g_pGlobalState->buttons.size()) {
        m_pButtonTextures.resize(g_pGlobalState->buttons.size());
        for (size_t i = 0; i < g_pGlobalState->buttons.size(); i++) {
            if (!m_pButtonTextures[i]) {
                m_pButtonTextures[i] = makeShared<Render::GL::CGLTexture>();
            }
        }
    }

    // Render buttons based on configuration
    for (size_t i = 0; i < g_pGlobalState->buttons.size(); i++) {
        const auto& button = g_pGlobalState->buttons[i];

        // Choose icon based on window state or drag state
        std::string icon;
        if (button.command == "__movewindow__" && m_bDraggingThis) {
            // Show active icon while dragging
            icon = button.icon_active;
        } else if (!button.condition.empty() && getWindowState(button.condition)) {
            icon = button.icon_active;
        } else {
            icon = button.icon_inactive;
        }

        // Clear existing texture to force re-render (for state changes)
        m_pButtonTextures[i] = makeShared<Render::GL::CGLTexture>();
        renderText(m_pButtonTextures[i], icon, button.text_color, bufferSize, scale, getButtonSize() * 0.6);
    }
}

void CWindowActionsBar::draw(PHLMONITOR pMonitor, const float& a) {
    if (m_hidden || !validMapped(m_pWindow))
        return;

    const auto PWINDOW = m_pWindow.lock();

    if (!PWINDOW->m_ruleApplicator)
        return;

    // Check if window should be decorated using valueOrDefault which handles the default case
    try {
        if (!PWINDOW->m_ruleApplicator->decorate().valueOrDefault())
            return;
    } catch (...) {
        // If decorate value isn't available, assume true (decorated) by default
    }

    auto data = CWindowActionsPassElement::SWindowActionsData{this, a};
    g_pHyprRenderer->m_renderPass.add(makeUnique<CWindowActionsPassElement>(data));
}

void CWindowActionsBar::renderPass(PHLMONITOR pMonitor, const float& a) {
    const auto PWINDOW = m_pWindow.lock();

    if (!validMapped(PWINDOW))
        return;

    const auto PWORKSPACE      = PWINDOW->m_workspace;
    const auto WORKSPACEOFFSET = PWORKSPACE && !PWINDOW->m_pinned ? PWORKSPACE->m_renderOffset->value() : Vector2D();

    const float buttonSize = getButtonSize();
    const Vector2D bufferSize = {buttonSize * pMonitor->m_scale, buttonSize * pMonitor->m_scale};
    renderButtonTexts(bufferSize, pMonitor->m_scale);

    const auto visible = visibleButtons();
    for (size_t slot = 0; slot < visible.size(); slot++) {
        const size_t i = visible[slot];
        if (i >= m_pButtonTextures.size())
            continue;

        const auto& button = g_pGlobalState->buttons[i];

        CBox buttonBox = {PWINDOW->positionAnimation()->value().x - pMonitor->m_position.x +
                              static_cast<float>(slot) * (buttonSize + BUTTON_SPACING),
                          PWINDOW->positionAnimation()->value().y - pMonitor->m_position.y,
                          buttonSize, buttonSize};

        buttonBox.translate(PWINDOW->m_floatingOffset).translate(WORKSPACEOFFSET).scale(pMonitor->m_scale).round();

        if (buttonBox.w < 1 || buttonBox.h < 1)
            continue;

        // Apply hover opacity: unhovered_alpha when not hovered, full opacity when hovered or dragging
        float unhovered_alpha = getUnhoveredAlpha();
        bool isDraggingMoveButton = (button.command == "__movewindow__" && m_bDraggingThis);
        float buttonAlpha = (m_iHoveredButton == static_cast<int>(i) || isDraggingMoveButton) ? a : a * unhovered_alpha;

        // Use button's configured background color with hover-adjusted alpha
        CHyprColor bgColor = button.bg_color;
        bgColor.a *= buttonAlpha;

        g_pHyprOpenGL->renderRect(buttonBox, bgColor, {.round = 3.0f * pMonitor->m_scale});

        if (m_pButtonTextures[i] && m_pButtonTextures[i]->m_texID != 0)
            g_pHyprOpenGL->renderTexture(m_pButtonTextures[i], buttonBox, {.a = buttonAlpha});
    }

    m_bWindowSizeChanged = false;
}

eDecorationType CWindowActionsBar::getDecorationType() {
    return DECORATION_CUSTOM;
}

void CWindowActionsBar::updateWindow(PHLWINDOW pWindow) {
    damageEntire();
}

void CWindowActionsBar::damageEntire() {
    const auto PWINDOW = m_pWindow.lock();
    if (!PWINDOW)
        return;

    const float buttonSize = getButtonSize();
    const int buttonCount = static_cast<int>(g_pGlobalState->buttons.size());
    if (buttonCount > 0) {
        CBox damageBox = {PWINDOW->positionAnimation()->value().x,
                          PWINDOW->positionAnimation()->value().y,
                          buttonCount * buttonSize + (buttonCount - 1) * BUTTON_SPACING, buttonSize};
        g_pHyprRenderer->damageBox(damageBox);
    }
}

eDecorationLayer CWindowActionsBar::getDecorationLayer() {
    return DECORATION_LAYER_OVER;
}

uint64_t CWindowActionsBar::getDecorationFlags() {
    return 0;
}

PHLWINDOW CWindowActionsBar::getOwner() {
    return m_pWindow.lock();
}

CBox CWindowActionsBar::assignedBoxGlobal() {
    const auto PWINDOW = m_pWindow.lock();
    if (!PWINDOW)
        return {};

    const float buttonSize = getButtonSize();
    const int buttonCount = static_cast<int>(g_pGlobalState->buttons.size());
    if (buttonCount == 0)
        return {};
    return CBox{PWINDOW->positionAnimation()->value().x,
                PWINDOW->positionAnimation()->value().y,
                buttonCount * buttonSize + (buttonCount - 1) * BUTTON_SPACING, buttonSize};
}