# Record and replay TIMLE Legacy

Use a developer build to reproduce a fault with the real SFML client.
The default build rejects replay commands. Each run needs a display,
a working OpenGL driver and a new output directory.

- [Download the Windows developer client](#download-the-windows-developer-client)
- [Build the developer client](#build-the-developer-client)
- [Follow the campaign](#follow-the-campaign)
- [Play through the castle](#play-through-the-castle)
- [Finish and restart](#finish-and-restart)
- [Record keys and watch a run](#record-keys-and-watch-a-run)
- [Use the developer console](#use-the-developer-console)
- [Rebuild an input tape](#rebuild-an-input-tape)
- [Start near a fault](#start-near-a-fault)
- [Walk up the stairs in level 3](#walk-up-the-stairs-in-level-3)
- [Read a difference](#read-a-difference)

## Download the Windows developer client

Sign in to GitHub. In Actions, open a successful “Build and test” run
for the commit you want on `master`. Under “Artifacts”, download the
archive that starts with `TIMLE-developer-windows-`. For ordinary play,
use `TIMLE-windows-`. If the archive expired, build from source.

Install the x64 Microsoft Visual C++ Redistributable. Extract the entire
archive into a separate folder. Open PowerShell in the folder that contains
`TIMLE.exe` and run `.\TIMLE.exe`. Press the key left of 1 to open the
[developer console](#use-the-developer-console).

For the input examples, open the commit link in the workflow run.
Browse the files at that revision and download the source ZIP.
Extract the [Tests/Replays](../Tests/Replays) folder beside `TIMLE.exe`.
Open Git Bash in the folder that contains `TIMLE.exe`. Replace
`../../Tests/Replays` with `./Replays` in the commands.
You can record your own input without the example files.

## Build the developer client

Install the tools in the [build instructions](../README.md#build-and-test).
Use a Git checkout. Run these commands from its root.

```sh
cmake -S . -B out/developer-build -DCMAKE_BUILD_TYPE=Release -DTIMLE_DEVELOPER=ON
cmake --build out/developer-build --config Release --parallel 2
ctest --test-dir out/developer-build -C Release --no-tests=error --output-on-failure
cmake --install out/developer-build --config Release --prefix out/developer-game
```

For the full Linux test, install Python 3, Pillow and the
[virtual display packages](../README.md#runtime-and-window-tests).
Run the test from the repository root. It uses `xdotool` to send keys
to a private Xvfb display.
Test discovery skips these tests without a client.

```sh
sudo apt-get install python3-pil
LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null xvfb-run -a /usr/bin/python3 -B Tests/test_replay.py \
  out/developer-game/TIMLE
```

By default, the test removes its files at the end. To keep the runs
and logs, add `--output out/developer-build/replay-evidence`.

After installation, run `cd out/developer-game` from the repository root.
For a download, stay in the folder with `TIMLE.exe`. Use Bash on Linux
or Git Bash on Windows for the shell examples. In PowerShell, use
`.\TIMLE.exe` in place of `./TIMLE` for individual game commands.
Try [one door](#start-near-a-fault) or [both full routes](#finish-and-restart).

## Follow the campaign

The [campaign script](../Tests/Replays/level-one.input) starts at the
title and takes the hero through level 1. The first command runs the
script on Linux. The second repeats the recorded input and compares
the game state at each tick (one game update) with the first run.
If the hero never reaches level 2, both commands fail.

```sh
./TIMLE --play ../../Tests/Replays/level-one.input first --expect-level 2 --capture 12638
./TIMLE --replay first second --expect-level 2 --capture 12638
```

The loading screen waits without consuming input. To find an event in
`first/trace.txt`, use the tick as the line number. In the script,
line 1 holds the header. Each line after it can cover many ticks.

| Script lines | Trace ticks | What happens on Linux |
| --- | --- | --- |
| 2 to 5 | 1 to 4 | The title, menu, loading screen and game appear in order. |
| 11 and 16 | 110 and 348 | The hero rises in a jump and later takes the first hit. |
| 136 and 137 | 5068 and 5069 | The hero dies and returns at the checkpoint at `x=5056`. |
| 168 to 173 | 7396 to 7402 | The hero reaches the next dialog and makes a choice. |
| 267 | 11512 and 11881 | The sixth hit defeats the Shadow. The game then marks the quest complete. |
| 272 | 12253 | The hero finishes level 1. |
| 273 to 275 | 12554 to 12638 | Level 2 starts loading at 12554. Dialog 10 is open at 12638. |

The six hits at ticks 11272, 11320, 11368, 11416, 11464 and 11512
each take 25 health points. To test the other boss, run the
[dark golem script](../Tests/Replays/dark-golem.input) from its
approach in the cave. The arrow hits on tick 236. The health bar
shows the new value on tick 237. This scene does not count as
campaign progress.

```sh
./TIMLE --play ../../Tests/Replays/dark-golem.input golem --scene 1:at:8870,2434 --capture 237
```

In `first/frame-12638.png`, dialog 10 shows the narrator (`Повествование`).
The first line starts with “Вы входите в замок у перевала.”

## Play through the castle

The [castle moves](../Tests/Replays/castle.moves) start at dialog 10.
Append them to the first level input without a second header. Run
these commands from the same installed directory as above.

```sh
cat ../../Tests/Replays/level-one.input ../../Tests/Replays/castle.moves > castle.input
./TIMLE --play castle.input castle --expect-level 3
./TIMLE --replay castle again --expect-level 3
```

The hero crosses the first cellar, climbs the west tower and defeats
the guards. At the east tower, hold Down with each direction to descend.
The recording takes the second cellar route, collects the golem rune
and clears the fire hall. The last scene is the mountain entrance.
The visit to Heinrich in the first cellar is optional.

To take the dark golem route, find the consecutive lines
`12 - Return` and `138 Right -` in a copy of the first level input.
Replace both lines with the [detour](../Tests/Replays/golem-detour.moves).
Then append the castle moves. The hero brings the golem rune from
the valley, so the archer who carries it near the fire hall is absent.

## Finish and restart

Both routes passed on Linux. For another platform, see the
[replay limits](#rebuild-an-input-tape).

Run these commands in `out/developer-game` or the
[download folder](#download-the-windows-developer-client) with its scripts.
Both runs use the original level 1 and castle scripts without the
[golem detour](#play-through-the-castle).
The [direct route](../Tests/Replays/mountain.moves) climbs from
the gray halls into the blue caves. The [lever route](../Tests/Replays/lever.moves)
goes right, opens the return door and rejoins the climb. If you play
by hand, press E at the lever. Release E before you use the door.

```sh
scripts=../../Tests/Replays
cat "$scripts/level-one.input" "$scripts/castle.moves" \
  "$scripts/mountain.moves" > direct.input
cat "$scripts/level-one.input" "$scripts/castle.moves" \
  "$scripts/lever.moves" > lever.input
./TIMLE --play direct.input direct
./TIMLE --replay direct direct-repeat
./TIMLE --play lever.input lever
./TIMLE --replay lever lever-repeat
```

After the king falls, Arantir climbs to the upper terrace. In the
ending he takes the crown and sits on the throne. The direct route
pauses and shows all four lines. The lever route skips to the menu.
Both scripts then start a new game, so the final level alone cannot
prove a win. To watch the direct route, run `./TIMLE --watch direct view`.

In each run folder, look for these signs in order.

1. For a start from the title, `run.txt` has an empty `scene=` line.
   The first row of `trace.txt` shows `scenes=/Title`.
2. At victory, one row of `trace.txt` shows `level=3`, `dialog=33`,
   `status=3`, `rune=1` and `kingDefeated=1`. Look for `lever=0` on the
   direct route and `lever=1` on the lever route.
3. After `scenes=/Menu`, the last row shows `level=1`, `scenes=/Game`,
   `status=0`, `lives=3`, `hp=1000` and only zeros in `quests=`.

## Record keys and watch a run

The first command opens the title with seed 42. Play with the
keyboard and press F10 to finish. The viewer renders every tick.
The profiler writes the time for each update and render call in
microseconds to `timing/profile.csv`.

```sh
./TIMLE --record 42 live
./TIMLE --watch live viewer
./TIMLE --profile live timing
```

## Use the developer console

Start `./TIMLE` without arguments in the developer build. Press the
key left of 1 (grave, tilde or Ё). Play stops while you type. Press
Enter to run a command. Press Esc or the same key to close the panel.
Up and Down recall commands from this process. Left, Right, Home and End
move the cursor. Backspace removes one character. Delete clears the line.
The panel stays open across focus changes. Press a movement key again
after you close it. To use F11, turn off the console pause and close
the panel. If you used `pause` or `step`, enter `resume` before you
close the panel.

You can type the command word in English or Russian. Use the same
arguments in both layouts.

| Command | Russian alias | Result |
| --- | --- | --- |
| `help` | `помощь` | List commands in the panel. |
| `status` | `статус` | Show the map, hero, quests, tick and seed. Print the state to standard output. |
| `scene 2:object:3987` | `сцена` | Start a new game at a [scene location](#start-near-a-fault). |
| `checkpoint heinrich` or `checkpoint golem` | `точка` | Start at a level 1 checkpoint. |
| `teleport 1121 5025` | `перенос` | Move the hero on level 2. Use the top left corner in pixels on the current map. |
| `retry` | `повтор` | Use the last earned checkpoint in level 1. Otherwise, use the selected scene on this map or the map start. |
| `pause` | `пауза` | Keep the game still after the panel closes. |
| `step` | `шаг` | Run one update with no keys held and stay paused. |
| `resume` | `продолжить` | Resume play after you close the panel. |
| `capture take` | `запись` | Restart the selected scene and record game input in a new folder named `take`. |

`scene`, `checkpoint` and `retry` keep your key bindings and select the
start for the next capture. You can retry from the Game Over screen.
The main menu clears the selection and the earned checkpoint.

At tick zero, some enemies can block a landing before their sprites
appear. Use `step` to see them after the first game update.

Wait for the map to load before you move the hero or start a recording.
For example, enter `scene 2:object:3987`, then `capture take`. The recording
uses the original seed and default keys. It starts at the selected scene,
so it excludes earlier steps and teleports. For the folder name, use
letters A to Z or a to z, digits, `-` or `_`.
Press F10 to finish and exit. If capture fails or stops before the
first tick, it can leave an incomplete folder. Choose a new name for
the next recording. The game never overwrites an existing folder.
Run `./TIMLE --replay take repeat` to compare the result.

The console locks during recording and playback. A console recording
always includes its starting scene in `run.txt`, so it cannot satisfy
`--expect-level`. To record a campaign from the title, use
[`--record` without a scene](#record-keys-and-watch-a-run).

## Rebuild an input tape

For an exact replay, use the same platform and compiler as the recording.
The map files must match byte for byte, down to the line endings.
On another platform or with new maps, use `--play` to make a new trace
from the recorded keys. The hero can take a different route.

If an older trace lacks the sprite fields below, keep the input tape.
Run `--play RUN/input.txt` with the original scene and a new output
directory before you use `--replay`. Replay compares entire trace lines.

If a recording stops before `run.txt` contains `ticks=`, use
`--play RUN/input.txt` with a new output directory. Replace `RUN` with
the recording directory. If you used `--scene`, supply the same scene.
For example, retry the input from `live` and compare the new run.

```sh
./TIMLE --play live/input.txt retry
./TIMLE --replay retry retry-repeat
```

To replace a section of the campaign, record the route from the title
with seed 42. Run the new `input.txt` with `--play` and locate the
section in the new trace. The tape starts with `timle.tape 1 42`.
Each subsequent line records one tick with held keys and ordered events
such as `+Right` for a press and `-Right` for a release.

For a shorter script, follow the [jump example](../Tests/Replays/jump.input).
Keep the `timle.input 1 42` header. Each row gives the duration in ticks,
the held keys and the keys to tap once at the start of the row.
Use commas between keys and a dash for an empty list. Changes to held
keys generate their own press and release events. Run the edited script
with `--play` and compare the milestones with the recording.

With the default controls, use `10 Right,LShift -` to run right for
10 ticks on the ground. Use `10 Left,RShift -` to run back. Either
Shift key works in both directions. Shift has no effect on jump speed.

## Start near a fault

Run these two commands in `out/developer-game` or the
[download folder](#download-the-windows-developer-client) with its scripts.
The first starts next to door 3987 on level 2.
It presses E and saves a frame after arrival at door 3988.
A replay uses the same starting scene. An isolated run cannot
satisfy `--expect-level`. It changes no map or player save.

```sh
./TIMLE --play ../../Tests/Replays/door.input door --scene 2:object:3987 --capture 85
./TIMLE --replay door door-repeat --capture 85
```

Look for `door=3988` on the last line of `door/trace.txt` and open
`door/frame-85.png`. To record your own input, choose one of these
starting points. Press F10 to finish.

```sh
./TIMLE --record 42 start --scene 2
./TIMLE --record 42 checkpoint --scene 1:heinrich
./TIMLE --record 42 key --scene 1:start+commander
./TIMLE --record 42 position --scene 2:at:1121,5025
```

Use `1:golem` for the checkpoint after the golem fight. A position
needs solid ground and space for the hero. If the center of an object is blocked,
the game can place the hero nearby.

## Walk up the stairs in level 3

The [contributor map](https://github.com/Vasar007/TIMLE/issues/34#issuecomment-497723056)
uses the original tile sheet. It adds a third map hash, so start a new
recording from the input script. The isolated start does not count
as a run from the title.

```sh
./TIMLE --record 42 mountains --scene 3
printf 'timle.input 1 42\n2 - -\n369 Left -\n10 - -\n' > left.input
printf 'timle.input 1 42\n2 - -\n74 Right -\n10 - -\n' > right.input
./TIMLE --play left.input climb-left --scene 3:at:6140,4290 --capture 371
./TIMLE --play right.input climb-right --scene 3:at:6048,3842 --capture 76
```

The left flight crosses objects 5049 to 5047. The right flight uses
rectangles that Tiled rotates 180 degrees around the object origin.
Both climbs need only a direction key.

## Read a difference

The run directory contains `run.txt` with the build revision,
map fingerprints, seed, time step, starting scene and completed
tick count. The client writes held keys and ordered key events
to `input.txt` and game state to `trace.txt`.
The build revision is the full Git commit ID. A `-dirty` suffix means
that tracked files differed from the commit at build time.
Untracked files do not affect the label.

If two ticks differ, the command exits with an error.
Open `difference.txt` in the new output directory and compare
the two build revisions and the expected and actual state. If the
window is open at the first differing tick, the client also saves
the frame for that tick.

The `changes` field records pushes, pops and clears in order.
The `contacts` field lists map object IDs. Negative IDs identify
objects created during play. The `hits` field lists actor contacts
as `type@x,y:damage`. Zero means contact without damage.
A fall can cost health with only a ground contact.
The `actors` field uses the same format with remaining health
in place of damage. Type numbers follow
[`Type::ID`](../TIMLE/SourceFiles/Mechanics/data_tables.hpp).

`heroPose` records the sprite position in world pixels, the signed
horizontal scale, the local origin and the texture rectangle. Each pair
uses x then y. Each rectangle uses left, top, width and height.
The hero uses different texture rows for each direction.

`poses` lists dwarves, dwarf archers, commanders and mages in view.
For dark archers it also covers 150 pixels beyond each edge of the
view, because they can start a shot from there.
Each entry uses `type@health,body,pose|`. The body is the collision
rectangle in world pixels. The pose uses the same fields as `heroPose`.
A negative scale faces right for dwarves and left for dark archers and mages.

`magic` lists homing arrows as `x,y|` in world pixels. A tick without
a homing arrow omits the field.

`blood` lists nearby effects as `centerX,centerY,opacity|` in world
pixels. Opacity ranges from 0 to 255. On the tick of the fatal hit,
the new effect is still invisible and can report zero coordinates.
Use the body from that tick. Compare it with the effect on a later
tick with positive opacity.
