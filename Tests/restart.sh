#!/usr/bin/env bash
# Use a private Xvfb display and a normal installation.
set -euo pipefail
cd "${1:?pass the game install directory}"

export XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}"
home=$(mktemp -d)
export HOME="$home" XDG_DATA_HOME="$home/data"
save="$XDG_DATA_HOME/TIMLE/checkpoint"
cleanup() {
    if [[ -n ${game:-} ]]; then
        kill "$game" 2>/dev/null || true
        wait "$game" 2>/dev/null || true
    fi
    rm -rf -- "$home"
}
trap cleanup EXIT

# Start at the castle cellar door. Only the client writes the next two saves.
mkdir -p "$(dirname "$save")"
printf '%s\n' 'TIMLE1 2 4090 3 000001100000000000 0 0 0 3782750721' > "$save"

start() {
    timeout --preserve-status -k 2s 50s ./TIMLE &
    game=$!
    window=$(timeout 15s xdotool search --sync --onlyvisible --classname '^TIMLE$')
    timeout 5s xdotool windowfocus --sync "$window"
    xdotool mousemove --window "$window" 850 500 key space
}

through_door() {
    local target=$1
    # The loading state ignores E. Stop as soon as the other door saves.
    local deadline=$((SECONDS + 30))
    until grep -q "^TIMLE1 2 $target " "$save"; do
        if (( SECONDS >= deadline )) || ! kill -0 "$game" 2>/dev/null; then
            echo "The client did not save at checkpoint $target." >&2
            exit 1
        fi
        xdotool key e
        sleep 0.3
    done
    echo "The client reached checkpoint $target."
    cleanup_client
}

cleanup_client() {
    local status=0
    kill "$game"
    wait "$game" || status=$?
    game=
    # GNU timeout reports 128 + SIGTERM. uutils returns the signal number.
    [[ $status == 143 || $status == 15 ]]
}

start
xdotool key Down Return
through_door 4091
start
xdotool mousemove --window "$window" 180 370 click 1
through_door 4090

# New Game stays selected even when Continue is available.
start
xdotool key Return
sleep 1
test ! -e "$save"
cleanup_client

printf 'TIMLE1 2' > "$save"
start
# With no Continue button, the fourth row is Quit.
xdotool mousemove --window "$window" 180 470 click 1
wait "$game"
game=
echo "The client quit through the menu with a damaged checkpoint."
