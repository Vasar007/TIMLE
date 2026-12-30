"""Exercise the TMX layer and tile sheet rules used by level::load_from_file."""

from pathlib import Path
import struct
import unittest
import xml.etree.ElementTree as ET


LEVELS = Path(__file__).resolve().parents[1] / "TIMLE" / "Levels"


def dimensions(element, prefix=""):
    width = int(element.attrib[prefix + "width"])
    height = int(element.attrib[prefix + "height"])
    if width <= 0 or height <= 0:
        raise ValueError(f"{element.tag} dimensions must be positive")
    return width, height


def validate_map(root, directory):
    if root.tag != "map" or len(root.findall("tileset")) != 1:
        raise ValueError("The game needs a map with one embedded tile sheet")
    width, height = dimensions(root)
    tile_width, tile_height = dimensions(root, "tile")
    tileset = root.find("tileset")
    first = int(tileset.attrib["firstgid"])
    image = tileset.find("image")
    if image is None or first <= 0:
        raise ValueError("The tile sheet needs an image and a positive firstgid")

    with (directory / image.attrib["source"]).open("rb") as png:
        header = png.read(24)
    if len(header) != 24 or header[:16] != b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR":
        raise ValueError("Missing or invalid PNG header")
    pixels_x, pixels_y = struct.unpack(">II", header[16:])
    if (pixels_x, pixels_y) != dimensions(image):
        raise ValueError("The PNG dimensions differ from the map")
    count = (pixels_x // tile_width) * (pixels_y // tile_height)

    layers = root.findall("layer")
    if not layers or not count:
        raise ValueError("The map needs layers and at least one tile in the sheet")
    for layer in layers:
        name = layer.get("name", "unnamed")
        data = layer.find("data")
        if dimensions(layer) != (width, height) or data is None or len(data) != width * height:
            raise ValueError(f"{name}: expected {width} x {height} tiles")
        for index, tile in enumerate(data):
            gid = int(tile.get("gid", "0"))
            if tile.tag != "tile" or (gid and not first <= gid < first + count):
                raise ValueError(f"{name}: invalid tile at ({index % width}, {index // width}), gid={gid}")


class CampaignMaps(unittest.TestCase):
    def test_campaign_layers_fit_their_tile_sheet(self):
        for name in ("Level1.tmx", "Level2.tmx"):
            with self.subTest(map=name):
                validate_map(ET.parse(LEVELS / name).getroot(), LEVELS)

    def test_damaged_layers_are_rejected(self):
        root = ET.parse(LEVELS / "Level1.tmx").getroot()
        data = root.find("layer/data")
        tileset = root.find("tileset")
        invalid = int(tileset.attrib["firstgid"]) + int(tileset.attrib["tilecount"])
        data[0].set("gid", str(invalid))
        with self.assertRaisesRegex(ValueError, "invalid tile"):
            validate_map(root, LEVELS)
        data.remove(data[0])
        with self.assertRaisesRegex(ValueError, "expected .* tiles"):
            validate_map(root, LEVELS)


if __name__ == "__main__":
    unittest.main()
