"""Shared image and Windows capture checks for the Pinewater Valley sample."""
from argparse import ArgumentParser
from pathlib import Path
import re
import struct
from PIL import Image, ImageChops, ImageStat


class Failed(Exception):
    pass


def require(ok, message):
    if not ok:
        raise Failed(message)


def change(first, second, rect=(0, 0, 1920, 960)):
    delta = ImageChops.difference(first.crop(rect), second.crop(rect))
    return sum(ImageStat.Stat(delta).mean) / 3


def amber(image):
    pixels = image.crop((0, 0, 1920, 960)).resize((480, 240), Image.Resampling.BOX)
    return sum(r > 195 and r - b > 64 and g > b + 23 for r, g, b in struct.iter_unpack("BBB", pixels.tobytes()))


def validate_river(image):
    # Clear foreground water left of the warm, moving sky reflections.
    region = image.crop((285, 804, 652, 952))
    r, g, b = ImageStat.Stat(region).mean
    require(g - r > 12 and b - r > 8 and g > 54, "Water color or coverage outside range")


def validate_frame(image):
    require(image.size == (1920, 1080), "Expected a full HD image")
    data = ImageStat.Stat(image.crop((0, 0, 1920, 956)))
    require(min(data.stddev) > 20 and 30 < sum(data.mean) / 3 < 204, "Missing scene detail or bad exposure")


def validate_cards(plain, tinted):
    added = amber(tinted) - amber(plain)
    require(added > 430 and change(plain, tinted) > .9, "Distant foliage highlight is missing")


def check(directory, log, mode):
    text = log.read_text(encoding="utf-8-sig", errors="replace")
    expected = "128x80 portable" if mode == "portable" else "320x200 resident"
    match = re.search("Pinewater: OpenWater " + expected + r", (\d+) trees", text)
    require(match and int(match[1]) > 1000, "Check water path and forest population")
    count = int(match[1])
    images, totals = {}, {}
    previous = 0
    for name in ("RiverUI", "River", "RiverCards", "Ripple", "Pines", "PinesCards", "Lookout", "LookoutCards"):
        photo = directory / (name + ".png")
        require(photo.is_file(), f"Missing {name} capture")
        with Image.open(photo) as source:
            images[name] = source.convert("RGB")
            validate_frame(images[name])
        row = re.search("Pinewater: " + name + r" meshes (\d+) cards (\d+) switches (\d+) water ([\d.]+)", text)
        require(row, f"Missing {name} telemetry")
        meshes, cards, switches, t = row.groups()
        require(int(meshes) + int(cards) == count and 0 < int(meshes) < int(cards), "Invalid LOD totals")
        if name == "RiverCards":
            require(float(t) == previous, "Water clock advanced while paused")
        else:
            require(float(t) > previous, "Water clock stopped")
        previous = float(t)
        totals[name] = int(cards)
    require(int(switches) > 150 and totals["Lookout"] > totals["River"] > totals["Pines"],
            "No meaningful mesh/card transitions")
    for name in ("River", "Lookout", "Pines"):
        require(totals[name] == totals[name + "Cards"], "Highlight changed LOD selection")
        validate_cards(images[name], images[name + "Cards"])
    validate_river(images["River"])
    require(change(images["RiverUI"], images["River"], (0, 985, 1920, 1080)) > 12, "Missing control bar")
    require(change(images["Ripple"], images["River"], (590, 525, 1510, 940)) > 1, "Water is static")
    print(f"Passed {mode} with {count} trees, {switches} transitions and eight captures")


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("log", type=Path)
    parser.add_argument("mode", choices=("portable", "resident"))
    options = parser.parse_args()
    check(options.directory, options.log, options.mode)
