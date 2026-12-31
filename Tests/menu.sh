#!/usr/bin/env bash
# Run on a private Xvfb display without a window manager.
set -euo pipefail

icon_test="$(realpath "$(dirname "$0")/window_icon.py")"
cd "${1:?pass the game install directory}"
client=$PWD/TIMLE

# The ordinary client reads the save on entry to the menu.
export XAUTHORITY="${XAUTHORITY:-$HOME/.Xauthority}"
test_home=$(mktemp -d)
export HOME="$test_home" XDG_DATA_HOME="$test_home/data"
trap 'rm -rf -- "$test_home"' EXIT

start_game() {
    timeout -k 2s 30s "$client" &
    game=$!
    trap 'kill "$game" 2>/dev/null || true; wait "$game" 2>/dev/null || true; rm -rf -- "$test_home"' EXIT
    window=$(timeout 15s xdotool search --sync --onlyvisible --classname '^TIMLE$')
    timeout 5s xdotool windowfocus --sync "$window"
}

check_window() {
    local title
    /usr/bin/python3 -B "$icon_test" "$PWD" "$window"
    title=$(timeout 2s xdotool getwindowname "$window")
    if [[ $title != "TIMLE Legacy" ]]; then
        echo "Expected TIMLE Legacy on window $window, got '$title'." >&2
        return 1
    fi
    if [[ $(timeout 2s xdotool search --onlyvisible --class '^TIMLE$') != "$window" ]]; then
        echo "Expected X11 class TIMLE on window $window." >&2
        return 1
    fi
}

wait_for_quit() {
    local status=0
    wait "$game" || status=$?
    trap 'rm -rf -- "$test_home"' EXIT
    if (( status == 124 )); then
        echo "Timed out waiting for TIMLE to quit after $1." >&2
    fi
    return "$status"
}

# SFML replaces the X11 window even when both modes have the same size.
wait_for_replacement() {
    local width=$1 height=$2 position=${3:-} candidate geometry
    local deadline=$((SECONDS + 10))
    while (( SECONDS < deadline )); do
        if ! kill -0 "$game" 2>/dev/null; then
            echo "TIMLE exited before it opened a new window." >&2
            return 1
        fi
        if candidate=$(timeout 2s xdotool search --onlyvisible --classname '^TIMLE$') &&
           [[ $candidate != "$window" ]] &&
           [[ $(timeout 2s xdotool getwindowfocus -f) == "$candidate" ]] &&
           geometry=$(timeout 2s xdotool getwindowgeometry --shell "$candidate") &&
           [[ $geometry == *"WIDTH=$width"$'\n'"HEIGHT=$height"$'\n'* ]] &&
           [[ $geometry == *"$position"* ]]; then
            window=$candidate
            check_window
            return
        fi
        sleep 0.05
    done
    echo "Timed out waiting for a new focused ${width}x${height} window after $window." >&2
    echo "${geometry:-No replacement had focus.}" >&2
    return 1
}

click_at() {
    timeout 5s xdotool mousemove --window "$window" "$1" "$2" click 1
}

install_dir=$PWD
mkdir "$test_home/empty"
cd "$test_home/empty"
echo "Start the installed game from an empty directory and choose Quit."
start_game
timeout 5s xdotool key --window "$window" space Up Return
wait_for_quit "the keyboard shortcut"
cd "$install_dir"

start_game
echo "In the regular build the grave key leaves the title like any other key."
timeout 5s xdotool key --window "$window" grave Up Return
wait_for_quit "the grave key on the title"

start_game
check_window
desktop=$(timeout 5s xdotool getdisplaygeometry)
read -r width height <<< "$desktop"
echo "Resize the menu and switch to fullscreen and back with F11."
timeout 5s xdotool windowmove "$window" 31 23
timeout 5s xdotool key --window "$window" space
timeout 5s xdotool windowsize --sync "$window" 1024 768
timeout 5s xdotool key --window "$window" F11
wait_for_replacement "$width" "$height"
timeout 5s xdotool key --window "$window" F11
wait_for_replacement 1024 768 $'X=31\nY=23\n'

# At 1024 by 768 the interface starts 96 pixels below the top.
echo "Apply fullscreen in Settings and return to the same window with F11."
# A release from the menu must not start a key binding in Settings.
timeout 5s xdotool keydown Return
click_at 160 396  # Settings
timeout 5s xdotool keyup Return
click_at 480 236  # Window mode
click_at 512 236  # Fullscreen
click_at 160 572  # Apply
wait_for_replacement "$width" "$height"
timeout 5s xdotool key --window "$window" F11
wait_for_replacement 1024 768 $'X=31\nY=23\n'
click_at 160 612  # Back to menu

echo "Click Quit on the scaled menu."
click_at 96 476
wait_for_quit "the click on Quit at (96, 476)"
