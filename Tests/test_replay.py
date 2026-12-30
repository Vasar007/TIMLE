"""Exercise the installed developer client on a display with OpenGL and audio."""

import argparse
import filecmp
from pathlib import Path
import subprocess
import tempfile
import unittest


SCRIPTS = Path(__file__).resolve().parent / "Replays"


def state(directory, tick):
    with (directory / "trace.txt").open() as trace:
        for i, row in enumerate(trace, 1):
            if i == tick:
                fields = row.partition(" input=")[0]
                return dict(field.split("=", 1) for field in fields.split())
    raise AssertionError(f"Missing tick {tick} in {directory}")


class ReplayTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)

    def play(self, name, mode, source, *args, failure=None):
        output = self.root / name
        command = [CLIENT, mode, source, output, *args]
        result = subprocess.run(command, cwd=CLIENT.parent, text=True, capture_output=True,
                                timeout=120)
        if failure is None:
            self.assertEqual(result.returncode, 0, result.stderr)
        else:
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(failure, result.stderr)
        return output

    def test_title_to_dungeon(self):
        args = ("--expect-level", "2", "--capture", "14270")
        script = SCRIPTS / "level-one.input"
        run = self.play("first", "--play", script, *args)
        self.assertEqual([state(run, tick)["scenes"] for tick in range(1, 5)],
                         ["/Title", "/Menu", "/Loading", "/Game"])
        self.assertLess(float(state(run, 110)["dy"]), 0)
        self.assertLess(int(state(run, 348)["hp"]), int(state(run, 347)["hp"]))
        self.assertEqual(state(run, 6822)["retry"], "1")
        self.assertEqual(state(run, 6823)["x"], "5056")
        self.assertEqual(state(run, 13885)["end"], "1")
        self.assertEqual(state(run, 14270)["level"], "2")
        repeat = self.play("second", "--replay", run, *args)
        for file in ("trace.txt", "input.txt", "frame-14270.png"):
            self.assertTrue(filecmp.cmp(run / file, repeat / file, shallow=False), file)

        no_shots = self.root / "no-shots.input"
        no_shots.write_text(script.read_text().replace("\n1 Space -\n", "\n1 - -\n"))
        failed = self.play("failed", "--play", no_shots, *args, failure="requested tick or level")
        self.assertEqual(state(failed, 14270)["scenes"], "/Menu")
        self.assertEqual(state(failed, 14270)["level"], "1")

    def test_first_difference_and_incomplete_tape(self):
        run = self.play("jump", "--play", SCRIPTS / "jump.input")
        self.play("repeat", "--replay", run)
        tape = run / "input.txt"
        rows = tape.read_text().splitlines()
        tape.write_text("\n".join(rows[:2] + ["1 - -"] + rows[3:]) + "\n")
        failed = self.play("missing-enter", "--replay", run, failure="differs at tick 2")
        self.assertTrue((failed / "frame-2.png").is_file())
        diff = (failed / "difference.txt").read_text()
        self.assertIn("scenes=/Title", diff)
        self.assertIn("scenes=/Menu", diff)

        tape.write_text("\n".join(rows[:3]) + "\n")
        trace = run / "trace.txt"
        trace.write_text("\n".join(trace.read_text().splitlines()[:2]) + "\n")
        self.play("truncated", "--replay", run, failure="differs at tick 3")

    def test_isolated_door(self):
        script = SCRIPTS / "door.input"
        scene = ("--scene", "2:object:3987")
        run = self.play("door", "--play", script, *scene)
        self.assertEqual(state(run, 1)["door"], "3987")
        self.assertEqual(state(run, 6)["scenes"], "/Game/Transit")
        self.assertEqual(state(run, 85)["door"], "3988")
        self.play("repeat", "--replay", run)
        self.play("assisted", "--replay", run, "--expect-level", "2",
                  failure="isolated scene cannot prove campaign progress")
        no_door = self.root / "no-door.input"
        no_door.write_text(script.read_text().replace("1 E -", "1 - -"))
        stayed = self.play("stayed", "--play", no_door, *scene)
        self.assertEqual(state(stayed, 85)["door"], "3987")
        self.play("unsafe", "--play", script, "--scene", "2:at:100,100",
                  failure="No safe landing")

    def test_pause_keys_during_a_dialog(self):
        # The dialog consumes both pause keys until #47 is fixed.
        run = self.play("dialog", "--play", SCRIPTS / "both-pause.input")
        self.assertEqual(state(run, 54)["scenes"], "/Game/Dialog")
        self.assertEqual(state(run, 56)["scenes"], "/Game/Dialog")
        self.assertEqual(state(run, 53)["line"], state(run, 56)["line"])
        self.play("repeat", "--replay", run)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path, help="installed developer executable")
    CLIENT = parser.parse_args().client.resolve(strict=True)
    unittest.main(argv=[__file__], verbosity=2)
