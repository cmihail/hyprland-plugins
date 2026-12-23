# Radial Menu Plugin

Detects a mouse chord (right and middle pressed together by default) and asks the
[rusty-radial-menu](../../rusty/radial-menu) daemon to open its ring of shortcuts at the cursor. The plugin
only handles clicks. The menu itself runs in the daemon, so a crash there never takes Hyprland down.

An optional second chord asks the daemon to open the notifications panel instead, without the menu.

A plain click of a chord button still reaches the app, up to `chord_ms` later.

## How clicks are handled

1. The first press of any chord button is held back.
2. A press that completes a chord within `chord_ms` sends `open <monitor> <x> <y>` (menu) or
   `notifications` to `$XDG_RUNTIME_DIR/rusty-radial-menu.sock`, and both clicks are dropped.
3. Otherwise the held press is sent on through Hyprland's normal input path, so keybinds, focus and
   other plugins see a normal click. That happens when the window ends, when the button is released,
   when another button is pressed, or when the pointer moves more than 8 px, so drags keep working.
4. If the daemon is not running, both presses are passed on.

It must load before mouse-gestures. That plugin holds a right press back until its release, so loaded
first it hides the right half of the chord.

## Configuration

The chord buttons and window are set in the daemon's config file (`~/.config/rusty/radial-menu.toml`)
or from the menu's settings panel. The daemon passes them to the plugin when either of them starts, and
whenever they change:

```lua
hl.plugin.radial_menu.set_trigger(273, 274, 80) -- two different evdev buttons (272-279), window in ms (20-500)
hl.plugin.radial_menu.set_trigger(272, 274, 80, 273, 274) -- also open notifications with right + middle
```

Until then the plugin uses right + middle and 80 ms, with no notifications chord.

## Build

```bash
make        # radial-menu.so
make test   # click filter and message tests
```
