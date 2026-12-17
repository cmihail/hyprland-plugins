# Cursor Alert Plugin

A Hyprland plugin that turns the cursor yellow for warnings and red for errors.

rusty-de sets the color: red while offline, yellow while a notification is open or a window is
urgent, and the normal cursor otherwise.

## Installation

```bash
make          # builds cursor-alert.so
make themes   # writes the yellow and red themes to ~/.icons
```

`make themes` recolors Adwaita. Pass `CURSOR_THEME` to recolor another Xcursor theme:

```bash
make themes CURSOR_THEME=/usr/share/icons/DMZ-Black
```

Then add `cursor-alert` to the plugins Hyprland loads.

## Usage

```bash
hyprctl eval "hl.plugin.cursor_alert.dispatch('warning')"   # or error, none
./try.sh                                                    # shows both colors
```

## Limitations

Apps that draw their own cursor may keep its normal color.
