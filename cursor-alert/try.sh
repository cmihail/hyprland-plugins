#!/bin/bash
# Shows each cursor color for a few seconds, then restores the cursor: try.sh [seconds]
set -euo pipefail

alert() { hyprctl eval "hl.plugin.cursor_alert.dispatch('$1')" >/dev/null; }
trap 'alert none' EXIT

for level in warning error; do
    echo "$level"
    alert "$level"
    sleep "${1:-5}"
done
