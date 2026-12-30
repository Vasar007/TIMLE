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
    timeout --preserve-status -k 2s 50s ./TIMLE > "$home/client.log" 2>&1 &
    game=$!
    window=$(timeout 15s xdotool search --sync --onlyvisible --classname '^TIMLE$')
    timeout 5s xdotool windowfocus --sync "$window"
    xdotool mousemove --window "$window" 850 500 key space
}

wait_for_scene() {
    local deadline=$((SECONDS + 30))
    until grep -Fxq "$1" "$home/client.log"; do
        if (( SECONDS >= deadline )) || ! kill -0 "$game" 2>/dev/null; then
            echo "The client did not report '$1'." >&2
            cat "$home/client.log" >&2
            exit 1
        fi
        sleep 0.1
    done
    echo "$1"
}

wait_for_quit() {
    local status=0
    wait "$game" || status=$?
    game=
    if (( status != 0 )); then
        echo "TIMLE did not quit normally after $1 (status $status)." >&2
        cat "$home/client.log" >&2
        exit 1
    fi
}

through_door() {
    local target=$1
    # The loading state ignores E. Stop as soon as the other door saves.
    local deadline=$((SECONDS + 30))
    until grep -q "^TIMLE1 2 $target " "$save"; do
        if (( SECONDS >= deadline )) || ! kill -0 "$game" 2>/dev/null; then
            echo "The client did not save at checkpoint $target." >&2
            cat "$home/client.log" >&2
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

# Start at the original spawn and return to the menu without earning a checkpoint.
cp "$save" "$home/castle"
start
xdotool key Return
wait_for_scene 'Level 1 starts at 400,1024.'
if grep -q '^Gate 678 ' "$home/client.log"; then
    echo "The golem gate closed before the first fight." >&2
    exit 1
fi
xdotool key Escape Down Return Up Return
wait_for_quit "returning from a new game to the menu"
cmp "$home/castle" "$save"

# A separate fixture resumes after the pedestal. The gate must fill the gap
# between the cave ceiling at y=2368 and the floor at y=2448.
printf '%s\n' 'TIMLE1 1 2 3 111110010000000000 1 1 9 1 2 3 4 5 6 7 8 9 2870725429' > "$save"
start
xdotool key Down Return
wait_for_scene 'Level 1 starts at 8060,1184.'
wait_for_scene 'Gate 678 is solid at 8848,2368 (16x80).'
xdotool key Escape Down Return Up Return
wait_for_quit "resuming after the golem"

printf 'TIMLE1 2' > "$save"
start
# With no Continue button, the fourth row is Quit.
xdotool mousemove --window "$window" 180 470 click 1
wait_for_quit "clicking Quit with a damaged checkpoint"
echo "The client quit through the menu with a damaged checkpoint."
