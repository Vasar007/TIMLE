"""Compare the icon of an installed X11 window with the rider on the title screen."""
from pathlib import Path
import subprocess
import sys
import time

from PIL import Image


def read_icon(window):
    # Window creation and icon assignment are separate X11 requests.
    deadline = time.monotonic() + 5
    while True:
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


def check_icon(window):
    width, height, *pixels = read_icon(window)
    if (width, height) != (240, 240) or len(pixels) != width * height:
        raise AssertionError(f"Unexpected icon: {width} x {height}, {len(pixels)} pixels")
    with Image.open(Path("Media/Textures/Menu/Back.png")) as title:
        rider = title.crop((1086, 675, 1326, 915)).convert("RGBA")
    for index in range(len(pixels)):
        red, green, blue, alpha = rider.getpixel((index % width, index // width))
        argb = (alpha << 24) | (red << 16) | (green << 8) | blue
        if pixels[index] != argb:
            raise AssertionError(f"Wrong icon pixel at {index % width}, {index // width}")
    print(f"Window {window} uses the {width} x {height} title rider.")


if __name__ == "__main__":
    check_icon(sys.argv[1])
