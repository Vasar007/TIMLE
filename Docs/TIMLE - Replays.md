# Record and replay the game

Use a developer build to reproduce a fault with the real SFML client.
The default build rejects replay commands. Each run needs a display,
a working OpenGL driver and a new output directory.

- [Build the developer client](#build-the-developer-client)
- [Follow the campaign](#follow-the-campaign)
- [Record keys and watch a run](#record-keys-and-watch-a-run)
- [Start near a fault](#start-near-a-fault)
- [Read a difference](#read-a-difference)

## Build the developer client

Install the tools in the [build instructions](../README.md#build-and-test).
Use a Git checkout. Run these commands from its root.

```sh
cmake -S . -B out/build -DCMAKE_BUILD_TYPE=Release -DTIMLE_DEVELOPER=ON
cmake --build out/build --config Release --parallel 2
ctest --test-dir out/build -C Release --no-tests=error --output-on-failure
cmake --install out/build --config Release --prefix out/game
```

On Linux, use the following command to test the installed client with
Python 3, a virtual display and silent audio. Run it from the root.

```sh
LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null xvfb-run -a python3 -B Tests/test_replay.py out/game/TIMLE
```

For the remaining examples, change to `out/game`.
On Windows, use `.\TIMLE.exe` in place of `./TIMLE`.

## Follow the campaign

The input script starts at the title, enters the game, defeats
the Shadow and reaches the first conversation in level 2.
The second command plays only the recorded keys and events.
If the hero never reaches level 2, both commands fail.

```sh
./TIMLE --play ../../Tests/Replays/level-one.input first --expect-level 2 --capture 14270
./TIMLE --replay first second --expect-level 2 --capture 14270
```

Each tick runs one game update. The loading screen waits for its
worker without consuming player input from the recording.
The first line of a script gives the format, version and random seed.
Each row gives a duration in ticks, held keys and keys to tap once
at the start of the row. Use commas between keys and a dash for
an empty list. See the [jump script](../Tests/Replays/jump.input).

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

## Start near a fault

The first command starts next to door 3987 on level 2.
It presses E and saves a frame after arrival at door 3988.
A replay uses the same starting scene. An isolated run cannot
satisfy `--expect-level`. It changes no map or player save.

```sh
./TIMLE --play ../../Tests/Replays/door.input door --scene 2:object:3987 --capture 85
./TIMLE --replay door door-repeat --capture 85
./TIMLE --record 42 start --scene 2
./TIMLE --record 42 checkpoint --scene 1:heinrich
./TIMLE --record 42 key --scene 1:start+commander
./TIMLE --record 42 position --scene 2:at:1121,5025
```

Use `1:golem` for the checkpoint after the golem fight. A position
needs solid ground and space for the hero. If the center of an object is blocked,
the game can place the hero nearby.

## Read a difference

The run directory contains `run.txt` with the build revision,
map fingerprints, seed, time step, starting scene and completed
tick count. The client writes held keys and ordered key events
to `input.txt` and game state to `trace.txt`.

If two ticks differ, the command exits with an error.
Open `difference.txt` in the new output directory and compare
the expected and actual state. If the window is open, the client
also saves the frame for that tick.
