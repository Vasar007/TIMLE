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
