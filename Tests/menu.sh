#!/usr/bin/env bash
# Run in a private Xvfb display so no other window receives these keys.
set -euo pipefail

cd "${1:?pass the game install directory}"
timeout 30s ./TIMLE &
game=$!
trap 'kill "$game" 2>/dev/null || true' EXIT

echo "Wait for the game window."
window=$(timeout 15s xdotool search --sync --onlyvisible --name '^TIMLE$')
echo "Focus the game window."
timeout 5s xdotool windowfocus --sync "$window"
echo "Open the menu and choose Quit."
xdotool key --window "$window" space Up Return
echo "Wait for the game to exit."
wait "$game"
trap - EXIT

# At 1024 by 768 the 16:9 interface starts 96 pixels below the top.
# This point is inside Quit on the scaled menu but outside the original bounds.
timeout 20s ./TIMLE &
game=$!
trap 'kill "$game" 2>/dev/null || true' EXIT

echo "Resize the menu and click Quit."
window=$(timeout 15s xdotool search --sync --onlyvisible --name '^TIMLE$')
timeout 5s xdotool windowfocus --sync "$window"
xdotool windowmove "$window" 0 0
xdotool key --window "$window" space
timeout 5s xdotool windowsize --sync "$window" 1024 768
xdotool mousemove --window "$window" 96 476
xdotool click 1
wait "$game"
trap - EXIT
