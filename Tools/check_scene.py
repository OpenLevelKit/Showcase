"""Shared image and Windows capture checks for the Pinewater Valley sample."""
from argparse import ArgumentParser
from math import log
from pathlib import Path
import re
import struct
from PIL import Image, ImageChops, ImageFilter, ImageStat

from card_tint import fog_card_error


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


def validate_fog_cards(plain, tinted, fog, fog_tinted):
    # Fog mixes sky light into the debug colours. Compare the signed colour
    # change at the same trees and grass instead of looking for pure amber.
    box = (0, 396, 1920, 800)
    size = (480, 101)

    def samples(region):
        band = region.resize(size, Image.Resampling.BOX)
        return [r - b for r, _, b in struct.iter_unpack("BBB", band.tobytes())]

    # A bright branch can clip before its 4x4 average reaches white.
    # Reject patches with at least two saturated red or blue pixels.
    region = fog_tinted.crop(box)
    peak = ImageChops.lighter(region.getchannel("R"), region.getchannel("B"))
    hits = peak.point(lambda v: 255 if v == 255 else 0).resize(size, Image.Resampling.BOX)
    clipped = hits.point(lambda v: 255 if v >= 32 else 0).tobytes()
    error = fog_card_error(samples(plain.crop(box)), samples(tinted.crop(box)),
                           samples(fog.crop(box)), samples(region), clipped)
    if error:
        raise Failed(error)


STREAM = (285, 804, 652, 952)


def validate_river(image):
    # Foreground water left of the moving sky reflections. This stream carries
    # dissolved organics, so it cannot be turquoise. Motion proves that it is
    # there, and validate_stream measures its colour.
    r, g, b = ImageStat.Stat(image.crop(STREAM)).mean
    require(b - r < 20 and g - r < 20 and g > 20, "Water is turquoise or missing")


def linear(image, rect):
    table = [v/3294.6 if v <= 10 else ((v/255 + .055)/1.055)**2.4 for v in range(256)]
    return [sum(n*t for n, t in zip(c.histogram(), table)) / (c.width*c.height) for c in image.crop(rect).split()]


def validate_stream(bare, quarter, half, resident):
    # Light and reflection are the same in all three frames and nothing
    # scatters. The differences leave exp(-K z) for each channel, whatever the
    # bed and light. Turquoise water gives blue/red .43 and red/green 2.7.
    a, b, c = (linear(image, STREAM) for image in (bare, quarter, half))
    print("Stream bed light", *([round(v, 4) for v in x] for x in (a, b, c)))
    require(all(x - y > .003 and y - z > .001 for x, y, z in zip(a, b, c)), "Water did not absorb light from the bed")
    red, green, blue = (-log((y - z)/(x - y)) for x, y, z in zip(a, b, c))
    print(f"Stream extinction ratios blue/red {blue/red:.2f}, red/green {red/green:.2f}")
    # The simple mobile water fades the bed evenly and the bed material adds
    # the difference between channels, so its ratio is smaller by design.
    require(min(red, green, blue) > 0 and blue > (2 if resident else 1.4)*max(red, green),
            "Dissolved organics must absorb blue most")
    require(.5 < red/green < 1.8, "Red and green do not match the stream")


def validate_frame(image, *, trails=False, night=False):
    require(image.size == (1920, 1080), "Expected a full HD image")
    data = ImageStat.Stat(image.crop((0, 0, 1920, 956)))
    if night:
        require(3 < sum(data.mean) / 3 < 78 and max(data.stddev) > 5, "Bad night exposure")
        return
    require(30 < sum(data.mean) / 3 < 204, "Bad scene exposure")
    if trails:
        # A green overhead clearing has less blue contrast than the horizons.
        # Where the forks meet, water covers the gravel, which is redder.
        r, g, b = ImageStat.Stat(image.crop((1485, 246, 1605, 354))).mean
        require(min(data.stddev) > 14 and sum(data.stddev) > 60 and r - g < 8,
                "Clearing detail or river inlet missing")
    else:
        require(min(data.stddev) > 20, "Missing scene detail")


def validate_cards(plain, tinted):
    added = amber(tinted) - amber(plain)
    require(added > 430 and change(plain, tinted) > .9, "Distant foliage highlight is missing")


FAR = (610, 350, 1110, 505)
NEAR = (610, 585, 1010, 708)


def mint(image, rect):
    # The unlit line is an independent check of route selection, even on WebGPU.
    return sum(g > 180 and g - r > 54 and b - r > 25 and g > b
               for r, g, b in struct.iter_unpack("BBB", image.crop(rect).tobytes()))


def earth(image, rect):
    r, g, _ = ImageStat.Stat(image.crop(rect)).mean
    return r - g


def validate_trails(before, far, recovered, near, reset):
    require(mint(far, FAR) > 700 and mint(far, NEAR) < 120, "Wrong initial trail preview")
    require(mint(near, NEAR) > 600 and mint(near, FAR) < 120, "No route switch after near walks")
    require(earth(before, FAR) > earth(recovered, FAR) + 4 and change(before, recovered, FAR) > 5,
            "Dirt did not fade on the far fork")
    require(earth(before, NEAR) > earth(recovered, NEAR) + 2, "Missing quieter fork")
    require(abs(earth(reset, FAR) - earth(before, FAR)) < 3 and mint(reset, FAR) < 120,
            "Reset did not reproduce the original wear")


def grass_mask(plain, highlighted):
    # Detect the blue debug overlay, excluding amber pines and UI controls.
    delta = ImageChops.subtract(highlighted, plain)
    blue = delta.getchannel("B")
    contrast = ImageChops.subtract(blue, delta.getchannel("R"))
    mask = ImageChops.darker(blue.point(lambda v: 255 if v > 32 else 0),
                             contrast.point(lambda v: 255 if v > 20 else 0))
    mask.paste(0, (0, 0, 1920, 110))
    mask.paste(0, (0, 960, 1920, 1080))
    require(mask.histogram()[255] > 20000, "Expected a visible swath of grass impostors")
    return mask


MEADOW_PATH = (60, 535, 620, 929)


def validate_grass(images, text):
    stats = {name: tuple(map(int, (tufts, cards, tiles))) for name, tufts, cards, tiles in re.findall(
        r"Grass test (\w+) tufts (\d+) cards (\d+) tiles (\d+)", text)}
    require(stats.keys() == images.keys(), "Missing grass measurements")
    total, cards, tiles = stats["MeadowBlades"]
    require(total > 60000 and cards == 0 and 0 < tiles < total / 10, "Full blade reference missing")
    for name, (near, far, count) in stats.items():
        require(near + far == total and count == tiles, f"Lost grass at {name}")
    require(stats["MeadowCardGrowth"] == stats["MeadowCards"] == (0, total, tiles), "Forced cards missing")
    near, far, _ = stats["Meadow"]
    require(near > 1000 and far > near * 2 and stats["MeadowTint"] == stats["Meadow"],
            "Unexpected adaptive grass counts")
    require(len({stats[name] for name in ("River", "Pines", "Lookout", "Trails", "Meadow")}) >= 4,
            "Grass did not switch between cameras")
    mask = grass_mask(images["Meadow"], images["MeadowTint"])
    error = ImageChops.difference(images["Meadow"], images["MeadowBlades"])
    mae = sum(ImageStat.Stat(error, mask).mean) / 3
    require(mae < 13, "Distant grass differs from the blade reference")
    for before, after in (("Meadow", "MeadowRecovery"), ("MeadowCards", "MeadowCardGrowth")):
        require(change(images[before], images[after], MEADOW_PATH) > 3 and
                earth(images[before], MEADOW_PATH) > earth(images[after], MEADOW_PATH) + 3,
                "Missing recovery in " + before)
    print(f"Grass: {total} clumps on {tiles} tiles, {far} impostors. Highlighted pixel RGB MAE {mae:.2f}/255.")


WEATHER = {
    # Frame, rain in mm/h, hour at the start of the forecast.
    "WeatherDay": (1024, 0, 16.05), "WeatherUI": (1077, 36, 16.05),
    "Weather": (1085, 36, 16.05), "WeatherCards": (1103, 36, 16.05),
    "WeatherShelter": (1134, 36, 16.05), "WeatherSunset": (1190, 0, 18.15),
    "WeatherNight": (1250, 0, 0), "WeatherReturn": (1300, 0, 16.05),
    "WeatherFront": (1350, 36, 16.05),
    "WeatherFog": (1403, 0, 16.05), "WeatherFogCards": (1421, 0, 16.05),
    "WeatherDeckFog": (1457, 0, 16.05),
    "WeatherDeck": (1512, 0, 16.05), "WeatherCleared": (1565, 0, 16.05),
    "WeatherClearedCards": (1583, 0, 16.05),
    "WeatherBroken": (1645, 0, 17), "WeatherBrokenSun": (1695, 0, 17), "WeatherBrokenShade": (1745, 0, 17),
    "WeatherBrokenDeck": (1795, 0, 16.05), "WeatherBrokenCleared": (1855, 0, 16.05),
}


def validate_weather(day, storm, shelter, sunset, night):
    visible = (120, 116, 1800, 930)
    sky = (480, 116, 1440, 348)
    require(change(day, storm, visible) > 14, "Storm did not darken the valley")
    require(change(day, sunset, sky) > 8, "Sunset did not change the sky")
    # Low sunlight is warm on the trees while the high sky stays blue.
    def warmth(image):
        r, _, b = ImageStat.Stat(image.crop((170, 450, 1750, 670)).convert("RGB")).mean
        return r/b
    print(f"Forest red/blue by day {warmth(day):.2f}, at sunset {warmth(sunset):.2f}")
    require(warmth(sunset) > 1.08*warmth(day), "Sunset did not warm the forest")
    require(change(day, night, visible) > 40, "Night sky unchanged")
    require(ImageStat.Stat(day.crop(visible).convert("L")).mean[0] >
            2 * ImageStat.Stat(night.crop(visible).convert("L")).mean[0], "Night stayed too bright")
    # On a stationary camera, streaks are the bright thin details that vanish
    # under cover. Exclude the animated water, control bars and nearby grass.
    delta = ImageChops.subtract(storm.crop(sky), shelter.crop(sky)).convert("L")
    require(sum(delta.histogram()[12:]) > 250, "Shelter did not remove the foreground rain")


def validate_fog(day, fog, combined, deck, cleared):
    # Ignore UI, moving water and the very nearest grass. The forest should
    # lose distance contrast while the riverbank stays recognisable.
    forest = (170, 450, 1750, 670)
    sky = (480, 118, 1440, 350)
    require(change(day, fog, forest) > 10, "No mist over the river")
    require(change(deck, combined, forest) > 10, "Lost fog under the marine layer")
    require(change(day, deck, sky) > 9, "No marine layer")
    require(change(day, cleared, forest) < 10, "River stayed foggy")
    def contrast_ratio(image, region):
        clear = ImageStat.Stat(day.crop(region).convert("L")).stddev[0]
        require(clear > 13, "Missing clear reference contrast")
        return ImageStat.Stat(image.crop(region).convert("L")).stddev[0] / clear

    # A uniform veil can hide the forest while also losing the nearby rocks.
    require(contrast_ratio(fog, (210, 755, 1680, 950)) > .65, "Lost river foreground")
    require(contrast_ratio(fog, (190, 465, 1400, 650)) < .6, "Fog missed the far bank")

    # Direct shadows on the near ferns soften under an opaque deck.
    # Require diffuse detail to survive and the sun to come back.
    ferns = (1360, 768, 1840, 910)
    require(.25 < contrast_ratio(deck, ferns) < .85, "Check overcast light on the bank")
    require(.85 < contrast_ratio(cleared, ferns) < 1.15, "Daylight did not return on the bank")


def validate_light(images, text, resident):
    rows = re.findall(r"River light (\w+) fog ([01]) transmission ([\d.]+) caustics ([\d.]+) sunVisible ([01])", text)
    require([r[0] for r in rows] == list(WEATHER), "Missing river light readings")
    for name, flag, _, _, visible in rows:
        require(bool(int(visible)) == (resident or "Deck" not in name), "Incorrect directional light state")
        require(int(flag) == int(name in ("WeatherFog", "WeatherFogCards", "WeatherDeckFog")), "Incorrect fog state")
    light = {name: (float(t), float(c)) for name, _, t, c, _ in rows}
    base = light["WeatherDay"][1]
    for name, (through, strength) in light.items():
        if "Deck" in name or name == "WeatherNight":
            require(through < 1.e-5, "Unattenuated sun below deck or at night")
            if resident:
                require(strength < .001, "Caustics remained without direct light")
        elif name.startswith("WeatherFog"):
            require(abs(through - .5) < .002, "Expected half the beam through riverbank fog")
            if resident:
                require(base > .1 and abs(strength-base*through) < .002, "Caustics did not follow the beam")
        elif name == "WeatherBroken":
            require(0 <= through <= 1 and (not resident or abs(strength-base*through) < .02), "Caustics missed the gap")
        elif name == "WeatherBrokenShade":
            require(through < .03 and (not resident or strength < .02*base+.016), "River should be in cloud shade")
        elif name == "WeatherBrokenSun":
            require(through > .97 and (not resident or abs(strength-base) < .03), "River should be in a gap")
        else:
            require(through == 1, "Unexpected liquid obstruction")
    if resident:
        require(abs(light["WeatherCleared"][1]-base) < .002, "Caustics did not recover")
    validate_fog(*(images[k] for k in ("WeatherDay", "WeatherFog", "WeatherDeckFog",
                                       "WeatherDeck", "WeatherCleared")))
    # The same bank with the same sun, once under a gap and once under cloud.
    bank = (285, 755, 1680, 950)
    level = {k: ImageStat.Stat(images["WeatherBroken" + k].crop(bank).convert("L")).mean[0]
             for k in ("Sun", "Shade", "Cleared")}
    print("Riverbank luma under broken cloud", {k: round(v, 1) for k, v in level.items()})
    # Gaps and shafts have edges. An overcast sky only has broad gradients.
    def edges(name):
        sky = images[name].convert("L").crop((0, 16, 1200, 330)).resize((240, 63), Image.Resampling.BOX)
        detail = ImageChops.difference(sky, sky.filter(ImageFilter.GaussianBlur(10)))
        return ImageStat.Stat(detail.crop((15, 8, 225, 55))).rms[0]

    shafts, deck, day = (edges(k) for k in ("WeatherBroken", "WeatherBrokenDeck", "WeatherDay"))
    print(f"Sky edges with shafts {shafts:.2f}, under the deck {deck:.2f}, by day {day:.2f}")
    # Clear air gives small clouds sharp edges too, so tell the skies apart directly.
    require(shafts > 2*deck and shafts > 4, "No shafts or gaps over the river")
    require(change(images["WeatherDay"], images["WeatherBroken"], (0, 16, 1200, 330)) > 15, "Broken cloud looks like the clear sky")
    # Unreal skips the clouds until their shaders have compiled.
    red, _, blue = images["WeatherBroken"].crop((0, 16, 1200, 330)).split()
    count = ImageChops.subtract(blue, red).histogram()
    clear = sum(count[41:])/sum(count)
    print(f"Blue sky before the first gap {clear:.2f}")
    require(clear < .3, "The broken deck is missing. Shaders may have been compiling, so capture again")
    require(level["Sun"] > 1.12*level["Shade"], "Cloud shadow missing on the bank")
    require(change(images["WeatherDay"], images["WeatherBrokenCleared"]) < 12, "Day did not return after broken cloud")
    print("Direct transmission at the water", light["WeatherFog"][0], "with fog")


def validate_exposure(text, resident):
    # The gray card reads the rendered light. The camera uses an estimate.
    rows = re.findall(r"Exposure (\w+) earth ([01]) lux ([\d.]+) card (-?[\d.]+) bias (-?[\d.]+)", text)
    require([r[0] for r in rows] == list(WEATHER), "Missing exposure readings")
    if not resident:
        require(all(r[1:] == ("0", "0.0000", "-1.0000", "0.0000") for r in rows), "Portable exposure changed")
        return
    bias = {r[0]: float(r[4]) for r in rows}
    error = {name: log(float(card)/float(lux), 2) for name, _, lux, card, _ in rows}
    # Under a broken deck the card is in sun or shade and the camera keeps the mean.
    steady = {k: v for k, v in error.items() if k not in ("WeatherBroken", "WeatherBrokenSun", "WeatherBrokenShade")}
    print("Light estimate error in stops", {k: round(v, 2) for k, v in steady.items()})
    require(all(abs(v) < .35 for v in steady.values()), "Rendered light does not match the camera estimate")
    require(bias["WeatherBroken"] == bias["WeatherBrokenSun"] == bias["WeatherBrokenShade"], "Exposure hid a cloud shadow")
    for name in ("WeatherReturn", "WeatherCleared", "WeatherBrokenCleared"):
        require(abs(bias[name]-bias["WeatherDay"]) < .001, "Exposure did not return")


def validate_ground(images):
    # A smooth hill 150 m away. Relief or moss finer than a ground cell shows
    # there as vertical streaks. Real slopes and branches are broader or outside.
    hill = images["Meadow"].crop((985, 190, 1400, 310))
    def streaks(picture):
        wide, high = picture.size
        rows = high // 24
        values = list(picture.convert("F").resize((wide, rows), Image.Resampling.BOX).getdata())
        error = []
        for y in range(rows):
            row = values[y*wide:(y+1)*wide]
            error += [(sum(row[x-3:x+4])/7 - sum(row[x-30:x+31])/61)**2 for x in range(30, wide-30)]
        return (sum(error)/len(error))**.5
    r, g, _ = hill.split()
    colour, light = streaks(ImageChops.subtract(r, g, 1, 128)), streaks(hill.convert("L"))
    print(f"Hill streaks: colour {colour:.2f}, light {light:.2f}")
    require(colour < 1.1 and light < 1.3, "Streaks on the hills")


def validate_catchment(images, text):
    readings = re.findall(r"Sky test (\w+) rate ([\d.]+) caught ([\d.]+) remainder ([\d.]+) outdoor ([01]) hour ([\d.]+) clock ([\d.]+)", text)
    require([row[0] for row in readings] == list(WEATHER), "Missing weather measurements")
    for name, rate, caught, remainder, outside, hour, clock in readings:
        frame, expected_rate, start = WEATHER[name]
        require(float(rate) == expected_rate and int(outside) == (name != "WeatherShelter"), "Wrong rain at " + name)
        # Rain spans 1025..1134 at 0x and 1301..1350 at 32x. Read the previous
        # step. The 48 x 30 m catchment stays outdoors even under camera shelter.
        wet_seconds = (min(110, max(0, frame - 1025)) + min(50, max(0, frame - 1301))) / 30
        if name == "WeatherFront":
            require(abs(float(clock) - (950 + 49*32/30)) < 1.1, "Accelerated storm clock did not advance")
        expected = wet_seconds * 36 / 3600 * 1440
        require(abs(float(caught) + float(remainder)*1440 - expected) < .001 and
                0 <= float(remainder) < .003815, "Rain volume mismatch at " + name)
        require(abs((float(hour) - start + 12) % 24 - 12) < .03, "Solar clock mismatch at " + name)
    validate_weather(*(images[k] for k in ("WeatherDay", "Weather", "WeatherShelter", "WeatherSunset", "WeatherNight")))
    require(change(images["WeatherDay"], images["WeatherReturn"]) < 12, "Day did not return")
    print(f"Storm: {expected:.2f} litres of rain across the catchment including pending depth.")


def check(directory, log, mode):
    text = log.read_text(encoding="utf-8-sig", errors="replace")
    require(not re.search(r"Log\w+: (?:Error|Fatal):|Failed to compile Material|Ensure condition failed", text),
            "Check the private game log")
    expected = "128x80 portable" if mode == "portable" else "320x200 resident"
    match = re.search("Pinewater: OpenWater " + expected + r", (\d+) trees", text)
    require(match and int(match[1]) > 1000, "Check water path and forest population")
    count = int(match[1])
    images, totals = {}, {}
    previous = 0
    for name in ("RiverUI", "River", "RiverCards", "Ripple", "Pines", "PinesCards", "Lookout", "LookoutCards",
                 "TrailsUI", "Trails", "TrailsCards", "TrailFar", "TrailRegrown", "TrailWalk", "TrailNear", "TrailReset",
                 "MeadowUI", "Meadow", "MeadowTint", "MeadowBlades", "MeadowCards", "MeadowCardGrowth",
                 "MeadowRecovery", *WEATHER, "StreamBare", "StreamQuarter", "StreamHalf"):
        photo = directory / (name + ".png")
        require(photo.is_file(), f"Missing {name} capture")
        with Image.open(photo) as source:
            images[name] = source.convert("RGB")
            validate_frame(images[name], trails=name.startswith("Trail"), night=name == "WeatherNight")
        row = re.search("Pinewater: " + name + r" meshes (\d+) cards (\d+) switches (\d+) water ([\d.]+)", text)
        require(row, f"Missing {name} telemetry")
        meshes, cards, switches, t = row.groups()
        require(int(meshes) + int(cards) == count and 0 < int(meshes) < int(cards), "Invalid LOD totals")
        if name in ("RiverCards", "StreamQuarter", "StreamHalf"):
            require(float(t) == previous, "Water clock advanced while paused")
        else:
            require(float(t) > previous, "Water clock stopped")
        previous = float(t)
        totals[name] = int(cards)
    require(int(switches) > 150 and totals["Lookout"] > totals["River"] > totals["Pines"],
            "No meaningful mesh/card transitions")
    for name in ("River", "Lookout", "Pines", "Trails", "Weather", "WeatherCleared"):
        require(totals[name] == totals[name + "Cards"], "Highlight changed LOD selection")
        validate_cards(images[name], images[name + "Cards"])
    require(totals["WeatherFog"] == totals["WeatherFogCards"] == totals["WeatherCleared"] == totals["Weather"],
            "Fog changed LOD selection")
    validate_fog_cards(images["WeatherCleared"], images["WeatherClearedCards"],
                       images["WeatherFog"], images["WeatherFogCards"])
    validate_river(images["River"])
    validate_stream(images["StreamBare"], images["StreamQuarter"], images["StreamHalf"], mode == "resident")
    require(change(images["RiverUI"], images["River"], (0, 985, 1920, 1080)) > 12, "Missing control bar")
    require(change(images["Ripple"], images["River"], (590, 525, 1510, 940)) > 1, "Water is static")
    validate_trails(*(images[n] for n in ("Trails", "TrailFar", "TrailRegrown", "TrailNear", "TrailReset")))
    telemetry = {}
    for name, far, near, route, party in re.findall(
            r"Trail test (\w+) far ([\d.]+) near ([\d.]+) selected (-?\d+) party (\d+)", text):
        telemetry[name] = (float(far), float(near), int(route), int(party))
    validate_grass(images, text)
    validate_catchment(images, text)
    validate_light(images, text, mode == "resident")
    validate_exposure(text, mode == "resident")
    validate_ground(images)
    require(set(images).intersection(telemetry) == {key for key in images if key.startswith(("Trail", "Meadow"))},
            "Missing trail measurements")
    require(telemetry["Trails"] == telemetry["TrailReset"] and telemetry["TrailFar"][2] == 0 and
            max(telemetry["TrailRegrown"][:2]) < .5 and telemetry["TrailWalk"][3] == 8 and
            telemetry["TrailNear"][1] > 6 and telemetry["TrailNear"][2:] == (1, 0), "Trail replay regression")
    require(4 < telemetry["MeadowRecovery"][0] < 5 and telemetry["MeadowCardGrowth"][0] < .5,
            "Unexpected automatic or instant recovery")
    print(f"Passed {mode} with {count} trees, {switches} transitions and {len(images)} captures")


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("log", type=Path)
    parser.add_argument("mode", choices=("portable", "resident"))
    options = parser.parse_args()
    check(options.directory, options.log, options.mode)
