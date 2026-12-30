#!/usr/bin/env bash
# Run in a private Xvfb display so no other window receives these keys.
set -euo pipefail

cd "${1:?pass the game install directory}"
timeout 30s ./TIMLE &
game=$!
trap 'kill "$game" 2>/dev/null || true' EXIT

window=$(timeout 15s xdotool search --sync --onlyvisible --name '^TIMLE$')
timeout 5s xdotool windowfocus --sync "$window"
xdotool key --window "$window" space Up Return
wait "$game"
trap - EXIT
