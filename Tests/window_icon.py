"""Compare the icon of an installed X11 window with the rider on the title screen."""
import argparse
from pathlib import Path
import subprocess
import time

from PIL import Image


def read_icon(window):
    # Window creation and icon assignment are separate X11 requests.
    deadline = time.monotonic() + 5
    while True:
        # Allow eight bytes per X11 word for 57,600 pixels and two dimensions.
        result = subprocess.run(
            ["xprop", "-id", window, "-len", "500000", "-f", "_NET_WM_ICON",
             "32c", r" = $0+\n", "_NET_WM_ICON"],
            text=True, capture_output=True, check=True, timeout=3,
        )
        _, _, data = result.stdout.partition(" = ")
        if data:
            return [int(value) for value in data.split(",")]
        if time.monotonic() >= deadline:
            raise AssertionError(f"Window {window} has no icon: {result.stdout.strip()}")
        time.sleep(0.05)


def check_icon(game, window):
    width, height, *pixels = read_icon(window)
    if (width, height) != (240, 240) or len(pixels) != width * height:
        raise AssertionError(f"Unexpected icon: {width} x {height}, {len(pixels)} pixels")
    with Image.open(game / "Media/Textures/Menu/Back.png") as title:
        rider = title.crop((1086, 675, 1326, 915)).convert("RGBA")
    for index in range(len(pixels)):
        red, green, blue, alpha = rider.getpixel((index % width, index // width))
        argb = (alpha << 24) | (red << 16) | (green << 8) | blue
        if pixels[index] != argb:
            raise AssertionError(f"Icon pixel at {index % width}, {index // width}: "
                                 f"expected {argb:#010x}, got {pixels[index]:#010x}")
    print(f"Window {window} uses the {width} x {height} title rider.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="Installed game directory")
    parser.add_argument("window", help="X11 window ID")
    args = parser.parse_args()
    check_icon(args.game, args.window)
