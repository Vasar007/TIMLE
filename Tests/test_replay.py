"""
Run this script with the installed developer client on a private Xvfb display
with xdotool, OpenGL, audio and Pillow. Discovery skips the suite without a client.
"""

import argparse
from collections import deque, namedtuple
import csv
import filecmp
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest
import xml.etree.ElementTree as ET


SCRIPTS = Path(__file__).resolve().parent / "Replays"
Pose = namedtuple("Pose", "x y scale origin_x origin_y left top width height")
Enemy = namedtuple("Enemy", "hp x y width height pose")


def parse_state(row):
    fields, _, keys = row.rstrip().partition(" input=")
    return dict((field.split("=", 1) for field in fields.split()), input=keys)


def text_id(value):
    """Match the trace's FNV-1a identity for the unwrapped UTF-8 string."""
    result = 14695981039346656037
    for byte in value.encode("utf-8"):
        result = ((result ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return str(result)

def enemy_on_floor(row, kind, floor, min_x, max_x=float("inf")):
    matches = []
    for entry in row["poses"].split("|"):
        actor, _, values = entry.partition("@")
        if actor == str(kind):
            hp, x, y, width, height, *sprite = map(float, values.split(","))
            # The dark archer moves just over one pixel above its floor during patrol.
            on_floor = abs(y + height - floor) <= (2 if kind == 14 else 0)
            if on_floor and min_x <= x <= max_x:
                matches.append(Enemy(hp, x, y, width, height, Pose(*sprite)))
    if len(matches) != 1:
        raise AssertionError(f"Tick {row['tick']}: expected one actor of type {kind} "
                             f"on floor {floor}, found {matches}")
    return matches[0]


def arrow_positions(row, y):
    return [float(x) for x, top in re.findall(r"(?:^|,)16@([\d.]+),([\d.]+):", row["actors"])
            if float(top) == y]


def magic_arrows(row):
    return [tuple(map(float, xy.split(","))) for xy in row.get("magic", "").split("|") if xy]


def magic_releases(rows, origin):
    # Homing arrows stay at the launch point until their first steering update.
    at_origin = []
    for row in rows:
        count = sum(abs(x - origin[0]) < 0.01 and abs(y - origin[1]) < 0.01
                    for x, y in magic_arrows(row))
        if count > 1:
            raise AssertionError(f"Overlapping shots at {origin} on tick {row['tick']}")
        at_origin.append(count)
    return [i for i, present in enumerate(at_origin) if present and (i == 0 or not at_origin[i - 1])]


def state(directory, tick):
    with (directory / "trace.txt").open() as trace:
        for i, row in enumerate(trace, 1):
            if i == tick:
                return parse_state(row)
    raise AssertionError(f"Missing tick {tick} in {directory}")


def rocks(frame):
    return [(float(x), float(y)) for x, y in
            re.findall(r"(?:^|,)21@([0-9.]+),([0-9.]+):", frame["actors"])]


def xdotool(*args):
    return subprocess.run(["xdotool", *args], check=True, stdout=subprocess.PIPE,
                          text=True, timeout=15).stdout.strip()


def wait_for(process, run, description, matches):
    trace = run / "trace.txt"
    deadline = time.monotonic() + 30
    last = "no complete tick"
    offset = 0
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise AssertionError(f"Client exited with {process.returncode} before {description}")
        if trace.exists():
            with trace.open() as stream:
                stream.seek(offset)
                while (row := stream.readline()).endswith("\n"):
                    offset = stream.tell()
                    current = parse_state(row)
                    last = f"tick {current['tick']} in {current['scenes']}"
                    if matches(current):
                        return current
        time.sleep(0.01)
    raise AssertionError(f"Timed out waiting for {description} in {run}, last saw {last}")


class ReplayTests(unittest.TestCase):
    client = None
    output = None

    def setUp(self):
        if self.client is None:
            self.skipTest("Run test_replay.py with the installed developer executable.")
        self.game = self.client.parent
        if self.output is None:
            directory = tempfile.TemporaryDirectory()
            self.addCleanup(directory.cleanup)
            self.root = Path(directory.name)
        else:
            self.output.mkdir(parents=True, exist_ok=True)
            self.root = Path(tempfile.mkdtemp(prefix=self._testMethodName + "-", dir=self.output))

    def copy_texts(self):
        self.game = self.root / "game"
        media = self.game / "Media"
        media.mkdir(parents=True)
        (self.game / "Levels").symlink_to(self.client.parent / "Levels", target_is_directory=True)
        for item in (self.client.parent / "Media").iterdir():
            if item.name != "Texts":
                (media / item.name).symlink_to(item, target_is_directory=item.is_dir())
        return shutil.copytree(self.client.parent / "Media" / "Texts", media / "Texts")

    def play(self, name, mode=None, source=None, *args, failure=None, drive=None, cwd=None):
        output = self.root / name
        command = [self.client]
        if mode:
            cwd = cwd or self.game
            command.extend([mode, source, name if cwd == self.root else output, *args])
        elif cwd is None:
            cwd = self.root
            for folder in ("Levels", "Media"):
                (cwd / folder).symlink_to(self.client.parent / folder, target_is_directory=True)
                self.addCleanup((cwd / folder).unlink)
        log = self.root / f"{name}.stderr"
        with (self.root / f"{name}.stdout").open("w") as stdout, log.open("w") as stderr:
            process = subprocess.Popen(command, cwd=cwd, stdout=stdout, stderr=stderr)
            try:
                if drive:
                    drive(process, output)
                code = process.wait(timeout=120 if not drive else 30)
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait()
                if drive and sys.exc_info()[0] is not None:
                    print(log.read_text(errors="replace"), file=sys.stderr)
        errors = log.read_text(errors="replace")
        diff = output / "difference.txt"
        message = f"{output}\n{errors}"
        if diff.is_file():
            message += diff.read_text()
        self.assertEqual(code, 0 if failure is None else 1, message)
        if failure is not None:
            self.assertRegex(errors, re.escape(failure) + r"\b", message)
        return output

    def enter_game(self, process, run):
        window = xdotool("search", "--sync", "--onlyvisible", "--classname", "^TIMLE$")
        xdotool("windowfocus", "--sync", window)
        wait_for(process, run, "title", lambda s: s["scenes"] == "/Title")
        xdotool("key", "Caps_Lock", "Caps_Lock", "space")
        menu = wait_for(process, run, "menu", lambda s: s["scenes"] == "/Menu")
        self.assertIn("-Space", menu["input"])
        tape = (run / "input.txt").read_text().splitlines()
        events = [row.split()[2] for row in tape[1:int(menu["tick"]) + 1]]
        self.assertEqual(",".join(keys for keys in events if keys != "-"), "+Space,-Space")
        xdotool("key", "Return")
        wait_for(process, run, "loading", lambda s: s["scenes"] == "/Loading")

    def test_installed_game_uses_caller_paths(self):
        shutil.copyfile(SCRIPTS / "jump.input", self.root / "jump.input")
        run = self.play("first", "--play", "jump.input", "--capture", "4", cwd=self.root)
        self.assertNotIn("Failed to open sound file", (self.root / "first.stderr").read_text())
        self.assertNotIn("Failed to load", (self.root / "first.stderr").read_text())
        self.assertTrue((run / "frame-4.png").is_file())
        repeat = self.play("repeat", "--replay", "first", cwd=self.root)
        self.assertTrue(filecmp.cmp(run / "trace.txt", repeat / "trace.txt", shallow=False))

    def test_partial_game_never_uses_installed_files(self):
        for folder, missing in (("Media", "Levels/Level1.tmx"), ("Levels", "Media/Texts")):
            with self.subTest(folder=folder):
                root = self.root / f"only-{folder}"
                root.mkdir()
                (root / folder).symlink_to(self.game / folder, target_is_directory=True)
                self.play(folder, "--play", SCRIPTS / "jump.input", cwd=root,
                          failure=f"TIMLE: Cannot open {missing}")

    def test_record_and_replay(self):
        def move(process, run):
            window = xdotool("search", "--sync", "--onlyvisible", "--classname", "^TIMLE$")
            xdotool("windowfocus", "--sync", window)
            wait_for(process, run, "title", lambda s: s["scenes"] == "/Title")
            self.assertEqual(xdotool("getwindowname", window), "TIMLE Legacy")
            # A recording must ignore the console key and still accept game input.
            xdotool("key", "grave")
            self.enter_game(process, run)
            start = wait_for(process, run, "game", lambda s: s["scenes"] == "/Game")
            try:
                xdotool("keydown", "Right")
                wait_for(process, run, "movement with Right held",
                         lambda s: s["input"] == "1 Right -" and float(s["x"]) > float(start["x"]))
            finally:
                xdotool("keyup", "Right")
            wait_for(process, run, "Right release", lambda s: s["input"] == "1 - -Right")
            try:
                xdotool("keydown", "Shift_L", "keydown", "Right")
                wait_for(process, run, "Shift and Right held",
                         lambda s: s["input"] == "1 LShift,Right -")
            finally:
                xdotool("keyup", "Right", "keyup", "Shift_L")
            xdotool("key", "F10")

        run = self.play("live", "--record", "42", drive=move, cwd=self.root)
        tape = (run / "input.txt").read_text().splitlines()
        self.assertIn("1 Right -", tape)
        self.assertIn("1 - -Right", tape)
        repeat = self.play("repeat", "--replay", run)
        self.assertTrue(filecmp.cmp(run / "trace.txt", repeat / "trace.txt", shallow=False))

    def open_console(self, process, output):
        window = xdotool("search", "--sync", "--onlyvisible", "--classname", "^TIMLE$")
        xdotool("windowfocus", "--sync", window)
        xdotool("key", "shift+grave")

        def submit(line):
            xdotool("type", "--delay", "8", line)
            xdotool("key", "Return")

        def status(ready=False):
            log = output.with_suffix(".stdout")
            offset = log.stat().st_size
            deadline = time.monotonic() + 30
            last = "no reply"
            submit("status")
            while time.monotonic() < deadline and process.poll() is None:
                with log.open() as stream:
                    stream.seek(offset)
                    while (line := stream.readline()).endswith("\n"):
                        offset = stream.tell()
                        if line.startswith("tick="):
                            current = parse_state(line)
                            last = current["scenes"]
                            if not ready or last == "/Game":
                                return current
                            self.assertEqual(last, "/Loading")
                            submit("status")
                            break
                time.sleep(0.1)
            self.fail(f"No console status in {log}, last saw {last}")

        return window, submit, status

    def test_console_new_game_clears_the_previous_scene(self):
        def drive(process, output):
            window, submit, status = self.open_console(process, output)
            submit("scene 1:at:320,978+commander")
            self.assertEqual(status(ready=True)["scene"], "1:at:320,978+commander")
            xdotool("key", "--delay", "100", "Escape", "Escape", "Down", "grave")
            self.assertEqual(status()["scenes"], "/Game/Pause")
            xdotool("key", "Escape")
            time.sleep(0.1)
            # Queue both menu choices before the next game update.
            process.send_signal(signal.SIGSTOP)
            try:
                xdotool("key", "--window", window, "Return", "Return")
            finally:
                process.send_signal(signal.SIGCONT)
            time.sleep(0.2)
            xdotool("key", "grave")
            self.assertEqual(status(ready=True)["scene"], "")
            submit("retry")
            self.assertEqual(status(ready=True)["scene"], "1")
            xdotool("key", "--delay", "100", "Escape", "Escape", "Down", "Return", "Up", "Return")

        self.play("new-game", drive=drive)

    def test_console(self):
        run = self.root / "take"
        existing = self.root / "existing"
        existing.mkdir()
        (existing / "run.txt").write_text("keep")

        def drive(process, output):
            window, submit, status = self.open_console(process, output)
            self.assertEqual(status()["assisted"], "0")
            submit("capture unselected")
            xdotool("type", "scene 2")
            xdotool("windowunmap", "--sync", window)
            xdotool("windowmap", "--sync", window)
            xdotool("windowfocus", "--sync", window)
            submit(":at:3247,2993")
            start = status(ready=True)
            self.assertEqual((start["tick"], start["x"], start["y"]), ("0", "3247", "2993"))
            self.assertEqual(start["assisted"], "1")
            submit("step")
            xdotool("key", "Up", "Return")
            stepped = status()
            self.assertEqual(stepped["tick"], "2")
            self.assertTrue(stepped["contacts"])
            submit("teleport 1121 5025")
            moved = status()
            self.assertEqual((moved["x"], moved["y"], moved["tick"]), ("1121", "5025", "2"))
            self.assertEqual((moved["contacts"], moved["hits"]), ("", ""))
            for bad in ("teleport 0 0", "teleport 3247 3023", "teleport 3247 2993 extra",
                        "checkpoint unknown", "scene 1:at:0,0",
                        "scene 2:object:999999", "scene 1;quit", "step now",
                        "capture bad/name", "capture existing"):
                submit(bad)
            self.assertEqual(status(), moved)
            self.assertEqual((existing / "run.txt").read_text(), "keep")
            self.assertFalse((self.root / "bad").exists())
            self.assertFalse((self.root / "unselected").exists())

            submit("pause")
            xdotool("key", "Escape", "Right")
            time.sleep(0.2)
            xdotool("key", "grave")
            self.assertEqual(status()["tick"], "2")
            submit("resume")
            try:
                xdotool("keydown", "Right")
                xdotool("key", "Escape")
                time.sleep(0.5)
                xdotool("key", "grave")
                resumed = status()
                self.assertGreater(int(resumed["tick"]), 2)
                self.assertEqual(resumed["x"], "1121")
            finally:
                xdotool("keyup", "Right")

            submit("retry")
            self.assertEqual(status(ready=True)["x"], "3247")
            submit("scene 3:at:12968,1490")
            ledge = status(ready=True)
            self.assertEqual((ledge["x"], ledge["y"]), ("12968", "1490"))
            for target in ("9312 1154", "13024 1474", "12670 1490"):
                submit("teleport " + target)
                self.assertEqual(status(), ledge, target)
            submit("scene 02:at:3247,2993")
            self.assertEqual(status(ready=True)["scene"], "02:at:3247,2993")
            submit("retry")
            self.assertEqual(status(ready=True)["x"], "3247")
            submit("checkpoint heinrich")
            checkpoint = status(ready=True)
            self.assertEqual((checkpoint["x"], checkpoint["quests"]), ("5056", "111000000000000000"))
            submit("step")
            submit("capture take")
            wait_for(process, run, "fresh capture", lambda s: s["scenes"] == "/Game")
            xdotool("key", "grave", "Right")
            wait_for(process, run, "recorded press", lambda s: "+Right" in s["input"])
            xdotool("key", "F10")

        self.play("console", drive=drive, cwd=self.root)
        self.assertIn("scene=1:heinrich", (run / "run.txt").read_text().splitlines())
        self.assertEqual(state(run, 1)["x"], "5056")
        self.play("proof", "--replay", run, "--expect-level", "1",
                  failure="An isolated scene cannot prove campaign progress")
        repeat = self.play("repeat", "--replay", run)
        self.assertTrue(filecmp.cmp(run / "trace.txt", repeat / "trace.txt", shallow=False))

    def test_console_rejects_bad_map(self):
        root = self.edited_map(2, rb'<tile gid="\d+"', b'<tile gid="7566"')

        def drive(process, output):
            _, submit, status = self.open_console(process, output)
            submit("scene 1:at:320,978+commander")
            start = status(ready=True)
            self.assertEqual((start["tick"], start["camera"]), ("0", "400,978"))
            submit("scene 2")
            self.assertEqual(status(), start)
            xdotool("key", "--delay", "100", "Escape", "Escape", "Down", "Return", "grave")
            menu = status()
            self.assertEqual((menu["scenes"], menu["scene"]), ("/Menu", ""))
            submit("retry")
            self.assertEqual(status(), menu)
            xdotool("key", "--delay", "100", "Escape", "Up", "Return")

        self.play("bad-map", drive=drive, cwd=root)
        self.assertIn("Failed to build Levels/Level2.tmx. Unknown tile ID 7566",
                      (self.root / "bad-map.stderr").read_text())

    def test_console_retry_after_game_over(self):
        run = self.root / "defaults"

        def drive(process, output):
            _, submit, status = self.open_console(process, output)
            self.assertEqual(status()["assisted"], "0")
            # In Settings, bind Move Right to D.
            xdotool("key", "--delay", "100", "Escape", "space", "Down", "Return",
                    "Down", "Return", "d", "grave")
            self.assertEqual(status()["scenes"], "/Menu/Settings")

            def move_right():
                xdotool("key", "Escape")
                try:
                    xdotool("keydown", "d")
                    time.sleep(0.5)
                    xdotool("key", "grave")
                finally:
                    xdotool("keyup", "d")
                return status()

            submit("checkpoint golem")
            self.assertEqual(status(ready=True)["quests"], "111110000000000000")
            self.assertGreater(float(move_right()["x"]), 8060)
            submit("retry")
            self.assertEqual(status(ready=True)["scene"], "1:golem")

            # Meet Heinrich through the real collision and dialog.
            submit("scene 1:object:507+commander")
            self.assertEqual(status(ready=True)["quests"], "110000000000000000")
            submit("retry")
            self.assertEqual(status(ready=True)["scene"], "1:object:507+commander")
            submit("step")
            earned = status()
            self.assertEqual((earned["scenes"], earned["dialog"], earned["quests"]),
                             ("/Game/Dialog", "6", "111000000000000000"))
            submit("resume")
            xdotool("key", "--delay", "100", "Escape", "Down", "Return", "grave")
            self.assertEqual(status()["scenes"], "/Game")
            submit("teleport 320 978")
            self.assertEqual(status()["camera"], "400,978")
            submit("teleport 11918 1170")
            self.assertEqual(status()["x"], "11918")

            # Cross the Shadow trigger and stay near his second landing.
            stopped = move_right()
            self.assertEqual(stopped["quests"], "111001000000000000")
            deadline = time.monotonic() + 60
            while time.monotonic() < deadline:
                xdotool("key", "Escape")
                time.sleep(0.5)
                xdotool("key", "grave")
                stopped = status()
                if stopped["scenes"] == "/Game/GameOver":
                    break
            self.assertEqual((stopped["scenes"], stopped["status"]), ("/Game/GameOver", "2"))
            submit("retry")
            retry = status(ready=True)
            self.assertEqual((retry["scene"], retry["x"], retry["quests"]),
                             ("1:heinrich", "5056", "111000000000000000"))
            self.assertGreater(float(move_right()["x"]), 5056)

            submit("capture defaults")
            wait_for(process, run, "capture", lambda s: s["scenes"] == "/Game")
            try:
                xdotool("keydown", "Right")
                wait_for(process, run, "default movement", lambda s: float(s["x"]) > 5056)
            finally:
                xdotool("keyup", "Right")
            xdotool("key", "F10")

        self.play("retry", drive=drive)
        self.assertIn("scene=1:heinrich", (run / "run.txt").read_text().splitlines())
        self.play("repeat-defaults", "--replay", run)

    def test_stop_while_loading(self):
        def stop(process, run):
            self.enter_game(process, run)
            xdotool("key", "F10")

        run = self.play("loading", "--record", "42", drive=stop)
        last = (run / "trace.txt").read_text().splitlines()[-1]
        self.assertEqual(parse_state(last)["scenes"], "/Loading")
        watched = self.play("watch", "--watch", run)
        self.assertTrue(filecmp.cmp(run / "trace.txt", watched / "trace.txt", shallow=False))
        with (run / "input.txt").open("a") as tape:
            tape.write("1 - -\n")
        self.play("extra", "--replay", run, failure="after the last recorded tick")

    def linked_game(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        root = Path(directory.name)
        shutil.copytree(self.client.parent / "Media", root / "Media", copy_function=os.symlink)
        shutil.copytree(self.client.parent / "Levels", root / "Levels", copy_function=os.symlink)
        return root

    def test_missing_game_resource(self):
        for name in ("Textures/Player/male_lightT.png", "Sounds/firebol3.ogg"):
            with self.subTest(name=name):
                root = self.linked_game()
                (root / "Media" / name).unlink()
                self.play(Path(name).stem, "--play", SCRIPTS / "jump.input", cwd=root,
                          failure=f"TIMLE: Failed to load Media/{name}")

    def edited_map(self, level, pattern, replacement):
        root = self.linked_game()
        path = root / f"Levels/Level{level}.tmx"
        data, count = re.subn(pattern, replacement, path.read_bytes(), count=1)
        self.assertEqual(count, 1, pattern)
        path.unlink()
        with path.open("xb") as file:
            file.write(data)
        return root

    def test_named_object_property_preserves_play(self):
        root = self.edited_map(1, rb'(<object id="502" name="end"[^>]*)/>',
                               rb'\1><properties><property name="note" value="door"/>'
                               rb'</properties></object>')
        original = self.play("original", "--play", SCRIPTS / "jump.input")
        edited = self.play("edited", "--play", SCRIPTS / "jump.input", cwd=root)
        self.assertTrue(filecmp.cmp(original / "trace.txt", edited / "trace.txt", shallow=False))

    def test_map_load_errors_reach_the_caller(self):
        for name, data, error in (
                ("empty", b"", "Failed to load Levels/Level1.tmx. The file is empty"),
                ("wrong-root", b"<level/>", "Failed to build Levels/Level1.tmx. Expected a map root")):
            with self.subTest(name=name):
                root = self.linked_game()
                path = root / "Levels/Level1.tmx"
                path.unlink()
                with path.open("xb") as file:
                    file.write(data)
                self.play(name, "--play", SCRIPTS / "jump.input", cwd=root, failure=f"TIMLE: {error}")

    def test_incomplete_or_unsupported_map_data(self):
        tile = rb'<tile gid="\d+"/>'
        cases = (
            ("tileset", rb'(?s)<tileset .*?</tileset>', b'', "Missing tileset"),
            ("image", rb'<image [^>]+/>', b'', "Missing image"),
            ("zero-width", rb'tilewidth="16"', b'tilewidth="0"', "Invalid map tilewidth"),
            ("layer-size", rb'(<layer [^>]*width=)"\d+"', rb'\1"1"', "Layer dimensions"),
            ("short", tile, b'', "Too few tiles"),
            ("long", rb'</data>', b'<tile gid="1"/></data>', "Too many tiles"),
            ("flipped", tile, b'<tile gid="2147483649"/>', "Unsupported tile flags"),
            ("unknown", tile, b'<tile gid="7566"/>', "Unknown tile ID 7566"),
            ("id", rb'<object id="502" name="end"', b'<object name="end"', "Missing object id"),
            ("size", rb'(<object id="502" [^>]+) width="[^"]+" height="[^"]+"', rb'\1',
             "Object 502 needs width and height"),
        )
        for name, pattern, replacement, reason in cases:
            with self.subTest(name=name):
                root = self.edited_map(1, pattern, replacement)
                self.play(name, "--play", SCRIPTS / "jump.input", cwd=root,
                          failure=f"TIMLE: Failed to build Levels/Level1.tmx. {reason}")

    def test_doors_need_one_destination(self):
        door = rb'(<object id=")3988(" name="door"[^>]+/>)'
        for name, replacement, reason in (
                ("single", b'', "Door type 1 has 1 door"),
                ("ambiguous", rb'\g<0>\g<1>4319\2', "Door type 1 has 3 doors"),
                ("same-id", rb'\g<1>3987\2', "Door type 1 needs two distinct IDs")):
            with self.subTest(name=name):
                root = self.edited_map(2, door, replacement)
                self.play(name, "--play", SCRIPTS / "door.input", "--scene", "2:object:3987",
                          cwd=root, failure=f"TIMLE: Failed to build Levels/Level2.tmx. {reason}")

    def test_play_again_reuses_textures_and_sound(self):
        root = self.linked_game()

        def restart(process, run):
            self.enter_game(process, run)
            wait_for(process, run, "game", lambda s: s["scenes"] == "/Game")
            xdotool("key", "Escape")
            wait_for(process, run, "pause", lambda s: s["scenes"] == "/Game/Pause")
            xdotool("key", "Down", "Return")
            menu = wait_for(process, run, "return to menu", lambda s: s["changes"] == "clear,+Menu,")
            (root / "Media/Textures/Player/male_lightT.png").unlink()
            (root / "Media/Sounds/firebol3.ogg").unlink()
            xdotool("key", "Return")
            loaded = wait_for(process, run, "second game",
                              lambda s: int(s["tick"]) > int(menu["tick"]) and s["scenes"] == "/Game")
            self.assertEqual(state(run, int(loaded["tick"]) - 1)["scenes"], "/Loading")
            self.assertEqual(loaded["changes"], "-Loading,+Game,")
            xdotool("key", "F10")

        run = self.play("restart", "--record", "42", drive=restart, cwd=root)
        self.play("repeat", "--replay", run)

    def test_shadow_entrance_allows_a_second_approach(self):
        for steps, triggered in ((10, "0"), (22, "1")):
            with self.subTest(steps=steps):
                run = self.play_moves(f"turn-{steps}", "1:at:11890,1170",
                                      (steps, "Right"), (steps, "Left"), (112, "-"), (180, "Right"))
                outside = state(run, 112)
                self.assertEqual(state(run, steps + 2)["quests"][5], triggered)
                self.assertEqual(outside["quests"][5], "0")
                self.assertLess(float(outside["x"]), 11900)
                self.assertIn("23@11920,1040:100,", outside["actors"])
                inside = state(run, 220)
                self.assertGreater(float(inside["x"]), 11936)
                self.assertEqual(inside["quests"][5], "1")
                self.assertIn("23@11920,1120.", state(run, 290)["actors"])

    def test_golem_entrance_allows_a_second_approach(self):
        run = self.play_moves("cavern", "1:at:8870,2434", (1, "Left,Up"), (10, "Left"),
                              (12, "Right"), (112, "-"), (1, "Left,Up"), (180, "Left"))
        outside = state(run, 112)
        self.assertGreater(float(outside["x"]), 8864)
        self.assertIn("23@8848,2288:100,", outside["actors"])
        self.assertLess(float(state(run, 184)["x"]), 8848)
        self.assertIn("23@8848,2368.", state(run, 290)["actors"])

    def test_a_retreat_cancels_the_golem_fight_until_reentry(self):
        script = self.root / "outside.input"
        retreat = ("timle.input 1 42\n2 - -\n1 Left,Up -\n15 Left -\n14 Right -\n112 - -\n" +
                   "1 - Return\n1 - -\n" * 9 + "1 Left -\n")
        script.write_text(retreat + "1250 Space -\n300 - -\n1 Left,Up -\n70 Left -\n150 - -\n")
        run = self.play("outside", "--play", script, "--scene", "1:at:8870,2434")
        self.assertEqual(state(run, 18)["quests"][3], "1")
        outside = state(run, 112)
        self.assertGreater(float(outside["x"]), 8864)
        self.assertEqual(outside["quests"][3], "0")
        # A long volley from outside used to kill the boss without costing any health.
        self.assertIn("15@", state(run, 225)["actors"])
        health, _, _, active = state(run, 1400)["golem"].split(",")
        self.assertEqual((health, active), ("400", "0"))
        self.assertEqual(state(run, 1900)["quests"][3:5], "10")

        # Start a second fight while the arrow from outside is still in flight.
        quick = self.root / "quick.input"
        quick.write_text(retreat + "1 Space -\n79 - -\n1 Left,Up -\n16 Left -\n12 Right -\n350 - -\n")
        second = self.play("quick", "--play", quick, "--scene", "1:at:8870,2434")
        self.assertIn("15@", state(second, 225)["actors"])
        self.assertEqual(state(second, 260)["quests"][3], "1")
        self.assertEqual(state(second, 262)["golem"].split(",")[0], "400")

    def test_a_fatal_gate_hit_during_the_fight_is_not_a_retreat(self):
        run = self.play_moves("crush", "1:at:8870,2434", (1, "Left,Up"), (16, "Left"), (350, "-"))
        self.assertEqual(state(run, 70)["hp"], "0")
        self.assertEqual(state(run, 262)["scenes"], "/Game/GameOver")

    def test_jump_below_the_golem_entrance_leaves_it_open(self):
        run = self.play_moves("lower", "1:at:8818,2722", (12, "Right,Up"), (28, "Up"),
                              (23, "Left"), (130, "-"))
        jump = state(run, 42)
        self.assertGreater(float(jump["y"]), 2448)
        self.assertLess(float(jump["x"]), 8848)
        self.assertGreater(float(jump["x"]) + 20, 8848)
        self.assertIn("23@8848,2288:100,", state(run, 145)["actors"])

    def test_falling_after_the_shadow_keeps_the_exit_reachable(self):
        # Play from the title until the exit opens. Fall off the high platform twice.
        lines = (SCRIPTS / "level-one.input").read_text().splitlines()
        remaining = 11950
        moves = [lines[0]]
        for line in lines[1:]:
            ticks, keys = line.split(" ", 1)
            take = min(remaining, int(ticks))
            moves.append(f"{take} {keys}")
            remaining -= take
            if not remaining:
                break
        self.assertEqual(remaining, 0)
        script = self.root / "fall.input"
        script.write_text("\n".join(moves) + "\n" +
                          "32 Right,Up -\n35 - -\n28 Left -\n36 Left,Up -\n22 - -\n"
                          "13 Left -\n20 - -\n23 Up -\n25 Right,Up -\n22 - -\n"
                          "34 Right,Up -\n350 - -\n620 Right -\n")
        run = self.play("fall", "--play", script)
        self.assertEqual(state(run, 11881)["quests"][5:7], "11")
        self.assertLessEqual(int(state(run, 12283)["hp"]), 0)
        self.assertEqual(state(run, 12448)["retry"], "1")
        retry = state(run, 12449)
        self.assertGreaterEqual(float(retry["x"]), 11936)  # Inside the closed entrance.
        self.assertLess(float(retry["x"]), 12464)  # Still before the exit gates.
        self.assertEqual((retry["hp"], retry["lives"], retry["quests"][5:7]), ("1000", "1", "11"))
        self.assertEqual(state(run, 13210)["level"], "2")

    def assert_overlay_holds_pose(self, run, start, status, next_scene, next_level):
        # The overlay ends after the first 16,666 us update past five seconds.
        overlay_ticks = 301
        with (run / "trace.txt").open() as trace:
            for index, line in enumerate(trace, 1):
                if index < start:
                    continue
                row = parse_state(line)
                if index == start + overlay_ticks:
                    self.assertEqual((row["scenes"], row["level"]), (next_scene, str(next_level)))
                    return
                self.assertEqual((row["scenes"], row["status"]), ("/Game/GameOver", status), index)
                pose = tuple(row[key] for key in ("x", "y", "heroPose", "hp", "lives"))
                if index == start:
                    initial = pose
                self.assertEqual(pose, initial, index)
        self.fail("The run stopped before the overlay closed")

    def test_title_to_dungeon(self):
        jump, hit, death, checkpoint, exit_gate, dungeon = 110, 348, 5068, 5069, 12253, 12638
        args = ("--expect-level", "2", "--capture", str(dungeon))
        script = SCRIPTS / "level-one.input"
        run = self.play("first", "--play", script, *args)
        self.assertEqual((self.root / "first.stdout").read_text().splitlines(),
                         [f"Finished {dungeon} ticks at level 2."])
        self.assertEqual([state(run, tick)["scenes"] for tick in range(1, 5)],
                         ["/Title", "/Menu", "/Loading", "/Game"])
        self.assertLess(float(state(run, jump)["dy"]), 0)
        damage = state(run, hit)
        self.assertLess(int(damage["hp"]), int(state(run, hit - 1)["hp"]))
        self.assertRegex(damage["hits"], r"^6@[0-9.]+,[0-9.]+:45,")
        self.assertEqual(damage["hp"], "955")
        self.assertRegex(state(run, 10414)["hits"], r"(?:^|,)13@[0-9.]+,1154:0,")
        contact, attack = 11078, 11104
        self.assertIn("13@12324,1073:0,", state(run, contact)["hits"])
        self.assertIn("13@12324,1073:15,", state(run, attack)["hits"])
        self.assertEqual(state(run, death)["retry"], "1")
        self.assertEqual(state(run, checkpoint)["x"], "5056")
        self.assertEqual(state(run, 4)["shadow"].split(",")[0], "150")
        hits = []
        previous = 150
        with (run / "trace.txt").open() as trace:
            for row in trace:
                if " shadow=" in row:
                    current = parse_state(row)
                    hp = int(current["shadow"].split(",")[0])
                    if hp != previous:
                        hits.append((int(current["tick"]), hp))
                        previous = hp
        self.assertEqual(hits, [(11272, 125), (11320, 100), (11368, 75),
                                (11416, 50), (11464, 25), (11512, 0)])
        self.assertEqual(state(run, exit_gate)["end"], "1")
        self.assert_overlay_holds_pose(run, exit_gate, "1", "/Loading", 2)
        arrival = state(run, dungeon)
        self.assertEqual(arrival["level"], "2")
        self.assertEqual(arrival["dialog"], "10")
        self.assertEqual(arrival["choices"], "1,0,")
        self.assertEqual(arrival["quests"][:7], "1110011")
        self.assertEqual(arrival["speaker"], "narrator")
        self.assertEqual(arrival["text"], text_id(
            "Повествование|Вы входите в замок у перевала. Десять лет назад его держали семь недель. "
            "Теперь у открытых ворот нет даже часового."))
        with (run / "trace.txt").open() as trace:
            openings = {}
            for row in trace:
                if " speaker=" in row:
                    current = parse_state(row)
                    openings.setdefault(current["dialog"], current)
        for dialog, speaker, message in (
            ("2", "oswald", "Сэр Освальд|Проклятье..."),
            ("5", "narrator", "Повествование|Вы вкладываете камень в разъём и он, крутясь и опускаясь, "
                               "достигает дна механизма. Со стороны раздаётся звук отходящей каменной двери"),
            ("6", "heinrich", "Сэр Генрих|Прочь, тёмные твари! Я буду биться до конца!"),
        ):
            self.assertEqual(openings[dialog]["speaker"], speaker)
            self.assertEqual(openings[dialog]["text"], text_id(message))
        repeat = self.play("second", "--replay", run, *args)
        for file in ("trace.txt", "input.txt", f"frame-{dungeon}.png"):
            self.assertTrue(filecmp.cmp(run / file, repeat / file, shallow=False), file)

        no_shots = self.root / "no-shots.input"
        no_shots.write_text(script.read_text().replace("\n1 Space -\n", "\n1 - -\n"))
        failed = self.play("failed", "--play", no_shots, *args, failure="requested tick or level")
        self.assert_overlay_holds_pose(failed, 11937, "2", "/Menu", 1)
        stopped = state(failed, dungeon)
        self.assertEqual(stopped["scenes"], "/Menu")
        self.assertEqual(stopped["level"], "1")

    def test_dark_golem_takes_one_arrow_hit(self):
        run = self.play("golem", "--play", SCRIPTS / "dark-golem.input",
                        "--scene", "1:at:8870,2434")
        self.assertEqual(state(run, 235)["golem"].split(",")[0], "400")
        self.assertEqual(state(run, 236)["golem"].split(",")[0], "375")
        self.assertEqual(state(run, 653)["golem"].split(",")[0], "375")
        self.assertRegex(state(run, 317)["hits"], r"(?:^|,)12@[0-9.]+,2391:0,")
        self.assertRegex(state(run, 368)["hits"], r"(?:^|,)12@[0-9.]+,2391:150,")
        self.play("repeat-golem", "--replay", run)

        # Step toward the boss and turn back on the hit, at the original position.
        script = self.root / "turn.input"
        script.write_text((SCRIPTS / "dark-golem.input").read_text().replace(
            "471 - -", "184 - -\n1 Left -\n1 Right -"))
        turned = self.play("turned", "--play", script, "--scene", "1:at:8870,2434")
        self.assertEqual(self.assert_melee_hit(run, 368, 12, "0", 150),
                         self.assert_melee_hit(turned, 368, 12, "1", 225))

    def test_dark_golem_rocks_expire_after_landing(self):
        run = self.play("rocks", "--play", SCRIPTS / "dark-golem.input",
                        "--scene", "1:at:8870,2434")
        original = rocks(state(run, 1))
        self.assertEqual(len(original), 10)

        def heights(x, tick):
            return [y for left, y in rocks(state(run, tick)) if left == x and y < 2448]

        for x, start, spawn, landing in ((8192, 2272, 373, 422), (8464, 2160, 460, 524),
                                         (8560, 2144, 548, 614)):
            with self.subTest(x=x):
                self.assertEqual(heights(x, spawn - 1), [])
                first, = heights(x, spawn)
                last, = heights(x, landing - 1)
                self.assertLess(start, first)
                self.assertLess(first, last)
                self.assertLess(last, 2432)
                self.assertEqual(heights(x, landing), [2432])
                if landing + 60 <= 653:
                    self.assertEqual(heights(x, landing + 59), [2432])
                    self.assertEqual(heights(x, landing + 60), [])
        falling, = heights(8336, 653)
        self.assertTrue(2192 < falling < 2432)
        self.assertCountEqual(rocks(state(run, 653)), original + [(8560, 2432), (8336, falling)])

    def test_dark_golem_rock_kills_during_fall(self):
        script = self.root / "fall.input"
        script.write_text((SCRIPTS / "dark-golem.input").read_text().replace(
            "timle.input 1 42", "timle.input 1 120000"))
        run = self.play("fall", "--play", script, "--scene", "1:at:8870,2434")
        self.assertEqual(state(run, 432)["hp"], "850")
        hit = state(run, 433)
        self.assertRegex(hit["hits"], r"(?:^|,)21@8736,2402[0-9.]*:850,")
        self.assertEqual(hit["hp"], "0")

    def test_repeated_golem_drop_and_clear_exit(self):
        # Fire from the entrance, then cross the drop points to the exit dialog.
        script = self.root / "exit.input"
        intro = (SCRIPTS / "dark-golem.input").read_text().split("25 Left -")[0]
        script.write_text(intro.replace("timle.input 1 42", "timle.input 1 80020") +
                          "721 Space -\n479 - -\n300 Left -\n")
        run = self.play("exit", "--play", script, "--scene", "1:at:8870,2434")
        original = rocks(state(run, 1))
        self.assertCountEqual(rocks(state(run, 480)), original + [(8560, 2432)])
        repeated = rocks(state(run, 500))
        self.assertEqual(len(repeated), len(original) + 1)
        self.assertTrue(any(x == 8560 and 2144 < y < 2200 for x, y in repeated))
        self.assertTrue(any(x == 8464 and 2160 < y < 2432 for x, y in rocks(state(run, 600))))
        cleared = state(run, 1356)
        self.assertEqual(cleared["golem"].split(",")[0], "0")
        self.assertEqual(cleared["quests"][4], "1")
        self.assertCountEqual(rocks(cleared), original)
        self.assertEqual(state(run, 1656)["dialog"], "9")

    def test_map_rock_remains_solid_after_landing(self):
        run = self.play_moves("map-rock", "1:at:8496,2754",
                              (23, "Right"), (110, "-"), (15, "Left"))
        self.assertIn((8496, 2576), rocks(state(run, 1)))
        self.assertIn((8496, 2768), rocks(state(run, 135)))
        self.assertGreater(float(state(run, 135)["x"]), 8528)
        stopped = state(run, 150)
        self.assertIn((8496, 2768), rocks(stopped))
        self.assertEqual((stopped["x"], stopped["y"], stopped["hp"]), ("8528", "2754", "1000"))

    def test_duplicate_level(self):
        self.play("duplicate", "--play", SCRIPTS / "jump.input",
                  "--expect-level", "2", "--expect-level", "1",
                  failure="Duplicate --expect-level")

    def test_pause_and_resume_in_one_tick(self):
        script = self.root / "pause.input"
        script.write_text("timle.input 1 42\n1 - -\n1 - Return\n1 - Return\n1 - -\n1 - P,Return\n")
        run = self.play("pause", "--play", script, "--capture", "1", "--capture", "2")
        self.assertFalse(filecmp.cmp(run / "frame-1.png", run / "frame-2.png", shallow=False))
        resumed = state(run, 5)
        self.assertEqual(resumed["scenes"], "/Game")
        self.assertEqual(resumed["changes"], "+Pause,-Pause,")

    def test_state_difference_with_identical_input(self):
        run = self.play("jump", "--play", SCRIPTS / "jump.input")
        trace = run / "trace.txt"
        rows = trace.read_text().splitlines()
        hp = int(state(run, 4)["hp"])
        rows[3] = rows[3].replace(f" hp={hp} ", f" hp={hp - 1} ")
        trace.write_text("\n".join(rows) + "\n")
        failed = self.play("changed-health", "--replay", run, failure="differs at tick 4")
        diff = (failed / "difference.txt").read_text()
        self.assertIn(f" hp={hp - 1} ", diff)
        self.assertIn(f" hp={hp} ", diff)

    def test_first_difference_and_incomplete_tape(self):
        run = self.play("jump", "--play", SCRIPTS / "jump.input")
        self.play("repeat", "--replay", run)
        # Changing only the third map must invalidate even an earlier room.
        altered = shutil.copytree(run, self.root / "old-map")
        meta = altered / "run.txt"
        text = meta.read_text()
        match = re.search(r"Levels/Level3[.]tmx=([0-9a-f])", text)
        self.assertIsNotNone(match)
        offset = match.start(1)
        other = "0" if match[1] != "0" else "1"
        meta.write_text(text[:offset] + other + text[offset + 1:])
        self.play("reject", "--replay", altered, failure="The recording uses different maps")

        missing = shutil.copytree(run, self.root / "missing-key")
        tape = missing / "input.txt"
        rows = tape.read_text().splitlines()
        tape.write_text("\n".join(rows[:2] + ["1 - -"] + rows[3:]) + "\n")
        failed = self.play("missing-enter", "--replay", missing, failure="differs at tick 2")
        self.assertTrue((failed / "frame-2.png").is_file())
        diff = (failed / "difference.txt").read_text()
        self.assertIn("scenes=/Title", diff)
        self.assertIn("scenes=/Menu", diff)

        quit_game = shutil.copytree(run, self.root / "quit")
        rows[3] = "1 - +Up,-Up,+Return,-Return"
        (quit_game / "input.txt").write_text("\n".join(rows) + "\n")
        closed = self.play("closed", "--replay", quit_game, "--capture", "3",
                           failure="differs at tick 3")
        diff = (closed / "difference.txt").read_text()
        self.assertIn("scenes=/Loading", diff)
        self.assertIn("input=1 - +Up,-Up,+Return,-Return", diff)
        self.assertEqual(state(closed, 3)["scenes"], "")

        short = shutil.copytree(run, self.root / "short")
        trace = short / "trace.txt"
        trace.write_text("\n".join(trace.read_text().splitlines()[:2]) + "\n")
        loading = self.play("missing-state", "--replay", short, failure="differs at tick 3")
        self.assertIn("scenes=/Loading", (loading / "difference.txt").read_text())

        short = shutil.copytree(short, self.root / "short-tape")
        (short / "input.txt").write_text("\n".join(rows[:3]) + "\n")
        self.play("truncated", "--replay", short, failure="differs at tick 3")

    def play_moves(self, name, scene, *moves):
        script = self.root / f"{name}.input"
        # Give the player two ticks to settle on the floor before moving.
        script.write_text("timle.input 1 42\n2 - -\n" +
                          "".join(f"{ticks} {keys} -\n" for ticks, keys in moves))
        return self.play(name, "--play", script, "--scene", scene)

    def assert_melee_hit(self, run, tick, kind, facing, damage):
        before = state(run, tick - 1)
        impact = state(run, tick)
        self.assertEqual(impact["facing"], facing)
        hit = re.search(rf"(?:^|,){kind}@([^,]+),([^:]+):(\d+),", impact["hits"])
        self.assertIsNotNone(hit, impact["hits"])
        x, y, amount = hit.groups()
        self.assertRegex(before["hits"], rf"(?:^|,){kind}@{re.escape(x)},{re.escape(y)}:0,")
        self.assertEqual(int(amount), damage)
        self.assertEqual(int(before["hp"]) - int(impact["hp"]), damage)
        return impact["x"], impact["y"], x, y

    def test_melee_damage_uses_facing_at_impact(self):
        # Opposite taps in reverse order put the hero at the same spot on the hit.
        for name, scene, moves, tick, kind, left, right in (
            ("ghost", "2:at:1355,1665", [(5, "Left")], 59, 3, 50, 75),
            ("golem", "1:at:1561,962", [(15, "Right")], 117, 4, 75, 50),
            ("goblin", "1:at:1064,930", [(5, "Left")], 29, 6, 30, 45),
            ("dwarf", "2:at:964,1665", [(5, "Left")], 38, 8, 20, 30),
            ("commander", "2:at:2797,3217", [(5, "Left")], 38, 10, 30, 45),
            # Double jump onto the left edge of the first tentacle platform.
            ("platform", "1:at:11918,1170", [(152, "Right"), (25, "-"), (1, "Up"),
             (20, "-"), (1, "Up"), (10, "-"), (3, "Right")], 344, 13, 15, 10),
            # Face away from Shadow when it summons a tentacle under the hero.
            ("summoned", "1:at:11918,1170", [(16, "Right"), (326, "-"),
             (1, "Right"), (1, "Left")], 460, 13, 15, 10),
        ):
            with self.subTest(enemy=name):
                # Allow two ticks to settle and two for the taps.
                wait = tick - 4 - sum(duration for duration, _ in moves)
                face_left = self.play_moves(name + "-left", scene, *moves, (wait, "-"),
                                            (1, "Right"), (1, "Left"))
                face_right = self.play_moves(name + "-right", scene, *moves, (wait, "-"),
                                             (1, "Left"), (1, "Right"))
                self.assertEqual(self.assert_melee_hit(face_left, tick, kind, "0", left),
                                 self.assert_melee_hit(face_right, tick, kind, "1", right))
                if name == "summoned":
                    summon = state(face_left, 346)
                    self.assertEqual(summon["facing"], "0")
                    self.assertIn("11@12420,1164:2,", summon["hits"])
                    self.assertEqual(int(state(face_left, 345)["hp"]) - int(summon["hp"]), 2)

    def test_arrow_from_behind_keeps_its_base_damage(self):
        run = self.play_moves("arrow", "2:at:1200,2065", (80, "-"))
        with (run / "trace.txt").open() as trace:
            frames = (parse_state(row) for row in trace)
            hits = [frame for frame in frames if re.search(r"(?:^|,)16@", frame["hits"])]
        self.assertEqual(len(hits), 1)
        self.assertEqual(hits[0]["facing"], "5")
        self.assertRegex(hits[0]["hits"], r"(?:^|,)16@119\d(?:\.\d+)?,[0-9.]+:10,")
        self.assertEqual(hits[0]["hp"], "990")

    def test_commander_calls_one_squad_on_contact(self):
        run = self.play_moves("squad", "1:at:8615,1170", (42, "Left"), (50, "-"))
        before = state(run, 2)
        contact = state(run, 3)
        self.assertNotIn("332", before["contacts"].split(","))
        self.assertIn("332", contact["contacts"].split(","))
        self.assertIn("8@8544,1173:75,", contact["actors"])
        self.assertIn("9@8604,1173:75,", contact["actors"])
        for kind in ("8", "9"):
            pattern = rf"(?:^|,){kind}@"
            old_count = len(re.findall(pattern, before["actors"]))
            for tick in (3, 42, 94):
                actors = state(run, tick)["actors"]
                self.assertEqual(len(re.findall(pattern, actors)), old_count + 1, (kind, tick))

    def test_arrow_hits_the_squad_in_either_spawn_order(self):
        for name, summon, shot, impact, moves in (
                ("early", 40, 35, 46, ((1, "Left,Space"), (37, "Left"), (40, "-"))),
                ("late", 4, 46, 58, ((11, "Left"), (1, "Left,Space"), (70, "-")))):
            with self.subTest(name=name):
                run = self.play_moves(name, "1:at:8867,1234", *moves)
                self.assertIn("8@8795,1237:75,", state(run, summon)["actors"])
                self.assertIn("15@", state(run, shot)["actors"])
                # Only the moving reinforcement takes a hit. The other dwarf is asleep.
                for tick in (impact - 1, impact, impact + 1, 61):
                    actors = state(run, tick)["actors"]
                    self.assertIn("8@8780,1237:75,", actors)
                    health = re.findall(r"(?:^|,)8@[0-9.]+,1237:(\d+)(?=,)", actors)
                    self.assertCountEqual(health, ["75", "75" if tick < impact else "50"])
                self.assertNotIn("15@", state(run, impact + 1)["actors"])

    def test_arrow_hits_the_summoned_archer_from_the_left(self):
        run = self.play_moves("right", "1:at:8729,1202", (50, "Right"), (1, "Right,Space"),
                              (37, "Right"), (40, "-"))
        # The shot leaves the bow six ticks before the commander calls the squad.
        shot = state(run, 85)["actors"]
        self.assertIn("15@", shot)
        self.assertNotIn("9@8855,1237:", shot)
        self.assertIn("9@8855,1237:75,", state(run, 91)["actors"])
        self.assertIn("9@8855,1237:50,", state(run, 96)["actors"])
        self.assertNotIn("15@", state(run, 97)["actors"])

    def test_one_arrow_hits_only_one_member_of_an_overlapping_patrol(self):
        run = self.play_moves("patrol", "3:at:2850,2818", (373, "-"), (1, "Right,Space"), (65, "-"))
        # The two dwarves and their commander share a patrol on the mountain.
        for tick in (411, 412, 413, 441):
            actors = state(run, tick)["actors"]
            group = re.findall(r"(?:^|,)(8|10)@([0-9.]+),2821:(\d+)(?=,)", actors)
            self.assertCountEqual([kind for kind, _, _ in group], ["8", "8", "10"])
            if tick == 411:
                self.assertIn("15@", actors)
                self.assertEqual(len({x for _, x, _ in group}), 1)
            if tick == 413:
                self.assertNotIn("15@", actors)
            health = sum(int(hp) for _, _, hp in group)
            self.assertEqual(health, 250 if tick == 411 else 225, tick)

    def floor_pixels(self, capture, center):
        from PIL import Image

        # Inspect the same 48 by 16 world pixels below floor 751 in both views.
        with Image.open(capture) as picture:
            self.assertEqual(picture.size, (1280, 720))
            left = (200 - center + 320) * 2
            floor = picture.crop((left, 444, left + 96, 476)).convert("RGB")
            self.assertTrue(any(low != high for low, high in floor.getextrema()),
                            f"No floor texture at camera x={center} in {capture}")
            return floor.tobytes()

    def test_left_camera_limit(self):
        script = self.root / "edge.input"
        script.write_text("timle.input 1 42\n5 - -\n")
        strips = []
        for x, center in ((300, 320), (364, 364)):
            run = self.play(f"edge-{x}", "--play", script, "--scene", f"2:at:{x},3105",
                            "--capture", "4")
            frame = state(run, 4)
            self.assertIn("751", frame["contacts"].split(","))
            self.assertEqual(frame["camera"], f"{center},3105")
            strips.append(self.floor_pixels(run / "frame-4.png", center))
        self.assertEqual(strips[0], strips[1], "Moving the view changed the same floor tiles")

    def test_third_level_stairs_work_in_both_directions(self):
        for start, direction, ticks, top_x, top_y, steps in (
            ("6140,4290", "Left", 369, 5609, 3794, {5047, 5048, 5049}),
            ("6048,3842", "Right", 74, 6155, 3778, {6308, 6309, 6310, 6311}),
        ):
            with self.subTest(start=start, direction=direction):
                run = self.play_moves(direction, "3:at:" + start, (ticks, direction), (10, "-"))
                landing = state(run, ticks + 2)
                self.assertEqual(landing["level"], "3")
                self.assertEqual(landing["ground"], "1")
                self.assertEqual(float(landing["y"]), top_y)
                self.assertAlmostEqual(float(landing["x"]), top_x, delta=1)
                contacts = set()
                with (run / "trace.txt").open() as trace:
                    for row in trace:
                        contacts.update(int(token) for token in parse_state(row)["contacts"].split(",")
                                        if token)
                self.assertTrue(steps.issubset(contacts), steps - contacts)
                self.play(direction + "-repeat", "--replay", run)

    def test_hit_turns_the_dwarf_and_its_nearby_ally(self):
        for fire in (False, True):
            with self.subTest(fire=fire):
                run = self.play_moves(f"call-{fire}", "1:at:6400,1106",
                                      (1, "Right,Space" if fire else "Right"), (80, "-"))
                with (run / "trace.txt").open() as trace:
                    rows = [parse_state(line) for line in trace]
                pair = [(enemy_on_floor(row, 8, 1136, 6384, 6590),
                         enemy_on_floor(row, 8, 1136, 6590)) for row in rows[38:]]
                if fire:
                    hit = next(i for i, (first, _) in enumerate(pair) if first.hp == 50)
                    self.assertGreater(hit, 0)
                    self.assertEqual([actor.pose.scale for actor in pair[hit - 1]], [-0.5, -0.5])
                    first, ally = pair[hit]
                    self.assertEqual(ally.hp, 75)
                    self.assertEqual((first.pose.scale, ally.pose.scale), (0.5, 0.5))
                    for actor, after in zip(pair[hit], pair[hit + 1]):
                        self.assertLess(after.x, actor.x)
                else:
                    for first, ally in pair:
                        self.assertEqual((first.hp, ally.hp), (75, 75))
                        self.assertEqual((first.pose.scale, ally.pose.scale), (-0.5, -0.5))

    def test_distant_dwarf_keeps_patrolling_after_a_hit(self):
        run = self.play_moves("distant", "2:at:1760,4753", (1, "Right,Space"), (89, "-"))
        with (run / "trace.txt").open() as trace:
            rows = [parse_state(line) for line in trace]
        # Before the first direction key, the idle hero faces right.
        near = [enemy_on_floor(row, 8, 4783, 1700, 1750) for row in rows[1:3]]
        self.assertAlmostEqual(near[1].x - near[0].x, 1.8, delta=0.01)
        hit = next(i for i, row in enumerate(rows) if re.search(r"8@19[\d.]+,4756:50,", row["actors"]))
        for row in rows[hit:hit + 5]:
            far = re.search(r"8@(2[12][\d.]+),4756:75,", row["actors"])
            self.assertIsNotNone(far, row["tick"])
            self.assertAlmostEqual(float(far[1]), 2080 + (int(row["tick"]) - 1) * 1.2, delta=0.1)

    def test_goblin_pursues_when_the_hero_turns_away(self):
        for key, direction in (("Left", -1), ("Right", 1)):
            with self.subTest(key=key):
                run = self.play_moves(f"pursuit-{key}", "1:at:930,930", (10, key))
                def goblin_x(tick):
                    return float(re.search(r"6@([\d.]+),932:50,", state(run, tick)["actors"])[1])
                self.assertAlmostEqual(goblin_x(3) - goblin_x(2), 1.12, delta=0.01)
                speed = 1.68 if direction < 0 else 1.12
                self.assertAlmostEqual(goblin_x(12) - goblin_x(3), direction * 9 * speed, delta=0.02)

    def test_goblin_cannot_pursue_past_the_patrol_border(self):
        run = self.play_moves("limit", "1:at:6592,946", (1, "Right"), (60, "-"))
        with (run / "trace.txt").open() as trace:
            for line in trace:
                row = parse_state(line)
                goblin = re.search(r"6@(65[\d.]+),948:50,", row["actors"])
                self.assertIsNotNone(goblin)
                self.assertLessEqual(float(goblin[1]) + 25, 6576)
                if int(row["tick"]) >= 16:
                    self.assertEqual(float(goblin[1]) + 25, 6576)

    def test_dwarf_steps_up_at_the_end_of_its_patrol(self):
        # Only one pixel of tread 1681 lies inside patrol 100. The border is at x=2608.
        run = self.play_moves("tread", "2:at:2310,1585", (140, "-"))
        with (run / "trace.txt").open() as trace:
            actors = [parse_state(line)["actors"] for line in trace]
        self.assertIn("8@2475,1587:75,", actors[0])
        self.assertIn("8@2568,1584:75,", actors[90])
        self.assertRegex(actors[-1], r"8@25[\d.]+,1587:75,")
        for frame in actors:
            dwarf = re.search(r"8@(2[45][\d.]+),158[47]:75,", frame)
            self.assertIsNotNone(dwarf)
            self.assertLessEqual(float(dwarf[1]) + 40, 2608)

    def test_idle_commander_keeps_the_patrol_across_the_stairwell(self):
        run = self.play_moves("patrol", "2:at:2310,1585", (270, "-"))
        positions = []
        with (run / "trace.txt").open() as trace:
            for line in trace:
                commander = re.search(r"10@(3[34][0-9.]+),5028:100,", parse_state(line)["actors"])
                self.assertIsNotNone(commander)
                positions.append(float(commander[1]))
        self.assertEqual((min(positions), max(positions)), (3300, 3432))

    def test_hovering_archer_retreats_from_the_patrol_limit(self):
        # The dark archer hovers. A low ceiling must not trap it on a ground step.
        run = self.play_moves("hover", "2:at:2310,1585", (106, "-"))
        for tick, x in ((73, 1982.8), (106, 1943.2)):
            row = state(run, tick)
            archer = re.search(r"14@(19[0-9.]+),193[23][0-9.]*:100,", row["actors"])
            self.assertIsNotNone(archer)
            self.assertAlmostEqual(float(archer[1]), x, delta=0.01)

    def test_mage_casts_through_the_ceiling_only_inside_its_circle(self):
        # Mage 5977 is below solids 4820 and 4821. Both starts are above and to its left.
        for x, y, inside in ((6150, 4178, True), (5980, 4066, False)):
            with self.subTest(x=x):
                run = self.play_moves(f"circle-{x}", f"3:at:{x},{y}", (65, "-"))
                with (run / "trace.txt").open() as trace:
                    rows = [parse_state(line) for line in trace]
                for row in rows:
                    self.assertIn("7@6203,4280:150,", row["actors"])
                strike = f"17@{x + 5},{y - 15}:"
                self.assertEqual(any(strike in row["actors"] for row in rows), inside)
                if inside:
                    cast = next(row for row in rows if strike in row["actors"])
                    self.assertEqual(enemy_on_floor(cast, 7, 4320, 6200).pose.scale, -0.5)

    def test_archer_holds_the_patrol_edge(self):
        # Jump over the step into archer 314's sight during its first wait at the right edge.
        run = self.play_moves("edge", "1:at:10192,1298", (16, "-"), (1, "Up"),
                              (40, "Left"), (130, "-"))
        with (run / "trace.txt").open() as trace:
            rows = [parse_state(line) for line in trace]
        self.assertIn("9@9864,1317:75,", rows[39]["actors"])
        self.assertLess(float(rows[39]["y"]) + 30, 1312)
        self.assertGreater(float(rows[58]["y"]) + 30, 1312)
        self.assertLess(float(rows[58]["x"]), 10144)
        releases = [i for i, row in enumerate(rows) if 9884 in arrow_positions(row, 1327.5)]
        self.assertEqual(len(releases), 2)
        for i in releases:
            self.assertGreater(float(rows[i]["x"]), 9884)
            self.assertIn(9888.8, [round(x, 1) for x in arrow_positions(rows[i + 1], 1327.5)])
        for row in rows[39:releases[-1] + 1]:
            self.assertIn("9@9864,1317:75,", row["actors"], row["tick"])
            self.assertEqual(enemy_on_floor(row, 9, 1344, 9800, 9904).pose.scale, -0.5)

    def test_archer_tracks_a_crossing_during_wake(self):
        run = self.play_moves("wake", "1:at:8960,1250", (180, "Right"))
        with (run / "trace.txt").open() as trace:
            rows = [parse_state(line) for line in trace]
        contact = next(i for i, row in enumerate(rows) if "9@9011,1253:" in row["hits"])
        releases = [i for i, row in enumerate(rows) if 9031 in arrow_positions(row, 1263.5)]
        self.assertEqual(releases, [contact + 123])
        shot = releases[0]
        self.assertLess(float(rows[contact]["x"]) + 10, 9031)
        self.assertGreater(float(rows[shot]["x"]), 9031)
        self.assertEqual(enemy_on_floor(rows[shot], 9, 1280, 8900).pose.scale, -0.5)
        self.assertGreater(arrow_positions(rows[shot + 1], 1263.5)[0], 9031)

    def test_archers_turn_during_the_draw(self):
        for scene, kind, floor, tick, scale, moves in (
            ("2:at:1170,2065", 9, 2095, 48, 0.5, ((58, "Left"),)),
            ("2:at:2465,2593", 14, 2623, 105, -0.75, ((45, "-"), (58, "Left"), (12, "-"))),
        ):
            with self.subTest(scene=scene):
                run = self.play_moves(f"cross-{kind}", scene, *moves)
                with (run / "trace.txt").open() as trace:
                    rows = [parse_state(line) for line in trace]
                start = enemy_on_floor(rows[1], kind, floor, 0)
                self.assertEqual(start.pose.scale, -scale)
                self.assertGreater(float(rows[1]["x"]), start.x + start.width)
                release = rows[tick - 1]
                self.assertLess(float(release["x"]) + 20, start.x)
                self.assertEqual(enemy_on_floor(release, kind, floor, 0).pose.scale, scale)
                if kind == 9:
                    for row in rows[:tick]:
                        self.assertIn("9@1124,2068:75,", row["actors"], row["tick"])
                    self.assertEqual(arrow_positions(release, 2078.5), [1144])
                    self.assertLess(arrow_positions(rows[tick], 2078.5)[0], 1144)
                else:
                    for row in rows[:tick]:
                        self.assertEqual(enemy_on_floor(row, kind, floor, 0).x, start.x, row["tick"])
                    self.assertAlmostEqual(magic_arrows(release)[0][0], 2432.2, delta=0.01)
                    self.assertLess(magic_arrows(rows[tick + 6])[0][0], 2432)

    def test_archer_aims_at_the_hero_center_on_the_release_tick(self):
        run = self.play_moves("center", "2:at:1200,2065", (47, "Left"))
        before, shot = state(run, 47), state(run, 48)
        self.assertGreater(float(before["x"]) + 10, 1144)
        self.assertLess(float(shot["x"]) + 10, 1144)
        self.assertEqual(enemy_on_floor(before, 9, 2095, 0).pose.scale, -0.5)
        self.assertEqual(enemy_on_floor(shot, 9, 2095, 0).pose.scale, 0.5)
        self.assertEqual(arrow_positions(shot, 2078.5), [1144])
        # The hero overlaps the launch point. The arrow hits before it can move.
        self.assertIn("16@1144,2078.5:10,", shot["hits"])
        self.assertEqual((shot["hp"], state(run, 49)["hp"]), ("990", "990"))
        self.assertEqual(arrow_positions(state(run, 49), 2078.5), [])

    def test_stationary_archer_waits_outside_detection_range(self):
        run = self.play_moves("outside", "2:at:4518,1937", (150, "-"))
        with (run / "trace.txt").open() as trace:
            rows = [parse_state(line) for line in trace]
        self.assertEqual({row["x"] for row in rows}, {"4518"})
        self.assertFalse(any(magic_arrows(row) for row in rows))
        patrol = [enemy_on_floor(row, 14, 1967, 4958).pose for row in rows]
        self.assertEqual({pose.scale for pose in patrol}, {-0.75, 0.75})
        self.assertEqual({(pose.left, pose.top) for pose in patrol}, {(0, 0)})

    def test_stationary_archer_draws_and_fires_again(self):
        # Archer 3379 first turns to see the hero. Archer 5999 starts facing the hero.
        for scene, floor, origin, scale, detection, releases in (
            ("2:at:4540,1937", 1967, (4983, 1930), -0.75, 33, [137, 215]),
            ("3:at:6012,2258", 2320, (5833, 2283), 0.75, 1, [105, 183]),
        ):
            with self.subTest(scene=scene):
                run = self.play_moves(f"stationary-{floor}", scene, (230, "-"))
                with (run / "trace.txt").open() as trace:
                    rows = [parse_state(line) for line in trace]
                shots = magic_releases(rows, origin)
                self.assertEqual([i + 1 for i in shots], releases)
                for i in shots:
                    self.assertGreater((float(rows[i]["x"]) - origin[0]) * scale, 0)
                    self.assertGreater((magic_arrows(rows[i + 7])[-1][0] - origin[0]) * scale, 0)
                for row in rows[detection - 1:shots[-1] + 1]:
                    archer = enemy_on_floor(row, 14, floor, 0)
                    self.assertEqual((archer.x, archer.pose.scale), (origin[0] - 10, scale), row["tick"])

    def test_dark_archer_recovers_when_the_hero_drops_out_of_sight(self):
        run = self.play_moves("recover", "2:at:2465,2593", (70, "-"), (38, "Right"), (100, "-"))
        with (run / "trace.txt").open() as trace:
            rows = [parse_state(line) for line in trace]
        self.assertGreater(float(rows[120]["y"]), 2623)
        self.assertTrue(magic_arrows(rows[104]))
        for row in rows[120:163]:
            archer = enemy_on_floor(row, 14, 2623, 0)
            self.assertAlmostEqual(archer.x, 2422.2, delta=0.01)
        self.assertGreater(enemy_on_floor(rows[163], 14, 2623, 0).x, 2423)
        self.assertFalse(any(abs(x - 2432.2) < 0.01 for row in rows[120:]
                             for x, _ in magic_arrows(row)))

    def test_archer_killed_on_release_cannot_fire(self):
        # Delay the fatal hit by one tick to distinguish a canceled shot from a missed draw.
        for scene, kind, floor, delay, releases in (
            ("2:at:1200,2065", 9, 2095, 29, [48, 111, 173]),
            ("2:at:2465,2593", 14, 2623, 75, [105, 183, 261]),
        ):
            for late in (0, 1):
                with self.subTest(scene=scene, late=late):
                    run = self.play_moves(f"fatal-{kind}-{late}", scene, (delay + late, "-"),
                                          (1, "Left,Space"), (144, "Space"), (65, "-"))
                    with (run / "trace.txt").open() as trace:
                        rows = [parse_state(line) for line in trace]
                    hp = [enemy_on_floor(row, kind, floor, 0).hp for row in rows]
                    self.assertEqual(hp.index(0) + 1, releases[-1] + late)
                    if kind == 9:
                        shots = [i for i, row in enumerate(rows, 1)
                                 if 1144 in arrow_positions(row, 2078.5)]
                    else:
                        shots = [i + 1 for i in magic_releases(rows, (2432.2, 2586))]
                    self.assertEqual(shots, releases if late else releases[:-1])

    def test_enemy_death(self):
        # The dwarf sheet faces left. The dark archer sheet faces right.
        for name, scene, kind, floor, aim, scale, last_frame in (
            ("dwarf-left", "2:at:590,1777", 8, 1808, "Right", 0.5, (1500, 0)),
            ("dwarf-right", "2:at:690,1777", 8, 1808, "Left", -0.5, (1500, 0)),
            ("archer-left", "2:at:1090,2065", 9, 2095, "Right", 0.5, (1500, 80)),
            ("archer-right", "2:at:1200,2065", 9, 2095, "Left", -0.5, (1500, 80)),
            ("commander-left", "2:at:3380,5025", 10, 5055, "Right", 0.5, (1500, 160)),
            ("commander-right", "2:at:3450,5025", 10, 5055, "Left", -0.5, (1500, 160)),
            ("dark-left", "2:at:2385,2593", 14, 2623, "Right", -0.75, (76, 152)),
            ("dark-right", "2:at:2465,2593", 14, 2623, "Left", 0.75, (76, 152)),
            ("dwarf-border", "2:at:2270,4753", 8, 4783, "Left", -0.5, (1500, 0)),
        ):
            with self.subTest(scene=name):
                # Fire from beyond the right border so the first two hits keep the dwarf facing it.
                approach = ((24, "Right"), (11, "-")) if name == "dwarf-border" else ()
                run = self.play_moves(name, scene, *approach, (1, f"{aim},Space"),
                                      (144, "Space"), (110, "-"))
                with (run / "trace.txt").open() as trace:
                    rows = [parse_state(line) for line in trace][2:]
                # Follow the leading dwarf as the other two enter the camera from the left.
                enemies = []
                for row in rows:
                    min_x = 0
                    if name == "dwarf-border":
                        min_x = enemies[-1].x if enemies else 2050
                    enemies.append(enemy_on_floor(row, kind, floor, min_x))
                hit = next((i for i, enemy in enumerate(enemies) if enemy.hp <= 0), None)
                self.assertIsNotNone(hit, "The arrows did not kill the target")
                self.assertGreater(hit, 0)
                self.assertGreater(len(enemies), hit + 40)
                before, impact = enemies[hit - 1], enemies[hit]
                self.assertEqual(before.hp, 25)
                self.assertEqual(before.pose.scale, scale)
                self.assertEqual(impact.pose.scale, scale)
                if name == "dwarf-border":
                    self.assertEqual(impact.x + impact.width, 2287)

                with self.subTest(effect="blood"):
                    # The first visible splash extends five pixels on either side.
                    blood = rows[hit + 40]["blood"].rstrip("|").split("|")
                    self.assertEqual(len(blood), 1)
                    self.assertTrue(blood[0], "Missing blood after the fatal hit")
                    x, y, opacity = map(float, blood[0].split(","))
                    self.assertGreater(opacity, 0)
                    self.assertLessEqual(impact.x + 5, x)
                    self.assertLessEqual(x, impact.x + impact.width - 5)
                    self.assertTrue(impact.y <= y <= impact.y + impact.height, (y, impact))
                    if kind in (8, 9, 10):
                        self.assertAlmostEqual(x, impact.x + impact.width / 2, delta=0.01)
                        self.assertAlmostEqual(y, impact.y + impact.height / 2, delta=0.01)

                with self.subTest(effect="pose"):
                    # A moving enemy can take one last 1.2-pixel step before impact.
                    self.assertAlmostEqual(impact.pose.x, before.pose.x, delta=1.21)
                    self.assertEqual(impact.pose.y, before.pose.y)
                    for i in range(hit + 1, hit + 41):
                        pose = enemies[i].pose
                        self.assertEqual(pose[:5], impact.pose[:5], rows[i]["tick"])
                    self.assertEqual((pose.left, pose.top), last_frame)

    def test_mage_holds_the_last_position_on_death(self):
        for start, approach, attack, scale, hit in (
            (4734, ((2, "Right"), (8, "Left")), "Right,Space", -0.5, 290),
            (4807, (), "Left,Space", 0.5, 282),
        ):
            with self.subTest(start=start):
                run = self.play_moves(f"mage-{start}", f"2:at:{start},1825", *approach,
                                      (1, attack), (310, "Space"), (60, "-"))
                before = enemy_on_floor(state(run, hit - 1), 7, 1855, 0)
                self.assertEqual(before.hp, 25)
                self.assertEqual(before.pose.scale, scale)
                with (run / "trace.txt").open() as trace:
                    frames = [parse_state(row) for row in trace]
                self.assertGreater(len(frames), hit + 40)
                for row in frames[hit - 1:hit + 40]:
                    mage = enemy_on_floor(row, 7, 1855, 0)
                    self.assertEqual(mage.hp, 0)
                    self.assertEqual(mage.pose[:5], before.pose[:5], row["tick"])
                self.assertNotEqual(mage.pose.top, before.pose.top)

    def test_hero_death(self):
        for direction, facing, live_row, dead_row in (
            ("Left", "0", 77, 1869), ("Right", "1", 1104, 848),
        ):
            with self.subTest(direction=direction):
                run = self.play_moves(f"fall-{direction}", "2:at:2294,2593",
                                      (20, direction), (80, "-"))
                with (run / "trace.txt").open() as trace:
                    rows = [parse_state(line) for line in trace]
                hit = next((i for i, row in enumerate(rows) if int(row["hp"]) <= 0), None)
                self.assertIsNotNone(hit, "The hero missed the death zone")
                self.assertGreater(hit, 0)
                self.assertGreater(len(rows), hit + 45)
                before = rows[hit - 1]
                live = Pose(*map(float, before["heroPose"].split(",")))
                self.assertEqual(live.top, live_row)
                self.assertEqual(before["facing"], facing)
                for row in rows[hit:hit + 46]:
                    pose = Pose(*map(float, row["heroPose"].split(",")))
                    self.assertEqual(row["facing"], facing)
                    self.assertEqual(pose[2:5], live[2:5])
                    self.assertIn(pose.top, (live_row, dead_row))
                    # The hero falls to the floor while the death frames play.
                    self.assertAlmostEqual(pose.x, live.x, delta=1)
                    self.assertAlmostEqual(pose.y - float(row["y"]),
                                           live.y - float(before["y"]), delta=0.01)
                self.assertEqual((pose.left, pose.top), (1869, dead_row))
                self.assertEqual(float(row["y"]), 2659)

    def test_scene_rejects_the_rune_seal_throne_seal_and_king(self):
        script = self.root / "start.input"
        script.write_text("timle.input 1 42\n8 - -\n")
        for target in ("9312,1154", "13024,1474", "12670,1490"):
            with self.subTest(target=target):
                self.play("start-" + target, "--play", script, "--scene", "3:at:" + target,
                          failure="No safe landing")

    def test_both_routes_finish_and_restart_from_the_title(self):
        intro = (SCRIPTS / "level-one.input").read_text() + (SCRIPTS / "castle.moves").read_text()
        for route, lever in (("mountain", "0"), ("lever", "1")):
            with self.subTest(route=route):
                script = self.root / f"{route}.input"
                script.write_text(intro + (SCRIPTS / f"{route}.moves").read_text())
                run = self.play(route, "--play", script)
                self.assertIn("scene=", (run / "run.txt").read_text().splitlines())
                self.assertEqual(state(run, 1)["scenes"], "/Title")
                dialogs = []
                doors = []
                ending_lines = set()
                saved_at_fork = False
                terrace_step = None
                paused = False
                cleared = False
                with (run / "trace.txt").open() as trace:
                    for line in trace:
                        row = parse_state(line)
                        if row["scenes"] == "/Menu" and ending_lines:
                            cleared = True
                        if row["level"] != "3" or row["scenes"] == "/Loading":
                            continue
                        self.assertEqual(row["lives"], "3", row["tick"])
                        if row["checkpoint"] == "2720,3426":
                            saved_at_fork = True
                        if terrace_step is None and row["ground"] == "1" and "5724" in row["contacts"].split(","):
                            terrace_step = row
                        if row["scenes"] == "/Game/Transit" and row["door"] in ("5334", "5337", "6283"):
                            if not doors or doors[-1] != row["door"]:
                                doors.append(row["door"])
                        if row["scenes"] == "/Game/Dialog/Pause" and row["dialog"] == "33":
                            paused = True
                        if row["scenes"] != "/Game/Dialog":
                            continue
                        if not dialogs or dialogs[-1] != row["dialog"]:
                            dialogs.append(row["dialog"])
                        if row["dialog"] == "33":
                            self.assertEqual((row["status"], row["end"], row["ground"]), ("3", "1", "1"))
                            self.assertEqual((row["lever"], row["rune"], row["kingDefeated"]), (lever, "1", "1"))
                            self.assertGreater(int(row["hp"]), 0)
                            ending_lines.add(row["text"])
                self.assertTrue(saved_at_fork)
                self.assertEqual(doors, (["5334"] if lever == "1" else []) + ["5337", "6283"])
                self.assertEqual(dialogs, ["28", "29", "30", "31", "32", "33"])
                self.assertEqual((len(ending_lines), paused), (4, True) if lever == "0" else (1, False))
                self.assertTrue(cleared)
                self.assertEqual((row["level"], row["scenes"], row["status"]), ("1", "/Game", "0"))
                self.assertEqual((row["lives"], row["hp"], row["choices"]), ("3", "1000", "0,0,"))
                self.assertEqual(set(row["quests"]), {"0"})
                self.assertEqual((row["x"], row["y"]), ("400", "1026"))
                repeat = self.play(f"{route}-repeat", "--replay", run)
                self.assertTrue(filecmp.cmp(run / "trace.txt", repeat / "trace.txt", shallow=False))
                if route == "mountain":
                    self.assertIsNotNone(terrace_step)
                    self.assert_single_jump_onto_terrace(run, terrace_step)

    def assert_single_jump_onto_terrace(self, run, step):
        # Reuse the earned rune and victory. A single jump touches the exit one tick before landing.
        walk = round((13480 - float(step["x"])) / 1.44)
        self.assertGreaterEqual(walk, 0)
        tick = int(step["tick"])
        prefix = (run / "input.txt").read_text().splitlines(keepends=True)[:tick + 1]
        script = self.root / "single-jump.tape"
        script.write_text("".join(prefix) + "1 Right -\n" * walk +
                          "1 Right,Up +Up\n1 Right -Up\n25 Right -\n1 Left -Right,+Left\n")
        jump = self.play("single-jump", "--play", script)
        with (jump / "trace.txt").open() as trace:
            airborne, landing = map(parse_state, deque(trace, maxlen=2))
        self.assertIn("6388", airborne["contacts"].split(","))
        self.assertEqual((airborne["ground"], airborne["end"], airborne["scenes"]), ("0", "0", "/Game"))
        self.assertLess(float(landing["x"]), float(airborne["x"]))
        self.assertEqual((landing["ground"], landing["end"], landing["dialog"]), ("1", "1", "33"))

    def test_gray_shaft_requires_a_jump_and_retries_on_the_ledge(self):
        fall = self.play_moves("fall", "3:at:4850,3730", (50, "Right"), (210, "-"))
        self.assertLessEqual(int(state(fall, 52)["hp"]), 0)
        retry = state(fall, 262)
        self.assertEqual((retry["lives"], retry["x"], retry["y"]), ("2", "4840", "3730"))
        jump = self.play_moves("jump", "3:at:4840,3730", (10, "Right"), (1, "Right,Up"),
                               (29, "Right"), (1, "Right,Up"), (31, "Right"), (10, "-"))
        landing = state(jump, 84)
        self.assertEqual((landing["lives"], landing["y"], landing["ground"]), ("3", "3698", "1"))
        self.assertIn("4357", landing["contacts"].split(","))

    def test_gray_climb_is_open_but_neither_shortcut_door_opens_early(self):
        for door, start in ((5334, "6678,4226"), (5335, "7638,3954"), (5336, "4598,2898")):
            with self.subTest(door=door):
                run = self.play_moves(str(door), "3:at:" + start, (1, "E"), (75, "-"))
                self.assertIn(str(door), state(run, 2)["contacts"].split(","))
                after = state(run, 78)
                self.assertEqual(after["lever"], "0")
                self.assertEqual(after["scenes"], "/Game")
                if door == 5336:
                    self.assertEqual(after["door"], "5337")
                else:
                    self.assertEqual(after["door"], "0")
                    self.assertIn(str(door), after["contacts"].split(","))

    def test_lever_needs_a_fresh_press_to_take_the_return_door(self):
        run = self.play_moves("lever", "3:at:7450,3938", (1, "E"), (125, "Right,E"),
                              (12, "-"), (1, "E"), (75, "-"))
        self.assertEqual(state(run, 2)["leverReady"], "1")
        pulled = state(run, 3)
        self.assertEqual((pulled["leverReady"], pulled["lever"]), ("0", "1"))
        waiting = state(run, 140)
        self.assertEqual((waiting["door"], waiting["scenes"]), ("5335", "/Game"))
        arrival = state(run, 216)
        self.assertEqual((arrival["door"], arrival["lever"]), ("5334", "1"))
        self.assertEqual(arrival["checkpoint"], "6664,4226")
        self.play("repeat", "--replay", run)

    def test_rune_guard_blocks_the_hall_until_the_hero_shoots(self):
        for action in ("Right,Up", "Space"):
            script = self.root / f"{action}.input"
            script.write_text("timle.input 1 42\n2 - -\n1 - Down,Return\n" + f"480 {action} -\n")
            run = self.play(action, "--play", script, "--scene", "3:at:9152,1186")
            self.assertEqual(state(run, 2)["dialog"], "29")
            after = state(run, 483)
            if action == "Space":
                self.assertEqual((after["rune"], after["dialog"]), ("1", "30"))
            else:
                self.assertEqual(after["rune"], "0")
                self.assertLessEqual(float(after["x"]), 9292)
                self.assertEqual(after["end"], "0")

    def test_king_rear_hit_uses_the_same_rule_as_the_dark_golem(self):
        impacts = []
        for face, direction, damage in (("Left", "0", 150), ("Right", "1", 225)):
            other = "Right" if face == "Left" else "Left"
            script = self.root / f"king-{face}.input"
            script.write_text("timle.input 1 42\n2 - -\n1 - Down,Return\n236 - -\n"
                              f"1 {other} -\n1 {face} -\n")
            run = self.play(f"king-{face}", "--play", script, "--scene", "3:at:12864,1490")
            impact = state(run, 241)
            self.assertEqual(impact["facing"], direction)
            self.assertEqual(int(state(run, 240)["hp"]) - int(impact["hp"]), damage)
            self.assertRegex(impact["hits"], rf"^12@[0-9.]+,1460:{damage},$")
            impacts.append((impact["x"], impact["y"], impact["golem"]))
        self.assertEqual(impacts[0], impacts[1])

    def test_west_steps_do_not_put_the_hero_beyond_the_kings_reach(self):
        script = self.root / "west.input"
        script.write_text("timle.input 1 42\n2 - -\n1 - Down,Return\n164 Left -\n"
                          "1 Left,Up -\n25 Left -\n12 - -\n1 Right -\n1250 Space -\n")
        run = self.play("west", "--play", script, "--scene", "3:at:12864,1490")
        ledge = state(run, 225)
        self.assertGreaterEqual(float(ledge["x"]), 12624)
        self.assertEqual(ledge["kingDefeated"], "0")
        self.assertLess(int(state(run, 1390)["hp"]), int(ledge["hp"]))

    def test_king_can_hit_the_hero_at_the_closed_throne_seal(self):
        script = self.root / "retreat.input"
        script.write_text("timle.input 1 42\n2 - -\n1 - Down,Return\n110 Right -\n320 - -\n")
        run = self.play("retreat", "--play", script, "--scene", "3:at:12864,1490")
        ledge = state(run, 113)
        self.assertEqual((ledge["x"], ledge["y"], ledge["hp"]), ("13004", "1474", "1000"))
        hit = state(run, 433)
        self.assertEqual(hit["lives"], "3")
        self.assertAlmostEqual(float(hit["x"]), float(ledge["x"]), delta=0.1)
        self.assertLess(int(hit["hp"]), int(ledge["hp"]))
        self.assertGreater(float(hit["golem"].split(",")[1]) + 70, float(hit["x"]))

    def test_king_attacks_and_resets_outside_the_arena_on_retry(self):
        run = self.play("king", "--play", SCRIPTS / "king-retry.input", "--scene", "3:at:12864,1490")
        self.assertEqual(state(run, 2)["dialog"], "31")
        self.assertEqual(state(run, 3)["scenes"], "/Game/Dialog/Pause")
        self.assertEqual(state(run, 4)["scenes"], "/Game/Dialog")
        self.assertLess(int(state(run, 350)["hp"]), 1000)
        retry = state(run, 1005)
        self.assertEqual((retry["lives"], retry["kingDefeated"]), ("2", "0"))
        self.assertEqual((retry["x"], retry["y"]), ("12968", "1490"))
        self.assertEqual(retry["golem"], "400,12656,1460,0")

        second = state(run, 1736)
        self.assertTrue(0 < int(second["golem"].split(",")[0]) < 400)
        won = state(run, 1998)
        self.assertEqual((won["lives"], won["kingDefeated"], won["dialog"]), ("2", "1", "32"))
        # The same hero reaches the terrace after defeating the king but lacks the rune.
        terrace = state(run, 2809)
        self.assertIn("6388", terrace["contacts"].split(","))
        self.assertEqual((terrace["kingDefeated"], terrace["rune"], terrace["end"]), ("1", "0", "0"))
        self.assertEqual((terrace["scenes"], terrace["lives"]), ("/Game", "2"))

    def test_king_takes_arrow_damage_and_the_exit_still_needs_the_rune(self):
        script = self.root / "fight.input"
        script.write_text("timle.input 1 42\n2 - -\n1 - Down,Return\n90 Right -\n1 Left -\n"
                          "1250 Space -\n")
        run = self.play("fight", "--play", script, "--scene", "3:at:12864,1490")
        health = int(state(run, 350)["golem"].split(",")[0])
        self.assertTrue(0 < health < 400)
        win = state(run, 1344)
        self.assertEqual((win["kingDefeated"], win["dialog"]), ("1", "32"))
        self.assertEqual(win["rune"], "0")
        terrace = self.play_moves("terrace", "3:at:13480,1362", (95, "Right"))
        end = state(terrace, 97)
        self.assertIn("6388", end["contacts"].split(","))
        self.assertEqual((end["x"], end["scenes"], end["end"]), ("13580", "/Game", "0"))

    def test_run_turn_release_and_stop(self):
        scene = "2:at:364,3105"
        walk = self.play_moves("walk", scene, (10, "Right"), (10, "Left"), (14, "-"))
        run = self.play_moves("run", scene, (10, "Right,LShift"), (10, "Left,RShift"),
                              (14, "RShift"), (1, "Left,Right,LShift"), (1, "Right,LShift"),
                              (1, "Right"))
        self.assertAlmostEqual(float(state(walk, 12)["x"]), 378.4, delta=0.01)
        self.assertAlmostEqual(float(state(run, 12)["x"]), 382, delta=0.01)
        for route in (walk, run):
            self.assertAlmostEqual(float(state(route, 22)["x"]), 364, delta=0.01)
            self.assertEqual(state(route, 34)["x"], state(route, 36)["x"])
        stopped = float(state(run, 36)["x"])
        self.assertAlmostEqual(stopped, float(state(walk, 36)["x"]), delta=0.01)
        self.assertEqual(float(state(run, 37)["x"]), stopped)
        self.assertAlmostEqual(float(state(run, 38)["x"]), stopped + 1.8, delta=0.01)
        self.assertAlmostEqual(float(state(run, 39)["x"]), stopped + 3.24, delta=0.01)
        self.play("repeat", "--replay", run)

    def test_run_into_wall(self):
        wall = self.play_moves("wall", "2:at:2748,4683", (16, "Left,LShift"))
        self.assertAlmostEqual(float(state(wall, 8)["x"]), 2737.2, delta=0.01)
        for tick in (9, 18):
            blocked = state(wall, tick)
            self.assertEqual((blocked["x"], blocked["y"], blocked["ground"]), ("2736", "4683", "1"))

    def test_run_up_steps(self):
        stairs = self.play_moves("stairs", "2:at:3247,2993", (42, "Right,RShift"))
        top = state(stairs, 44)
        self.assertAlmostEqual(float(top["x"]), 3322.6, delta=0.01)
        self.assertEqual((top["y"], top["ground"]), ("2977", "1"))

    def test_run_up_the_cellar_treads(self):
        run = self.play_moves("run-cellar", "2:at:4130,4689", (125, "Right,LShift"))
        self.assert_standing_on(run, 127, 4577, 3252)
        self.assertEqual(state(run, 127)["door"], "3997")

    def test_run_key_keeps_the_platform_ride_at_walking_speed(self):
        scene = "2:at:1704,2289"
        approach = ((20, "Left"), (6, "-"))
        walk = self.play_moves("walk-ride", scene, *approach, (10, "Left"))
        run = self.play_moves("shift-ride", scene, *approach, (10, "Left,LShift"))
        self.assertIn("748", state(walk, 28)["contacts"].split(","))
        self.assertAlmostEqual(float(state(walk, 28)["x"]) - float(state(walk, 38)["x"]),
                               27.2, delta=0.01)
        for tick in range(29, 39):
            regular, shifted = state(walk, tick), state(run, tick)
            self.assertEqual((regular["ground"], regular["y"]), ("1", "2293"))
            for key in ("x", "y", "ground"):
                self.assertEqual(shifted[key], regular[key], (tick, key))

    def test_run_only_after_landing(self):
        scene = "2:at:364,3105"
        walk = self.play_moves("jump", scene, (1, "Right,Up"), (31, "Right"))
        run = self.play_moves("shift-jump", scene, (1, "Right,Up,LShift"), (31, "Right,LShift"))
        for tick in range(3, 34):
            normal, shifted = state(walk, tick), state(run, tick)
            self.assertEqual(shifted["ground"], "0" if tick < 33 else "1", tick)
            for field in ("x", "y", "dy"):
                self.assertEqual(shifted[field], normal[field], (tick, field))
        self.assertAlmostEqual(float(state(run, 34)["x"]) - float(state(walk, 34)["x"]),
                               0.36, delta=0.01)

    def test_run_with_rebound_left_pause_and_attack(self):
        # Assign LShift to Move Left in Settings. RShift remains available to run.
        script = self.root / "bindings.input"
        script.write_text("timle.input 1 42\n1 - -\n1 - Return\n1 - Down,Return\n"
                          "1 - Return,LShift\n1 - Up,Return\n1 - Up,Return\n8 - -\n"
                          "1 LShift -\n1 LShift,RShift -\n3 LShift,RShift P\n"
                          "1 LShift,RShift Return\n4 LShift,RShift,Space -\n")
        run = self.play("bindings", "--play", script)
        self.assertEqual(state(run, 3)["scenes"], "/Menu/Settings")
        self.assertEqual(state(run, 14)["scenes"], "/Game")
        start = float(state(run, 14)["x"])
        self.assertAlmostEqual(float(state(run, 15)["x"]), start - 1.44, delta=0.01)
        self.assertAlmostEqual(float(state(run, 16)["x"]), start - 3.24, delta=0.01)
        self.assertEqual(state(run, 19)["scenes"], "/Game/Pause")
        self.assertEqual(state(run, 19)["x"], state(run, 16)["x"])
        self.assertAlmostEqual(float(state(run, 20)["x"]), start - 5.04, delta=0.01)
        self.assertAlmostEqual(float(state(run, 20)["x"]) - float(state(run, 21)["x"]),
                               1.44, delta=0.01)
        self.assertEqual(state(run, 24)["shot"], "1")
        self.assertEqual(state(run, 24)["x"], state(run, 21)["x"])

    def test_walk_up_stairs(self):
        for scene, direction, ticks, top_x, top_y in (
            ("2:at:3247,2993", "Right", 51, 3320, 2977),
            ("2:at:1500,5137", "Left", 181, 1240, 5025),
            ("2:at:588,2001", "Left", 48, 520, 1969),
            ("2:at:2320,1121", "Right", 105, 2470, 1009),
            ("2:at:2652,3217", "Left", 106, 2500, 3105),
            ("2:at:3612,1121", "Left", 102, 3465, 1009),
        ):
            with self.subTest(scene=scene, direction=direction):
                run = self.play_moves(f"stairs-{top_x}", scene, (ticks, direction))
                top = state(run, 2 + ticks)
                self.assertAlmostEqual(float(top["x"]), top_x, delta=2)
                self.assertEqual(float(top["y"]), top_y)
                self.assertEqual(top["ground"], "1")

    def assert_standing_on(self, run, tick, y, floor):
        frame = state(run, tick)
        self.assertEqual((float(frame["y"]), frame["ground"]), (y, "1"), tick)
        self.assertIn(str(floor), frame["contacts"].split(","), tick)

    def test_walk_up_and_back_down_the_castle_door_steps(self):
        for x, y, middle, top, bottom in ((4807, 1825, 3751, 2872, 2868),
                                          (5287, 2273, 3741, 2889, 2890)):
            with self.subTest(x=x):
                run = self.play_moves(f"castle-{x}", f"2:at:{x},{y}",
                                      (14, "Right"), (14, "-"), (36, "Right"),
                                      (50, "Left"), (14, "-"))
                self.assert_standing_on(run, 30, y - 24, middle)
                self.assertEqual(state(run, 28)["x"], state(run, 30)["x"])
                self.assert_standing_on(run, 66, y - 48, top)
                self.assert_standing_on(run, 130, y, bottom)
                self.assertAlmostEqual(float(state(run, 130)["x"]), x, delta=0.1)

    def test_walk_between_both_cellar_doors(self):
        run = self.play_moves("cellar", "2:at:4353,4801", (155, "Left"), (155, "Right"),
                              (155, "Left"), (155, "Right,Down"))
        for tick, y, floor in ((115, 4717, 3285), (157, 4689, 3264), (194, 4641, 3956),
                               (215, 4613, 3925), (312, 4577, 3252), (438, 4653, 4310),
                               (467, 4689, 3264), (510, 4717, 3285), (622, 4801, 3265)):
            self.assert_standing_on(run, tick, y, floor)
        self.assertEqual(state(run, 312)["door"], "3997")
        self.assertEqual(state(run, 622)["door"], "3998")
        self.assertEqual(state(run, 622)["hp"], "1000")

    def test_stop_and_reverse_on_the_cellar_steps(self):
        run = self.play_moves("cellar-turn", "2:at:4130,4689", (20, "Right"), (14, "-"),
                              (8, "Left"), (136, "Right"), (14, "-"))
        self.assert_standing_on(run, 36, 4661, 4308)
        self.assertEqual(state(run, 34)["x"], state(run, 36)["x"])
        self.assertEqual(state(run, 44)["ground"], "0")
        self.assert_standing_on(run, 45, 4673, 4305)
        self.assert_standing_on(run, 194, 4577, 3252)
        self.assertEqual(state(run, 194)["door"], "3997")

    def test_castle_ghost_patrols_its_floor_during_the_tower_climb(self):
        run = self.play_moves("castle-ghost", "2:at:2300,1121",
                              (175, "Right"), (149, "Left"), (149, "Right"))
        turns = []
        with (run / "trace.txt").open() as trace:
            next(trace)  # Ghost 3347 starts one pixel above its floor.
            for row in trace:
                frame = parse_state(row)
                ghosts = re.findall(r"(?:^|,)3@([0-9.]+),([0-9.]+):", frame["actors"])
                passage = [(float(x), float(y)) for x, y in ghosts if float(x) > 5000]
                self.assertEqual(len(passage), 1, frame["tick"])
                x, y = passage[0]
                self.assertEqual(y, 2395, frame["tick"])
                self.assertTrue(5696 <= x <= 5741, (frame["tick"], x))
                if x in (5696, 5741) and (not turns or turns[-1] != x):
                    turns.append(x)
        self.assertEqual(frame["tick"], "475")
        self.assertEqual(turns[:3], [5741, 5696, 5741])

    def test_guards_stay_on_their_own_patrol_floors(self):
        # The player is far from each guard. Observe one patrol without contact with that guard.
        for guard, scene, kind, low, high, y, hp in (
            (3352, "2:at:2300,1121", 5, 4576, 4604, 2001, 200),
            (3337, "2:at:2300,1121", 14, 4877, 4994, 1757, 100),
            (6040, "3:at:6012,2258", 5, 11168, 11196, 1954, 200),
        ):
            with self.subTest(guard=guard):
                run = self.play_moves(str(guard), scene, (400, "-"))
                turns = []
                with (run / "trace.txt").open() as trace:
                    next(trace)  # Soldier 3352 starts one pixel above its floor.
                    for line in trace:
                        row = parse_state(line)
                        actors = re.findall(rf"(?:^|,){kind}@([0-9.]+),([0-9.]+):([0-9]+)", row["actors"])
                        patrol = [(float(x), int(health)) for x, top, health in actors
                                  if abs(float(top) - y) <= (2 if kind == 14 else 0)
                                  and low <= float(x) <= high]
                        self.assertEqual(len(patrol), 1, row["tick"])
                        x, health = patrol[0]
                        self.assertEqual(health, hp)
                        if x in (low, high) and (not turns or turns[-1] != x):
                            turns.append(x)
                self.assertEqual(turns[:3], [high, low, high])

    def test_walk_up_the_tower_switchbacks(self):
        run = self.play_moves("tower", "2:at:2300,1121", (175, "Right"), (149, "Left"),
                              (149, "Right"), (149, "Left"), (174, "Right"), (14, "-"))
        self.assert_tower_landings(run, ((177, 2722), (326, 2723), (475, 2721),
                                         (624, 2720), (750, 2725)))
        self.assertIn("2724", state(run, 812)["contacts"].split(","))

    def test_walk_up_the_east_tower(self):
        run = self.play_moves("east-tower", "2:at:3612,1121", (175, "Left"), (149, "Right"),
                              (149, "Left"), (149, "Right"), (135, "Left"), (14, "-"))
        self.assert_tower_landings(run, ((177, 2742), (326, 2754), (475, 2753),
                                         (624, 2752), (750, 2744)))
        arrival = state(run, 751)
        self.assertIn("4069", arrival["contacts"].split(","))
        self.assertEqual((arrival["scenes"], arrival["dialog"]), ("/Game/Dialog", "22"))

    def assert_tower_landings(self, run, landings):
        for (tick, floor), y in zip(landings, (1009, 897, 785, 673, 561)):
            landing = state(run, tick)
            self.assertEqual(float(landing["y"]), y, tick)
            self.assertIn(str(floor), landing["contacts"].split(","), tick)

        previous_y = 1121
        with (run / "trace.txt").open() as trace:
            next(trace)  # The hero settles on the floor on tick 2.
            for row in trace:
                frame = parse_state(row)
                self.assertEqual(frame["ground"], "1", frame["tick"])
                y = float(frame["y"])
                self.assertTrue(0 <= previous_y - y <= 7, frame["tick"])
                previous_y = y

    def test_stop_and_descend_the_tower_steps(self):
        run = self.play_moves("tower-turn", "2:at:2508,1009",
                              (49, "Left"), (14, "-"), (49, "Right"), (14, "-"))
        stopped = state(run, 65)
        self.assertEqual(stopped["x"], state(run, 63)["x"])
        self.assertEqual((stopped["y"], stopped["ground"]), ("973", "1"))
        with (run / "trace.txt").open() as trace:
            frames = (parse_state(row) for row in trace)
            self.assertTrue(any(int(frame["tick"]) > 65 and frame["ground"] == "1"
                                and 973 < float(frame["y"]) < 1009 for frame in frames))
        bottom = state(run, 128)
        self.assertAlmostEqual(float(bottom["x"]), 2508, delta=0.1)
        self.assertEqual((bottom["y"], bottom["ground"]), ("1009", "1"))
        self.assertIn("2722", bottom["contacts"].split(","))

    def test_reverse_partway_down_a_tower_flight(self):
        for ticks in (8, 22):
            with self.subTest(ticks=ticks):
                run = self.play_moves(f"reverse-{ticks}", "2:at:2508,1009", (49, "Left"), (14, "-"),
                                      (ticks, "Right"), (105, "Left"), (14, "-"))
                self.assertEqual(state(run, 65 + ticks)["ground"], "0")
                with (run / "trace.txt").open() as trace:
                    self.assertLessEqual(max(float(parse_state(row)["y"]) for row in trace), 1009)
                self.assertIn("2723", state(run, 184 + ticks)["contacts"].split(","))

    def test_reverse_where_the_treads_meet_solid_steps(self):
        for name, x, direction, ticks, back, reverse, floor in (
            ("west", 2488, "Left", 60, "Right", 8, 2723),
            ("east", 3445, "Right", 52, "Left", 2, 2754),
        ):
            with self.subTest(tower=name):
                run = self.play_moves(name, f"2:at:{x},1009", (ticks, direction), (reverse, back),
                                      (100, direction), (14, "-"))
                top = state(run, 116 + ticks + reverse)
                self.assertEqual((top["ground"], top["y"]), ("1", "897"))
                self.assertIn(str(floor), top["contacts"].split(","))

    def test_walk_back_down_both_towers(self):
        for name, x, first, turn, door in (("west", 2488, "Left", "Right", "3991"),
                                          ("east", 3465, "Right", "Left", "3992")):
            with self.subTest(tower=name):
                run = self.play_moves(name, f"2:at:{x},561", (130, first + ",Down"),
                                      (147, turn + ",Down"), (147, first + ",Down"),
                                      (147, turn + ",Down"), (147, first + ",Down"), (14, "-"))
                for tick, y in ((132, 673), (279, 785), (426, 897), (573, 1009), (720, 1121)):
                    landing = state(run, tick)
                    self.assertEqual(float(landing["y"]), y, tick)
                    self.assertEqual(landing["ground"], "1", tick)
                bottom = state(run, 734)
                self.assertEqual(bottom["hp"], "1000")
                self.assertIn(door, bottom["contacts"].split(","))

    def test_the_valley_rune_replaces_the_castle_rune_bearer(self):
        # After dialog 7, descend to the golem instead of walking past the shaft.
        route = (SCRIPTS / "level-one.input").read_text()
        past_shaft = "12 - Return\n138 Right -\n"
        self.assertEqual(route.count(past_shaft), 1)
        detour = (SCRIPTS / "golem-detour.moves").read_text()
        script = self.root / "rune.input"
        script.write_text(route.replace(past_shaft, detour) + (SCRIPTS / "castle.moves").read_text())
        run = self.play("rune", "--play", script, "--expect-level", "3")
        self.assertEqual(state(run, 1)["scenes"], "/Title")
        fight = state(run, 10434)
        self.assertEqual((fight["dialog"], fight["quests"][7]), ("8", "0"))
        pedestal = state(run, 11355)
        self.assertEqual((pedestal["dialog"], pedestal["quests"][4], pedestal["quests"][7]),
                         ("9", "1", "1"))
        castle = state(run, 16632)
        self.assertEqual((castle["level"], castle["dialog"], castle["choices"]), ("2", "10", "1,1,"))
        self.assertEqual(castle["quests"][7], "1")
        self.assertNotRegex(castle["actors"], r"14@5[678][\d.]+,286[01][\d.]*:")
        mountain = state(run, 38028)
        self.assertEqual((mountain["level"], mountain["scenes"], mountain["choices"]), ("3", "/Game", "1,1,"))
        self.assertEqual(mountain["quests"][:13], "1111111101111")

    def test_title_through_both_cellars_to_the_mountain(self):
        script = self.root / "castle.input"
        script.write_text((SCRIPTS / "level-one.input").read_text() +
                          (SCRIPTS / "castle.moves").read_text())
        run = self.play("castle", "--play", script, "--expect-level", "3")
        self.assertIn("scene=", (run / "run.txt").read_text().splitlines())
        doors = []
        dialogs = []
        last_door = last_dialog = "0"
        with (run / "trace.txt").open() as trace:
            for line in trace:
                row = parse_state(line)
                if row["level"] != "2":
                    continue
                self.assertEqual(row["lives"], "3", row["tick"])
                door = row.get("door", "0")
                if door != "0" and door != last_door and row["scenes"] == "/Game/Transit":
                    doors.append(door)
                last_door = door
                if row["dialog"] != "0" and row["dialog"] != last_dialog:
                    dialogs.append(row["dialog"])
                    if row["dialog"] == "21":
                        self.assertEqual(row["quests"][9:11], "10")
                    elif row["dialog"] == "22":
                        self.assertEqual(row["quests"][10], "1")
                    elif row["dialog"] == "27":
                        self.assertEqual(row["quests"][7], "1")
                    elif row["dialog"] == "26":
                        self.assertEqual(row["quests"][11:13], "10")
                last_dialog = row["dialog"]
        self.assertEqual(doors, ["3988", "3990", "3994", "3997", "3999"])
        self.assert_overlay_holds_pose(run, 33672, "1", "/Loading", 3)
        self.assertEqual([d for d in dialogs if d in ("10", "15", "16", "21", "22", "24", "27", "26")],
                         ["10", "15", "21", "22", "24", "27", "26"])
        self.assertEqual((row["level"], row["scenes"], row["lives"]), ("3", "/Game", "3"))
        self.assertEqual((row["x"], row["y"], row["hp"]), ("780", "2866", "1000"))
        self.assertEqual((row["choices"], row["quests"][:13]), ("1,0,", "1110011101111"))
        repeat = self.play("repeat", "--replay", run, "--expect-level", "3")
        for file in ("trace.txt", "input.txt"):
            self.assertTrue(filecmp.cmp(run / file, repeat / file, shallow=False), file)

    def test_castle_shortcut_and_exit_are_locked_on_arrival(self):
        for door in (3991, 3992):
            with self.subTest(door=door):
                run = self.play_moves(str(door), f"2:object:{door}", (1, "E"), (75, "-"))
                row = state(run, 78)
                self.assertEqual(row["door"], "0")
                self.assertIn(str(door), row["contacts"].split(","))
                self.assertEqual(row["scenes"], "/Game")
        rock = self.play_moves("rock", "2:at:6976,2882", (25, "Right"))
        row = state(rock, 27)
        self.assertIn("4079", row["contacts"].split(","))
        self.assertEqual(row["end"], "0")
        self.assertEqual(row["scenes"], "/Game")

    def test_skipping_heinrich_opens_the_cell_but_not_the_tower(self):
        script = self.root / "cell.input"
        script.write_text("timle.input 1 42\n3 - -\n1 - Down,Return\n50 - -\n50 Right -\n")
        run = self.play("cell", "--play", script, "--scene", "2:at:3540,5137")
        opening = state(run, 3)
        self.assertEqual(opening["speaker"], "heinrich")
        self.assertIn("22@3584,5135:", opening["actors"])
        after = state(run, 104)
        self.assertGreater(float(after["x"]), 3600)
        self.assertEqual(after["scenes"], "/Game")
        self.assertIn("22@3376,527:", after["actors"])
        self.assertIn("22@6784,2800:", after["actors"])

    def test_tower_guard_closes_the_gate_even_if_the_hero_skips_the_dialog(self):
        script = self.root / "tower.input"
        script.write_text("timle.input 1 42\n2 - -\n15 Right -\n1 - Down,Return\n"
                          "95 - -\n45 Left -\n")
        run = self.play("tower", "--play", script, "--scene", "2:at:2590,561")
        self.assertEqual(state(run, 17)["speaker"], "guard")
        row = state(run, 158)
        self.assertEqual(row["scenes"], "/Game")
        self.assertEqual(row["x"], "2576")
        self.assertIn("22@3376,527:", row["actors"])
        self.assertEqual(row["quests"][10], "0")

    def test_tower_retry_reopens_the_gate_for_a_second_attempt(self):
        # Clear the first three ledges and walk off the fourth into the pit.
        script = self.root / "retry.input"
        script.write_text("timle.input 1 42\n2 - -\n101 Right -\n1 - Down,Return\n40 - -\n"
                          "49 Right -\n420 Space -\n55 Right -\n420 Space -\n55 Right -\n420 Space -\n"
                          "43 Right -\n450 - -\n140 Right -\n51 - -\n")
        run = self.play("retry", "--play", script, "--scene", "2:object:4094")
        self.assertEqual(state(run, 1)["x"], "2475")
        self.assertEqual(state(run, 90)["dialog"], "21")
        fall = state(run, 1700)
        self.assertIn("2951", fall["contacts"].split(","))
        self.assertEqual((fall["hp"], fall["quests"][9:11]), ("0", "10"))
        closed = re.search(r"23@2560,(527[.0-9]*):", fall["actors"])
        self.assertIsNotNone(closed)
        retry = state(run, 1900)
        self.assertIn("23@2560,463:", retry["actors"])
        self.assertEqual((retry["x"], retry["y"], retry["lives"]), ("2470", "561", "2"))
        self.assertEqual((retry["hp"], retry["quests"][9:11]), ("1000", "00"))
        entrance = state(run, 2200)
        self.assertGreater(float(entrance["x"]), 2616)
        self.assertEqual((entrance["quests"][9:11], entrance["lives"]), ("10", "2"))
        self.assertIn(closed[0], state(run, 2247)["actors"])

    def test_the_castle_rune_requires_defeating_its_archer(self):
        scene = "2:at:5580,2881"
        idle = self.play_moves("idle", scene, (280, "-"))
        waiting = state(idle, 282)
        self.assertEqual(waiting["quests"][7], "0")
        self.assertEqual(waiting["scenes"], "/Game")
        fight = self.play_moves("fight", scene, (280, "Space"))
        victory = state(fight, 282)
        self.assertEqual(victory["dialog"], "27")
        self.assertEqual(victory["quests"][7], "1")
        self.assertIn("22@6104,2799:", victory["actors"])
        self.assertEqual(victory["end"], "0")

    def test_return_to_the_upper_door(self):
        run = self.play_moves("return", "2:at:2672,1537",
                              (82, "Left"), (14, "-"), (106, "Right"))
        foot = state(run, 98)
        self.assertEqual((foot["y"], foot["ground"]), ("1585", "1"))
        self.assertLess(float(foot["x"]), 2587)
        landing = state(run, 204)
        self.assertEqual((landing["y"], landing["ground"]), ("1537", "1"))
        self.assertGreater(float(landing["x"]), 2672)

    def test_stop_and_walk_back_down_stairs(self):
        run = self.play_moves("turn", "2:at:3247,2993",
                              (14, "Right"), (14, "-"), (14, "Left"), (14, "-"))
        stopped = state(run, 30)
        self.assertEqual(stopped["x"], state(run, 28)["x"])
        self.assertEqual((stopped["y"], stopped["ground"]), ("2985", "1"))
        bottom = state(run, 58)
        self.assertAlmostEqual(float(bottom["x"]), 3247, delta=0.1)
        self.assertEqual((bottom["y"], bottom["ground"]), ("2993", "1"))

    def test_obstacles_block_walking(self):
        for obstacle, scene, direction, x, y in (
            ("wall", "2:at:2748,4683", "Left", 2736, 4683),
            ("gap-9", "2:at:2068,5235", "Right", 2072, 5235),
            ("low-ceiling", "2:at:3267,5074", "Right", 3280, 5073),
            ("covered-ledge", "1:at:3030,1154", "Right", 3036, 1154),
        ):
            with self.subTest(obstacle=obstacle):
                run = self.play_moves(obstacle, scene, (16, direction))
                blocked = state(run, 18)
                self.assertEqual((float(blocked["x"]), float(blocked["y"])), (x, y))
                self.assertEqual(blocked["ground"], "1")

    def test_jump_at_a_step_does_not_gain_extra_height(self):
        run = self.play_moves("takeoff", "2:at:3247,2993", (8, "Right"), (1, "Right,Up"))
        jump = state(run, 11)
        self.assertEqual(jump["ground"], "0")
        self.assertAlmostEqual(float(jump["x"]), 3259)
        self.assertAlmostEqual(float(jump["y"]), 2987.4, delta=0.01)

    def test_land_before_stepping_up(self):
        run = self.play_moves("fall", "2:at:3215,2993", (1, "Right,Up"), (31, "Right"))
        falling = state(run, 32)
        self.assertEqual(falling["ground"], "0")
        self.assertGreater(float(falling["dy"]), 0)
        landing = state(run, 33)
        self.assertEqual((landing["x"], landing["y"], landing["ground"]), ("3259", "2993", "1"))
        step = state(run, 34)
        self.assertGreater(float(step["x"]), 3259)
        self.assertEqual((step["y"], step["ground"]), ("2991", "1"))

    def test_level_one_ledges_require_a_jump(self):
        for scene, direction, wall_x, floor_y, rise in (
            ("1:at:544,1010", "Right", 556, 1010, 32),
            ("1:at:1420,930", "Left", 1408, 930, 16),
        ):
            with self.subTest(scene=scene, rise=rise):
                run = self.play_moves(f"ledge-{rise}", scene, (16, direction),
                                      (1, f"{direction},Up"), (31, direction))
                blocked = state(run, 18)
                self.assertEqual((float(blocked["x"]), float(blocked["y"])), (wall_x, floor_y))
                landed = state(run, 50)
                self.assertEqual(float(landed["y"]), floor_y - rise)
                self.assertEqual(landed["ground"], "1")
                if direction == "Right":
                    self.assertGreaterEqual(float(landed["x"]), wall_x + 20)
                else:
                    self.assertLessEqual(float(landed["x"]), wall_x - 20)

    def assert_door_trip(self, run, ticks, return_press=None):
        changes = {6: "+Transit,", 68: "-Transit,"}
        if return_press:
            changes[return_press + 1] = "+Transit,"
            changes[return_press + 63] = "-Transit,"
        scenes = "/Game"
        with (run / "trace.txt").open() as trace:
            for tick in range(1, ticks + 1):
                row = parse_state(next(trace))
                if tick in changes:
                    scenes = "/Game/Transit" if changes[tick] == "+Transit," else "/Game"
                if tick > 1:
                    self.assertEqual(row["changes"], changes.get(tick, ""), tick)
                self.assertEqual(row["scenes"], scenes, tick)
                returned = return_press and tick >= return_press + 62
                door = "3987" if tick < 67 or returned else "3988"
                self.assertEqual(row["door"], door, tick)
                self.assertIn(door, row["contacts"].split(","), tick)
            self.assertIsNone(next(trace, None))

    def test_held_direction_moves_one_step_on_door_arrival(self):
        for source, key, x, y in (
            (3987, "Up", 1121, 5017),
            (3987, "Left", 1121, 5017),
            (3988, "Up", 3185, 3209),
            # The tower guard locks 3991. The return through its partner stays open.
            (3993, "Right", 2305, 1113),
        ):
            with self.subTest(source=source, key=key):
                name = f"arrival-{source}-{key}"
                script = self.root / f"{name}.input"
                script.write_text(f"timle.input 1 42\n4 - -\n1 - E\n55 - -\n12 {key} -\n200 - -\n")
                run = self.play(name, "--play", script, "--scene", f"2:object:{source}")
                landing = state(run, 67)
                self.assertEqual(landing["scenes"], "/Game/Transit")
                step = {"Left": -1.44, "Right": 1.44, "Up": 0}[key]
                self.assertAlmostEqual(float(landing["x"]), x + step, delta=0.01)
                self.assertEqual(landing["hp"], state(run, 66)["hp"])
                self.assertAlmostEqual(float(landing["y"]), y, delta=6)
                self.assertEqual(state(run, 68)["scenes"], "/Game")
                settled = state(run, 205)
                self.assertEqual(settled["lives"], "3")
                self.assertEqual(state(run, 99)["hp"], "1000")
                if source == 3988:
                    # The ghost hits the idle hero from behind after landing.
                    self.assert_ghost_strike(run, 125)
                    self.assert_ghost_strike(run, 194)
                    self.assertEqual(settled["hp"], "850")
                else:
                    self.assertEqual(settled["hp"], "1000")
                self.assertEqual(settled["ground"], "1")
                self.assertAlmostEqual(float(settled["y"]), y + 8, delta=1)

    def test_arrival_does_not_inherit_the_departure_floor(self):
        script = self.root / "arrival-jump.input"
        script.write_text("timle.input 1 42\n4 - -\n1 - E\n61 - -\n1 Up -\n32 - -\n")
        run = self.play("jump", "--play", script, "--scene", "2:object:3987")
        arrival = state(run, 67)
        self.assertIn("+Up", arrival["input"])
        self.assertEqual((arrival["door"], arrival["y"], arrival["ground"]), ("3988", "5017", "0"))
        self.assertEqual(state(run, 99)["y"], "5025")

    def assert_ghost_strike(self, run, tick):
        strike = state(run, tick)
        self.assertRegex(strike["hits"], r"^3@3134[.0-9]*,3211:75,$")
        self.assertEqual(int(state(run, tick - 1)["hp"]) - int(strike["hp"]), 75)

    def test_immediate_return_does_not_count_as_a_fall_between_rooms(self):
        run = self.play("quick-return", "--play", SCRIPTS / "door-return.input",
                        "--scene", "2:object:3988")
        self.assertEqual(state(run, 67)["door"], "3987")
        self.assertEqual(state(run, 132)["door"], "3988")
        settled = state(run, 169)
        self.assertEqual((settled["ground"], settled["y"]), ("1", "5025"))
        self.assert_ghost_strike(run, 125)
        self.assertEqual(state(run, 132)["hp"], "925")
        self.assertEqual((settled["lives"], settled["hp"]), ("3", "925"))

    def test_door_presses(self):
        scene = ("--scene", "2:object:3987")
        for name, return_press in (("held", None), ("during", None), ("return", 70)):
            with self.subTest(name=name):
                run = self.play(name, "--play", SCRIPTS / f"door-{name}.input", *scene)
                self.assert_door_trip(run, 169, return_press)
                self.play(f"{name}-repeat", "--replay", run)

    def test_door_with_poll_only_then_event_only(self):
        tape = self.root / "taps.input"
        tape.write_text("timle.tape 1 42\n4 - -\n1 E -\n63 - -\n101 - +E,-E\n")
        run = self.play("taps", "--play", tape, "--scene", "2:object:3987")
        self.assert_door_trip(run, 169, return_press=69)

    def test_door_presses_belong_to_the_active_screen(self):
        for events, destination in (("E,Return", "3987"), ("Return,E", "3988")):
            with self.subTest(events=events):
                script = self.root / f"{destination}.input"
                script.write_text(f"timle.input 1 42\n4 - -\n1 - P\n1 - {events}\n80 - -\n")
                run = self.play(destination, "--play", script, "--scene", "2:object:3987")
                self.assertEqual(state(run, 5)["scenes"], "/Game/Pause")
                self.assertEqual(state(run, 6)["scenes"], "/Game")
                self.assertEqual(state(run, 86)["door"], destination)

    def test_door_on_first_update(self):
        scene = ("--scene", "2:object:3987")
        first = self.root / "first.input"
        first.write_text("timle.input 1 42\n165 E -\n")
        run = self.play("first", "--play", first, *scene)
        self.assertEqual(state(run, 2)["changes"], "+Transit,")
        self.assertEqual(state(run, 165)["door"], "3988")
        self.assertEqual(state(run, 165)["scenes"], "/Game")

    def test_door_on_consecutive_taps(self):
        scene = ("--scene", "2:object:3987")
        taps = self.root / "double.input"
        taps.write_text("timle.input 1 42\n4 - -\n1 - E\n1 - E\n163 - -\n")
        run = self.play("double", "--play", taps, *scene)
        self.assert_door_trip(run, 169)

    def test_door_press_between_release_and_poll(self):
        tape = self.root / "late-press.input"
        tape.write_text("timle.tape 1 42\n4 - -\n64 E +E\n1 E -E\n100 E +E\n")
        run = self.play("late-press", "--play", tape, "--scene", "2:object:3987")
        self.assert_door_trip(run, 169, return_press=69)

    def test_restart_after_requesting_a_door(self):
        script = self.root / "restart.input"
        script.write_text("timle.input 1 42\n4 - -\n1 E -\n1 - Escape\n1 - Down,Return\n"
                          "1 - Return\n80 - -\n")
        run = self.play("restart", "--play", script, "--scene", "2:object:3987")
        self.assertEqual(state(run, 6)["scenes"], "/Game/Pause")
        self.assertEqual(state(run, 7)["scenes"], "/Menu")
        self.assertEqual(state(run, 8)["scenes"], "/Loading")
        self.assertEqual(state(run, 8)["changes"], "-Menu,+Loading,")
        self.assertEqual(state(run, 9)["changes"], "-Loading,+Game,")
        self.play("repeat-restart", "--replay", run)
        with (run / "trace.txt").open() as trace:
            for row in trace:
                self.assertNotIn("+Transit,", parse_state(row)["changes"])
        self.assertEqual(state(run, 88)["scenes"], "/Game")
        self.assertEqual(state(run, 88)["level"], "1")

    def test_lower_platform_reverses_at_both_stops(self):
        run = self.play_moves("platforms", "2:at:5287,2273", (458, "-"))
        positions = []
        with (run / "trace.txt").open() as trace:
            for row in trace:
                # The only platform at y=2192 starts flush with its right stop.
                match = re.search(r"(?:^|,)20@([0-9.]+),2192:", parse_state(row)["actors"])
                self.assertIsNotNone(match)
                positions.append(float(match.group(1)))
        # The platform moves up to 1.28 pixels into a stop before it reverses.
        self.assertGreaterEqual(min(positions), 5185 - 1.29)
        self.assertLessEqual(max(positions), 5360 + 1.29)
        self.assertLessEqual(min(positions[:160]), 5185)
        self.assertGreaterEqual(max(positions[160:310]), 5360)
        self.assertLessEqual(min(positions[310:]), 5185)

    def test_isolated_door(self):
        script = SCRIPTS / "door.input"
        scene = ("--scene", "2:object:3987")
        run = self.play("door", "--play", script, *scene)
        self.assertEqual(state(run, 1)["door"], "3987")
        self.assertEqual(state(run, 6)["scenes"], "/Game/Transit")
        self.assertEqual(state(run, 85)["door"], "3988")
        self.assert_door_trip(run, 85)
        fast = self.play("repeat", "--replay", run, "--capture", "48")
        profile = self.play("profile", "--profile", run, "--capture", "48")
        self.assertTrue(filecmp.cmp(fast / "frame-48.png", profile / "frame-48.png", shallow=False))
        with (profile / "profile.csv").open(newline="") as timings:
            ticks = [int(row["tick"]) for row in csv.DictReader(timings)]
        with (run / "trace.txt").open() as trace:
            self.assertEqual(ticks, [int(parse_state(row)["tick"]) for row in trace])
        (self.root / "existing").mkdir()
        self.play("existing", "--play", script, *scene, failure="new directory")
        self.play("assisted", "--replay", run, "--expect-level", "2",
                  failure="isolated scene cannot prove campaign progress")
        no_door = self.root / "no-door.input"
        no_door.write_text(script.read_text().replace("1 E -", "1 - -"))
        stayed = self.play("stayed", "--play", no_door, *scene)
        self.assertEqual(state(stayed, 85)["door"], "3987")
        self.play("unsafe", "--play", script, "--scene", "2:at:100,100",
                  failure="No safe landing")

    def test_pause_keys_during_a_dialog(self):
        run = self.play("dialog", "--play", SCRIPTS / "both-pause.input")
        opening = state(run, 53)
        self.assertEqual(opening["scenes"], "/Game/Dialog")
        self.assertEqual((opening["dialog"], opening["line"]), ("1", "0"))
        for tick, key, resume in ((54, "P", 55), (56, "Escape", 64)):
            paused = state(run, tick)
            self.assertIn(f"+{key},-{key}", paused["input"])
            self.assertEqual(paused["changes"], "+Pause,")
            for step in range(tick, resume):
                self.assertEqual(state(run, step)["scenes"], "/Game/Dialog/Pause")
            resumed = state(run, resume)
            self.assertIn("+Return,-Return", resumed["input"])
            self.assertEqual(resumed["changes"], "-Pause,")
            self.assertEqual(resumed["scenes"], "/Game/Dialog")
        for tick in range(54, 66):
            current = state(run, tick)
            for field in ("dialog", "line", "x", "y", "hp", "frame", "camera", "actors"):
                self.assertEqual(current[field], opening[field], (tick, field))

        self.assertIn("+Return,-Return", state(run, 66)["input"])
        self.assertEqual(int(state(run, 67)["line"]), int(state(run, 65)["line"]) + 1)

        # Hold P through Resume, then release it over the second line.
        self.assertEqual(state(run, 68)["scenes"], "/Game/Dialog/Pause")
        self.assertEqual(state(run, 69)["changes"], "-Pause,")
        self.assertIn("-P", state(run, 70)["input"])
        self.assertEqual(state(run, 70)["scenes"], "/Game/Dialog")
        self.assertEqual(state(run, 70)["line"], state(run, 67)["line"])
        playing = state(run, 86)
        self.assertEqual(playing["scenes"], "/Game")
        self.assertEqual(playing["input"], "1 Right -")
        self.assertGreater(float(playing["x"]), float(state(run, 85)["x"]))
        self.play("repeat", "--replay", run)

    def test_missing_labels_stop_startup_before_the_title(self):
        path = self.copy_texts() / "interface.xml"
        script = self.root / "title.input"
        script.write_text("timle.input 1 42\n1 - -\n")
        for label in ("pause.title", "key.Return"):
            with self.subTest(label=label):
                labels = ET.parse(self.client.parent / "Media/Texts/interface.xml")
                labels.getroot().remove(labels.find(f"text[@id='{label}']"))
                labels.write(path, encoding="utf-8")
                run = self.play(label, "--play", script, failure=f"interface.xml: Missing text {label}")
                self.assertEqual((run / "trace.txt").read_bytes(), b"")

    def test_level_load_requires_oswalds_trigger_instead_of_his_dialog_id(self):
        path = self.copy_texts() / "dialogs.xml"
        script = self.root / "start.input"
        script.write_text("timle.input 1 42\n1 - -\n")
        dialogs = ET.parse(path)
        oswald = dialogs.find("dialog[@level='1'][@id='2']")
        oswald.set("trigger", "27")
        dialogs.write(path, encoding="utf-8")
        failed = self.play("missing", "--play", script, "--scene", "1",
                           failure="dialogs.xml: Missing trigger 2 for level 1")
        self.assertEqual((failed / "trace.txt").read_bytes(), b"")

        oswald.set("id", "27")
        oswald.set("trigger", "2")
        dialogs.write(path, encoding="utf-8")
        run = self.play("renumbered", "--play", script, "--scene", "1:object:504")
        opening = state(run, 1)
        self.assertEqual(opening["dialog"], "27")
        self.assertEqual(opening["speaker"], "oswald")
        self.assertEqual(opening["text"], text_id("Сэр Освальд|Проклятье..."))

    def test_a_line_that_cannot_fit_reports_the_dialog(self):
        path = self.copy_texts() / "dialogs.xml"
        dialogs = ET.parse(path)
        dialogs.find("dialog[@level='1'][@id='7']/line").text = "Ш" * 512
        dialogs.write(path, encoding="utf-8")
        script = self.root / "long.input"
        script.write_text("timle.input 1 42\n1 - -\n")
        self.play("long", "--play", script, "--scene", "1:object:746",
                  failure="dialogs.xml: Text does not fit in dialog 7 on level 1")

        dialogs.find("dialog[@level='1'][@id='7']/line").text = "Слишком длинная строка. " * 120
        dialogs.write(path, encoding="utf-8")
        self.play("paragraph", "--play", script, "--scene", "1:object:746",
                  failure="dialogs.xml: Text does not fit in dialog 7 on level 1")

    def test_required_choices_must_fit_their_controls(self):
        path = self.copy_texts() / "dialogs.xml"
        source = path.read_bytes()
        script = self.root / "choice.input"
        script.write_text("timle.input 1 42\n1 - -\n1 - Down,Return\n")
        for field in ("question", "answer"):
            with self.subTest(field=field):
                dialogs = ET.fromstring(source)
                choice = dialogs.find("choice[@id='1']")
                if field == "question":
                    choice.set("question", "Ш" * 512)
                else:
                    choice.find("option").text = "Ш" * 512
                ET.ElementTree(dialogs).write(path, encoding="utf-8")
                self.play(field, "--play", script, "--scene", "1:object:746",
                          failure=f"dialogs.xml: Shorten the {field} in choice 1")

    def test_skip_requires_an_answer_before_leaving_the_bodies(self):
        script = self.root / "skip.input"
        script.write_text("timle.input 1 42\n1 - -\n1 - Down,Return\n1 - Return\n"
                          "1 - Return\n2 - -\n")
        run = self.play("skip", "--play", script, "--scene", "1:object:746")
        question = state(run, 2)
        self.assertEqual(question["scenes"], "/Game/Dialog/Choosing")
        self.assertEqual(question["choice"], "1")
        self.assertEqual(question["question"], text_id("Хотите ли вы обыскать тела?"))
        self.assertEqual(question["choices"], "0,0,")
        answered = state(run, 3)
        self.assertEqual(answered["scenes"], "/Game/Dialog")
        self.assertEqual(answered["choices"], "1,0,")
        self.assertEqual(answered["text"], state(run, 1)["text"])
        for tick in range(4, 7):
            self.assertEqual(state(run, tick)["scenes"], "/Game")
            self.assertEqual(state(run, tick)["choices"], "1,0,")

    def test_pause_during_a_dialog_choice(self):
        script = self.root / "choice.input"
        script.write_text("timle.input 1 42\n1 - -\n1 - Return\n1 - Down\n1 - Escape\n"
                          "1 - Return\n1 - Return\n1 - Return\n1 - Return\n")
        run = self.play("choice", "--play", script, "--scene", "1:object:746")
        self.assertEqual(state(run, 3)["scenes"], "/Game/Dialog/Choosing")
        self.assertEqual(state(run, 4)["scenes"], "/Game/Dialog/Choosing/Pause")
        resumed = state(run, 5)
        self.assertEqual(resumed["scenes"], "/Game/Dialog/Choosing")
        self.assertEqual(resumed["choices"], "0,0,")
        self.assertEqual(resumed["line"], state(run, 3)["line"])
        self.assertEqual(state(run, 6)["choices"], "2,0,")
        self.assertEqual(state(run, 6)["scenes"], "/Game/Dialog")
        self.assertEqual(state(run, 6)["text"], state(run, 1)["text"])
        continuation = state(run, 7)
        self.assertEqual(continuation["line"], "1")
        self.assertEqual(continuation["speaker"], "narrator")
        self.assertEqual(continuation["text"], text_id("Повествование|Вы решаете оставить мёртвых в покое."))
        self.assertEqual(state(run, 8)["scenes"], "/Game")

    def test_menu_ignores_enter_pressed_on_title(self):
        script = self.root / "held-enter.input"
        script.write_text("timle.input 1 42\n1 - -\n1 Return Space\n1 - -\n1 - Return\n1 - -\n")
        run = self.play("held-enter", "--play", script)
        self.assertEqual(state(run, 2)["scenes"], "/Menu")
        self.assertEqual(state(run, 3)["input"], "1 - -Return")
        self.assertEqual(state(run, 3)["scenes"], "/Menu")
        self.assertEqual(state(run, 4)["scenes"], "/Loading")
        self.assertEqual(state(run, 5)["scenes"], "/Game")

    def test_pause_ignores_keys_pressed_in_the_conversation(self):
        script = self.root / "held.input"
        script.write_text("timle.input 1 42\n1 - -\n1 Down,Return -\n1 Down,Return P\n"
                          "1 Return -\n1 - -\n2 - -\n1 - Return\n1 - -\n")
        run = self.play("held", "--play", script, "--scene", "1:object:746")
        for tick in range(3, 8):
            self.assertEqual(state(run, tick)["scenes"], "/Game/Dialog/Pause")
        self.assertIn("-Down", state(run, 4)["input"])
        self.assertIn("-Return", state(run, 5)["input"])
        self.assertEqual(state(run, 8)["changes"], "-Pause,")
        self.assertEqual(state(run, 9)["scenes"], "/Game/Dialog")

    def test_release_after_resume_keeps_the_selected_answer(self):
        script = self.root / "held-choice.input"
        script.write_text("timle.input 1 42\n1 - -\n1 - Return\n1 - Down\n1 - Escape\n"
                          "1 Down -\n1 Down Return\n1 - -\n1 - Return\n")
        run = self.play("held-choice", "--play", script, "--scene", "1:object:746")
        self.assertEqual(state(run, 5)["scenes"], "/Game/Dialog/Choosing/Pause")
        self.assertEqual(state(run, 6)["scenes"], "/Game/Dialog/Choosing")
        self.assertIn("-Down", state(run, 7)["input"])
        self.assertEqual(state(run, 8)["choices"], "2,0,")

    def test_leave_paused_dialog_for_menu(self):
        script = self.root / "menu.input"
        start = "1 - Return\n8 - -\n42 Right -\n"
        script.write_text("timle.input 1 42\n1 - -\n1 - Return\n" + start +
                          "1 - P\n1 - Down,Return\n" + start)
        run = self.play("menu", "--play", script)
        self.assertEqual(state(run, 54)["scenes"], "/Game/Dialog/Pause")
        menu = state(run, 55)
        self.assertEqual(menu["scenes"], "/Menu")
        self.assertEqual(menu["dialog"], "0")
        fresh = state(run, 106)
        self.assertEqual(fresh["scenes"], "/Game/Dialog")
        self.assertEqual(fresh["changes"], "+Dialog,")
        self.assertEqual(fresh["x"], state(run, 53)["x"])
        self.assertEqual((fresh["dialog"], fresh["line"]), ("1", "0"))

    def test_new_game_asks_the_same_question_after_returning_to_the_menu(self):
        # Put the choice at the first map trigger in both games.
        path = self.copy_texts() / "dialogs.xml"
        dialogs = ET.parse(path)
        dialogs.find("dialog[@level='1'][@id='1']").set("trigger", "7")
        dialogs.find("dialog[@level='1'][@id='7']").set("trigger", "1")
        dialogs.write(path, encoding="utf-8")
        script = self.root / "new-game.input"
        ask = "1 - Return\n8 - -\n42 Right -\n1 - Return\n"
        script.write_text("timle.input 1 42\n1 - -\n1 - Return\n" + ask +
                          "1 - Return\n1 - P\n1 - Down,Return\n" + ask)
        run = self.play("new-game", "--play", script)
        self.assertEqual(state(run, 55)["choices"], "1,0,")
        self.assertEqual(state(run, 56)["scenes"], "/Game/Dialog/Pause")
        self.assertEqual(state(run, 57)["scenes"], "/Menu")
        for tick in (54, 109):
            opening = state(run, tick - 1)
            self.assertEqual(opening["changes"], "+Dialog,")
            self.assertEqual(opening["dialog"], "7")
            question = state(run, tick)
            self.assertEqual(question["scenes"], "/Game/Dialog/Choosing")
            self.assertEqual(question["choices"], "0,0,")
            self.assertEqual(question["question"], text_id("Хотите ли вы обыскать тела?"))

    def assert_soldier_contact(self, frame, damage=None):
        hits = re.findall(r"(?:^|,)5@[^,]+,[^:]+:([^,]+)", frame["hits"])
        self.assertEqual(hits, [] if damage is None else [str(damage)], frame["tick"])

    def test_soldier_teleports_once_per_charge(self):
        # Floor 2692 spans [1599, 1696]. Floor 2604 spans [1312, 1376] above a pit.
        for x, y, contact, landing, next_contact, next_landing, floor in (
            (1660, 1473, 2, 1676, 53, 1599, 2692),
            (1605, 1473, 111, 1676, 247, 1599, 2692),
            (1355, 2225, 3, 1312, 90, 1356, 2604),
        ):
            with self.subTest(x=x):
                strike = contact + 30
                next_strike = next_contact + 30
                last = next_strike + 35
                run = self.play_moves(f"soldier-{x}", f"2:at:{x},{y}", (last - 2, "-"))
                rows = (run / "trace.txt").read_text().splitlines()
                self.assertEqual(len(rows), last)
                expected = x
                for tick, row in enumerate(rows, 1):
                    frame = parse_state(row)
                    touching = contact <= tick <= strike or next_contact <= tick <= next_strike
                    self.assert_soldier_contact(frame, 0 if touching else None)
                    if tick == strike:
                        expected = landing
                    elif tick == next_strike:
                        expected = next_landing
                    self.assertEqual(float(frame["x"]), expected, tick)
                    self.assertEqual(float(frame["y"]), y, tick)
                    self.assertEqual(frame["hp"], "1000", tick)
                    if tick > strike:
                        self.assertEqual(frame["ground"], "1", tick)
                        self.assertIn(str(floor), frame["contacts"].split(","), tick)

    def test_jumping_clear_restarts_the_soldier_attack(self):
        run = self.play_moves("escape", "2:at:1660,1473", (12, "-"), (1, "Up"), (65, "-"))
        frames = [parse_state(row) for row in (run / "trace.txt").read_text().splitlines()]
        self.assertRegex(frames[1]["hits"], r"(?:^|,)5@")
        self.assertLess(float(frames[14]["dy"]), 0)
        self.assertNotRegex(frames[29]["hits"], r"(?:^|,)5@")
        contact = next(i for i in range(30, len(frames))
                       if re.search(r"(?:^|,)5@", frames[i]["hits"]))
        for frame in frames[contact:contact + 31]:
            self.assertRegex(frame["hits"], r"(?:^|,)5@")
        for frame in frames[:contact + 30]:
            self.assertEqual(float(frame["x"]), 1660, frame["tick"])
        for frame in frames:
            self.assertEqual(frame["hp"], "1000", frame["tick"])
        self.assertEqual(float(frames[contact + 30]["x"]), 1676)
        self.assertEqual(float(frames[contact + 30]["y"]), 1473)

    def test_soldier_moves_an_overhanging_hero_inward(self):
        run = self.play_moves("overhang", "2:at:1355,2225", (1, "Up"), (36, "-"),
                              (1, "Right"), (65, "-"))
        frames = [parse_state(row) for row in (run / "trace.txt").read_text().splitlines()]
        self.assertEqual(len(frames), 105)
        edge = float(frames[51]["x"])
        self.assertGreater(edge + 20, 1376)
        for tick, frame in enumerate(frames, 1):
            self.assertEqual(frame["hp"], "1000", tick)
            if 25 <= tick <= 57:
                self.assert_soldier_contact(frame, 0 if 26 <= tick <= 56 else None)
            if tick >= 35:
                self.assertEqual((frame["y"], frame["ground"]), ("2225", "1"), tick)
            if 52 <= tick < 56:
                self.assertEqual(float(frame["x"]), edge, tick)
            elif tick >= 56:
                self.assertEqual(float(frame["x"]), 1312, tick)

    def test_soldier_on_a_short_ledge(self):
        # Approach the 32-pixel ledge on foot and the 48-pixel ledge with a jump.
        for start, moves, contact, floor, y in (
            ("1887,1953", ((23, "Left"),), 20, 2588, 1969),
            ("5654,2497", ((1, "Left,Up"), (33, "Left")), 66, 2909, 2497),
        ):
            with self.subTest(start=start):
                run = self.play_moves(start, "2:at:" + start, *moves, (130, "-"))
                strike = contact + 30
                landing = state(run, strike - 1)["x"]
                with (run / "trace.txt").open() as trace:
                    frames = [parse_state(row) for row in trace]
                self.assertGreater(len(frames), strike + 60)
                for tick, frame in enumerate(frames, 1):
                    damage = 10 if tick == strike else 0
                    self.assert_soldier_contact(frame, damage if tick >= contact else None)
                    self.assertEqual(frame["hp"], "1000" if tick < strike else "990", tick)
                    if tick >= strike:
                        self.assertEqual(frame["x"], landing, tick)
                        self.assertEqual((frame["y"], frame["ground"]), (str(y), "1"), tick)
                        self.assertIn(str(floor), frame["contacts"].split(","), tick)

    def test_the_wider_tower_ledge_has_room_for_a_safe_landing(self):
        run = self.play_moves("tower-ledge", "2:at:2918,673", (1, "Left,Up"), (33, "Left"), (110, "-"))
        self.assert_soldier_contact(state(run, 26), 0)
        self.assertAlmostEqual(float(state(run, 55)["x"]), 2862.18, delta=0.01)
        self.assert_soldier_contact(state(run, 56), 0)
        for tick in (56, 57, 146):
            frame = state(run, tick)
            self.assertEqual((frame["x"], frame["y"], frame["hp"]), ("2832", "657", "1000"))
            self.assertIn("2732", frame["contacts"].split(","))

    def test_blocked_soldier_strike_deals_damage_once(self):
        # Land near the left edge. The returning soldier blocks the right landing.
        run = self.play_moves("blocked", "2:at:1355,2225", (1, "Left,Up"), (14, "Left"),
                              (120, "-"))
        frames = [parse_state(row) for row in (run / "trace.txt").read_text().splitlines()]
        self.assertEqual(len(frames), 137)
        x = float(frames[45]["x"])
        self.assertTrue(1312 <= x < 1328)
        for tick, frame in enumerate(frames, 1):
            self.assertEqual(frame["hp"], "1000" if tick < 77 else "990", tick)
            touching = 3 <= tick <= 8 or tick >= 47
            damage = 10 if tick == 77 else 0
            self.assert_soldier_contact(frame, damage if touching else None)
            if tick >= 47:
                self.assertEqual(float(frame["x"]), x, tick)
                self.assertEqual((frame["y"], frame["ground"]), ("2225", "1"), tick)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path, help="installed developer executable")
    parser.add_argument("--output", type=Path, help="keep each test's runs and logs under DIR",
                        metavar="DIR")
    parser.add_argument("test", nargs="?", help="run one test, for example test_isolated_door")
    args = parser.parse_intermixed_args()
    ReplayTests.client = args.client.resolve(strict=True)
    ReplayTests.output = args.output.resolve() if args.output else None
    unittest.main(argv=[__file__], defaultTest=f"ReplayTests.{args.test}" if args.test else None,
                  verbosity=2)
