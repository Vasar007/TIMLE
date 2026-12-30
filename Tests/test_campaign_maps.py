"""
Test that map layers fit the grid and the tile sheet.
"""

from pathlib import Path
import struct
import unittest
import xml.etree.ElementTree as ET


LEVELS = Path(__file__).resolve().parents[1] / "TIMLE" / "Levels"


def positive(element, name):
    text = element.get(name, "")
    if not text.isascii() or not text.isdecimal() or int(text) < 1:
        raise ValueError(f"{element.tag}: expected positive {name}, got {text!r}")
    return int(text)


def dimensions(element, prefix=""):
    return positive(element, prefix + "width"), positive(element, prefix + "height")


def sheet_size(image, directory):
    name = image.attrib["source"]
    if not name or "/" in name or "\\" in name or ":" in name or name in (".", ".."):
        raise ValueError(f"Expected a local tile sheet filename, got {name!r}")
    with (directory / name).open("rb") as png:
        header = png.read(24)
        if len(header) != 24 or header[:16] != b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR":
            raise ValueError(f"{name}: missing or invalid PNG header")
        png.seek(-12, 2)
        if png.read(12) != b"\x00\x00\x00\x00IEND\xaeB\x60\x82":
            raise ValueError(f"{name}: missing PNG end marker")
    size = struct.unpack(">II", header[16:])
    expected = dimensions(image)
    if size != expected:
        raise ValueError(f"{name}: expected PNG dimensions {expected}, found {size}")
    return size


def validate_layer(layer, grid, first, count):
    tile_ids = range(first, first + count)
    name = layer.get("name", "unnamed")
    size = dimensions(layer)
    if size != grid:
        raise ValueError(f"{name}: expected layer dimensions {grid}, found {size}")
    data = layer.find("data")
    if data is None or "encoding" in data.attrib:
        raise ValueError(f"{name}: expected XML tile data")
    width, height = grid
    if len(data) != width * height:
        raise ValueError(f"{name}: expected {width * height} tiles, found {len(data)}")
    for index, tile in enumerate(data):
        gid = tile.get("gid", "0")
        if (tile.tag != "tile" or not gid.isascii() or not gid.isdecimal()
                or (int(gid) != 0 and int(gid) not in tile_ids)):
            position = (index % width, index // width)
            raise ValueError(f"{name}: invalid tile at {position}, gid={gid!r}")


def validate_map(root, directory):
    if root.tag != "map" or len(root.findall("tileset")) != 1:
        raise ValueError("The game needs a map with one embedded tile sheet")
    grid = dimensions(root)
    tile_width, tile_height = dimensions(root, "tile")
    tileset = root.find("tileset")
    first = positive(tileset, "firstgid")
    image = tileset.find("image")
    if image is None:
        raise ValueError("The tile sheet needs an image")
    pixels_x, pixels_y = sheet_size(image, directory)
    count = (pixels_x // tile_width) * (pixels_y // tile_height)
    layers = root.findall("layer")
    if not layers or not count:
        raise ValueError("The map needs layers and at least one tile in the sheet")
    for layer in layers:
        validate_layer(layer, grid, first, count)
    validate_rotations(root)


def validate_rotations(root):
    for obj in root.findall("./objectgroup/object[@rotation]"):
        angle = float(obj.attrib["rotation"])
        if angle and (obj.get("name") != "solid" or abs(angle) != 180):
            raise ValueError(f"Object {obj.get('id')} has unsupported rotation {angle}")


def bounds(obj):
    x, y = (int(float(obj.get(axis))) for axis in ("x", "y"))
    w, h = dimensions(obj)
    if abs(float(obj.get("rotation", "0"))) == 180:
        x, y = x - w, y - h
    return x, y, x + w, y + h


class CampaignMaps(unittest.TestCase):
    def test_map_layers_fit_their_tile_sheet(self):
        maps = sorted(LEVELS.glob("*.tmx"))
        for required in ("Level1.tmx", "Level2.tmx", "Level3.tmx"):
            self.assertIn(LEVELS / required, maps)
        for path in maps:
            with self.subTest(map=path.name):
                validate_map(ET.parse(path).getroot(), LEVELS)

    def test_each_guard_has_local_patrol_borders(self):
        def rectangle(obj):
            return tuple(float(obj.attrib[key]) for key in ("x", "y", "width", "height"))

        for level in (1, 2, 3):
            root = ET.parse(LEVELS / f"Level{level}.tmx").getroot()
            objects = root.findall("./objectgroup/object")
            borders = [obj for obj in objects if obj.get("name") == "enemyBorder"]
            for actor in objects:
                name = actor.get("name", "")
                if not name.startswith("enemy") or name == "enemyBorder":
                    continue
                with self.subTest(level=level, actor=actor.get("id")):
                    limits = [rectangle(obj) for obj in borders if obj.get("type") == actor.get("type")]
                    x, y, width, height = rectangle(actor)
                    center = x + width / 2
                    # Some actors start just above the floor or straddle it by a fraction of a pixel.
                    floors = [(left, top, size) for left, top, size, _ in limits
                              if left <= center < left + size and abs(top - y - height) <= 4]
                    self.assertTrue(floors, "No patrol floor under the actor")
                    if name == "enemyMinotaurMage":
                        continue  # Stationary mages only need a floor.
                    left, top, size = floors[0]
                    sides = [a for a, b, w, h in limits if b < top and b + h > top - height
                             and a + w >= left and a <= left + size]
                    self.assertTrue(any(a < center for a in sides), "Missing left patrol border")
                    self.assertTrue(any(a > center for a in sides), "Missing right patrol border")

    def test_castle_door_pairs_and_checkpoints_have_clear_landings(self):
        objects = ET.parse(LEVELS / "Level2.tmx").findall("./objectgroup/object")

        doors = {obj.get("id"): obj for obj in objects if obj.get("name") == "door"}
        self.assertEqual({key for key, obj in doors.items() if obj.get("type") == "3"},
                         {"3991", "3993"})
        self.assertEqual({key for key, obj in doors.items() if obj.get("type") == "4"},
                         {"3992", "3994"})
        checkpoints = [obj for obj in objects if obj.get("name") == "checkpoint"]
        self.assertTrue(checkpoints)
        for obj in [doors["3993"], doors["3994"], *checkpoints]:
            with self.subTest(landing=obj.get("id")):
                x, y, _, feet = bounds(obj)
                floor = False
                for other in objects:
                    name = other.get("name", "")
                    if other is obj or not name.startswith(("solid", "death", "gate", "enemy", "door")):
                        continue
                    left, top, right, bottom = bounds(other)
                    if name == "solid" and top == feet and left <= x + 10 < right:
                        floor = True
                    if name == "door" and obj.get("name") == "checkpoint":
                        continue
                    if x < right and x + 20 > left and y < bottom and feet > top:
                        self.fail(f"Landing overlaps {name} {other.get('id')}")
                self.assertTrue(floor, "No floor at the landing")

    def test_throne_checkpoints_and_fights_have_clear_floors(self):
        objects = ET.parse(LEVELS / "Level3.tmx").findall("./objectgroup/object")
        by_id = {int(obj.get("id")): obj for obj in objects}
        self.assertEqual(len(objects), len(by_id))
        doors = [obj for obj in objects if obj.get("name") == "door"]
        for pair in ((5334, 5335), (5336, 5337), (6283, 6284)):
            kind = by_id[pair[0]].get("type")
            self.assertEqual({int(d.get("id")) for d in doors if d.get("type") == kind}, set(pair))

        solids = [bounds(obj) for obj in objects if obj.get("name") == "solid"]
        lever = next(obj for obj in objects if obj.get("name") == "lever")
        x, feet = int(lever.get("x")), int(lever.get("y"))
        self.assertTrue(any(l <= x and r >= x + 16 and t == feet for l, t, r, _ in solids))
        self.assertLess(x, int(by_id[5335].get("x")))
        seals = {obj.get("type"): bounds(obj) for obj in objects if obj.get("name") == "seal"}
        for gate in ("rune", "throne", "west"):
            left, top, right, bottom = seals[gate]
            self.assertTrue(any(l <= left and r >= right and b == top for l, _, r, b in solids))
            self.assertTrue(any(l <= left and r >= right and t == bottom for l, t, r, _ in solids))
        left, top, right, _ = seals["shaft"]
        self.assertTrue(any(r == left and t == top for _, t, r, _ in solids))
        self.assertTrue(any(l == right and t == top for l, t, _, _ in solids))

        for actor, name in ((6357, "enemyDarkArcher"), (6361, "king")):
            boss = by_id[actor]
            self.assertEqual(boss.get("name"), name)
            x, _, right, feet = bounds(boss)
            patrol = [bounds(obj) for obj in objects if obj.get("name") == "enemyBorder"
                      and obj.get("type") == boss.get("type")]
            self.assertTrue(any(l <= x and t == feet and r >= right for l, t, r, _ in patrol))
            self.assertTrue(any(r <= x and t < feet <= b for _, t, r, b in patrol))
            self.assertTrue(any(l >= right and t < feet <= b for l, t, _, b in patrol))
            if name == "king":
                wall = min(l for l, t, _, b in patrol if l >= right and t < feet <= b)
                self.assertGreater(wall, seals["throne"][0] - 20)
                self.assertTrue(any(l <= x and t == feet and r >= wall for l, t, r, _ in patrol))

        saves = [obj for obj in objects if obj.get("name") in ("checkpoint", "kingCheckpoint")]
        self.assertTrue(any(obj.get("name") == "kingCheckpoint" for obj in saves))
        self.assertTrue(any(obj.get("type") == "fork" for obj in saves))
        self.assertTrue(any(obj.get("type") == "keep" for obj in saves))
        for save in saves:
            with self.subTest(checkpoint=save.get("id")):
                x, _, _, feet = bounds(save)
                self.assertTrue(any(l <= x and r >= x + 20 and t == feet for l, t, r, _ in solids))
                for other in objects:
                    name = other.get("name", "")
                    if not name.startswith(("solid", "death", "seal", "enemy", "dialogMessage", "rock", "king")):
                        continue
                    if other is save:
                        continue
                    left, top, right, bottom = bounds(other)
                    if x < right and x + 20 > left and feet - 30 < bottom and feet > top:
                        self.fail(f"Retry overlaps {name} {other.get('id')}")

        end = next(obj for obj in objects if obj.get("name") == "end")
        left, top, right, feet = bounds(end)
        self.assertTrue(any(l <= left and t == feet and r >= right for l, t, r, _ in solids))
        self.assertTrue(any(l == right and t <= top and b >= feet for l, t, _, b in solids))
        for x in range(12960, left):
            self.assertTrue(any(l <= x < r and feet <= y <= 1520 for l, y, r, _ in solids),
                            f"Uncovered terrace at x={x}")

    def test_moving_platforms_have_a_stop_in_both_directions(self):
        for path in sorted(LEVELS.glob("*.tmx")):
            root = ET.parse(path).getroot()
            platforms = root.findall("./objectgroup/object[@name='movingPlatform']")
            borders = root.findall("./objectgroup/object[@name='platformBorder']")
            if path.name == "Level2.tmx":
                self.assertTrue(platforms)
            for platform in platforms:
                with self.subTest(map=path.name, platform=platform.get("id")):
                    x = int(float(platform.attrib["x"]))
                    y = int(float(platform.attrib["y"]))
                    width, height = dimensions(platform)
                    stops = []
                    for border in borders:
                        if border.attrib["type"] != platform.attrib["type"]:
                            continue
                        top = int(float(border.attrib["y"]))
                        if top < y + height and y < top + positive(border, "height"):
                            stops.append((int(float(border.attrib["x"])), positive(border, "width")))
                    self.assertEqual(len(stops), 2, "expected two side stops")
                    self.assertTrue(any(left + w <= x for left, w in stops), "missing left stop")
                    self.assertTrue(any(left >= x + width for left, _ in stops), "missing right stop")

    @staticmethod
    def small_map():
        return ET.fromstring("""
            <map width="2" height="1" tilewidth="16" tileheight="16">
              <tileset firstgid="1">
                <image source="tileset.png" width="1360" height="1424"/>
              </tileset>
              <layer width="2" height="1">
                <data><tile gid="1"/><tile gid="7565"/></data>
              </layer>
            </map>""")

    def test_last_tile_of_the_campaign_sheet(self):
        root = self.small_map()
        validate_map(root, LEVELS)
        root.find("layer/data")[1].set("gid", "7566")
        with self.assertRaisesRegex(ValueError, "invalid tile"):
            validate_map(root, LEVELS)

    def test_only_solid_rectangles_can_make_a_half_turn(self):
        root = self.small_map()
        group = ET.SubElement(root, "objectgroup")
        obj = ET.SubElement(group, "object", name="solid", id="1", rotation="180")
        validate_map(root, LEVELS)
        for name, angle in (("solid", "90"), ("death", "180")):
            obj.set("name", name)
            obj.set("rotation", angle)
            with self.assertRaisesRegex(ValueError, "unsupported rotation"):
                validate_map(root, LEVELS)

    def test_damaged_layers_are_rejected(self):
        layer = ET.fromstring("""
            <layer width="2" height="1">
              <data><tile/><tile gid="12"/></data>
            </layer>""")
        grid = (2, 1)
        first, count = 1, 12
        validate_layer(layer, grid, first, count)
        data = layer.find("data")
        for invalid in ("13", "1_2"):
            data[1].set("gid", invalid)
            with self.assertRaisesRegex(ValueError, "invalid tile"):
                validate_layer(layer, grid, first, count)
        data.remove(data[1])
        with self.assertRaisesRegex(ValueError, "expected 2 tiles, found 1"):
            validate_layer(layer, grid, first, count)

    def test_sheet_must_ship_with_the_map(self):
        image = ET.fromstring(
            '<image source="../../TIMLE/Levels/tileset.png" width="1360" height="1424"/>'
        )
        with self.assertRaisesRegex(ValueError, "local tile sheet"):
            sheet_size(image, LEVELS)


if __name__ == "__main__":
    unittest.main()
