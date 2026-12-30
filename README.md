# TIMLE Legacy

[![Build and test](https://github.com/Vasar007/TIMLE/actions/workflows/build.yml/badge.svg?branch=master)](https://github.com/Vasar007/TIMLE/actions/workflows/build.yml)
[![CodeQL](https://github.com/Vasar007/TIMLE/actions/workflows/codeql.yml/badge.svg?branch=master)](https://github.com/Vasar007/TIMLE/actions/workflows/codeql.yml?query=branch%3Amaster)

TIMLE Legacy is the original C++17 and SFML version of This Is My Last
Escapade, a 2D platform game. Follow Arantir through the Eastern Valley,
the castle and the mountains to face the king. The story is in Russian.

- [Build and test](#build-and-test) on Linux or Windows, then
  [play the game](#controls-and-saves). The executable is `TIMLE`.
- [Build the developer client][build] or [download it for Windows][download].
- Try [one castle door][door], [replay both routes from the title][routes]
  or open the [developer console][console].

[build]: Docs/TIMLE%20-%20Replays.md#build-the-developer-client
[download]: Docs/TIMLE%20-%20Replays.md#download-the-windows-developer-client
[door]: Docs/TIMLE%20-%20Replays.md#start-near-a-fault
[routes]: Docs/TIMLE%20-%20Replays.md#finish-and-restart
[console]: Docs/TIMLE%20-%20Replays.md#use-the-developer-console

## Screenshots

| Main menu                                                          |
|--------------------------------------------------------------------|
| ![Main menu of the game](Media/1.Main_menu.png "Main menu")        |

| In game, in the meadow                                            |
|--------------------------------------------------------------------|
| ![Casual play in the meadow](Media/2-1.In_game.png "in the meadow")|

| In game, in the cave                                              |
|--------------------------------------------------------------------|
| ![Casual play in the cave](Media/2-2.In_game.png "in the cave")    |

| In game, fight with Golem                                         |
|--------------------------------------------------------------------|
| ![Casual fight with Golem](Media/3-1.Boss.png "fight with Golem")  |

| In game, fight with Shadow                                        |
|--------------------------------------------------------------------|
| ![Casual fight with Shadow](Media/3-2.Boss.png "fight with Shadow")|

## Build and test

Use CMake 3.28 or later and a 64-bit C++17 compiler. On Windows,
use Visual Studio with the Desktop development with C++ workload.
On Ubuntu 24.04, install the build tools and libraries for SFML.

```sh
sudo apt-get update
sudo apt-get install build-essential cmake libx11-dev libxrandr-dev libxcursor-dev \
  libgl-dev libudev-dev libfreetype-dev libopenal-dev libflac-dev libvorbis-dev
```

Run these commands from the repository root. The first command downloads
[SFML](https://www.sfml-dev.org/) and Catch2.
The source tree includes TinyXML. The tests read the original
[Tiled](https://www.mapeditor.org/) maps and run without a display.

```sh
cmake -S . -B out/build -DCMAKE_BUILD_TYPE=Release -DTIMLE_DEVELOPER=OFF
cmake --build out/build --config Release --parallel 2
ctest --test-dir out/build -C Release --no-tests=error --output-on-failure
cmake --install out/build --config Release --prefix out/game
```

To use an installed copy of SFML 2.6.2, add `-DTIMLE_SYSTEM_SFML=ON`
to the CMake configuration command. Make its runtime libraries
available on your system. To build without tests, add `-DBUILD_TESTING=OFF`.

The game in `out/game` rejects replay commands. The [developer build][build]
uses separate folders for the build and the installed game.

The Linux job runs [clang-tidy](.clang-tidy) on both game builds
and their tests. The analyzer reads assertions even in Release
builds. The compiler still uses the normal Release flags.
Clang diagnostics can also stop the build.

To run the same checks, install clang-tidy and use a new build
folder with Ninja or Makefiles. If the tool has a version suffix,
add `-DTIMLE_CLANG_TIDY_EXECUTABLE=/path/to/clang-tidy` to the
first command.

```sh
cmake -S . -B out/tidy -DCMAKE_BUILD_TYPE=Release -DTIMLE_CLANG_TIDY=ON
cmake --build out/tidy --parallel 2
cmake -S . -B out/tidy -DTIMLE_DEVELOPER=ON
cmake --build out/tidy --parallel 2
```

To test each TMX file in `TIMLE/Levels` without a game build, use
Python 3 with no extra packages. Run `python3 -B Tests/test_campaign_maps.py -v`
on Linux or `py -3 -B Tests/test_campaign_maps.py -v` on Windows.
The Linux job in GitHub Actions runs this test.
It compares each layer with the map size and makes sure that
its tile IDs fit the PNG tile sheet.

## Controls and saves

In `out/game`, run `./TIMLE` on Linux or `.\TIMLE.exe` on Windows.
You can also start the game by its full path from an empty folder.
TIMLE reads `Levels` and `Media` beside the executable unless the working
directory contains either one. In that case, TIMLE reads both from the
working directory and does not replace missing files with installed copies.
The developer build uses the working directory for relative input and
output paths and for console captures. Do not name a recording `Levels`
or `Media`. On Windows, use an installation path that
the system code page can represent.

Press Space or click the title screen to open the menu. Use the arrow
keys to select an item and Enter to choose it. To click a button, press
and release the left mouse button on it.

Press Up to jump, Space to shoot and E to use a door or pull the lever.
Hold Left or Right to walk. Hold either Shift key as you walk to run
on the ground. Release Shift to walk again. If you assign a Shift key
to another action in Settings, that key only performs that action.

On the tower stairs, hold Left or Right to climb. At a landing, hold
Down with the direction key to take the stairs back down.

Select `Играть` to start a new game. The first successful checkpoint
save in the new game replaces the old save.
To resume a saved game, press Down once and select `Продолжить`.
This button appears only if the game can read a valid checkpoint.

The game saves after the conversation with Heinrich and after the return
from the golem's pedestal. It also saves at the next level entrance and
at checkpoints in the castle and mountains. If you earn a rune and
return to the same checkpoint, the game saves the rune there.
Death and Game Over leave the last save intact. The ending clears it.
The game keeps the hero's remaining lives, quests, choices, runes and
completed dialogs. Ordinary enemies return when the level loads.

On Linux, the game uses `$XDG_DATA_HOME/TIMLE/checkpoint` or
`$HOME/.local/share/TIMLE/checkpoint`. On Windows, it uses
`%LOCALAPPDATA%\TIMLE\checkpoint`. Developer builds ignore player saves.

Resize the window by its edges. Press F11 to switch to fullscreen or
return to the previous window size and position. If the resolution list
is open, close it before you press F11. If the window loses focus,
the game pauses. After you return to the game or switch modes, release any
keys you held down and press them again.

To edit the installed game, open `Media/Texts/interface.xml` for menu and
key labels or `Media/Texts/dialogs.xml` for speakers, lines, choices and
triggers. Follow the comments in each file. Save your changes as UTF-8
and restart the game.

## Runtime and window tests

The Windows build needs the Microsoft Visual C++ Redistributable
for the target architecture. The Linux build uses the system libraries
for X11, Xrandr, Xcursor, OpenGL, udev, FreeType, OpenAL, FLAC,
Ogg and Vorbis. The Ubuntu command above installs them.

On Ubuntu 24.04, run the installed game on a virtual display from the
repository root. Use a private display without a window manager. The test
focuses the game window before it sends keys. It tests keyboard navigation,
resizing, F11, fullscreen in Settings and a click on Quit. Each new window
must have focus, the title `TIMLE Legacy` and the rider icon.

```sh
sudo apt-get install xvfb xauth xdotool x11-utils python3-pil libgl1-mesa-dri
LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null xvfb-run -a bash Tests/menu.sh out/game
```

To test a restart, use the normal Linux installation. This test creates
a temporary home with a save at the castle cellar door. It selects
`Продолжить`, presses E and waits for checkpoint 4091. It restarts the
game, clicks `Продолжить` and takes the door back to checkpoint 4090.
It starts a new game and makes sure that the castle save survives.
A separate save tests the closed gate after the golem fight.
The last run tests the menu with a damaged save.

```sh
LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null xvfb-run -a bash Tests/restart.sh out/game
```

[![CodeFactor](https://www.codefactor.io/repository/github/vasar007/TIMLE/badge)](https://www.codefactor.io/repository/github/vasar007/TIMLE)

## License information

This project uses the [Apache License 2.0](LICENSE).

[![FOSSA Status](https://app.fossa.io/api/projects/git%2Bgithub.com%2FVasar007%2FTIMLE.svg?type=shield)](https://app.fossa.io/projects/git%2Bgithub.com%2FVasar007%2FTIMLE?ref=badge_shield)
