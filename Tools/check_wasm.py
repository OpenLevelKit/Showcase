"""Check Pinewater gameplay, renderer selection and serving integrity in a WebGPU browser."""
import argparse
from collections import deque
from contextlib import contextmanager
from pathlib import Path
import re
import runpy
import subprocess
import sys
from threading import Thread
import time
from urllib.parse import urlencode, urlsplit

from check_scene import (FAR, MEADOW_PATH, NEAR, Failed, change, earth, grass_mask, mint, require,
                         validate_cards, validate_fog, validate_fog_cards, validate_frame, validate_river, validate_trails, validate_weather)


@contextmanager
def address(args):
    if args.url:
        url = urlsplit(args.url)
        require((url.scheme == "https" or (url.scheme == "http" and url.hostname == "127.0.0.1"))
                and url.hostname and not (url.username or url.password or url.query or url.fragment)
                and url.path.endswith("/"), "Expected an HTTPS or loopback folder URL")
        yield args.url
        return
    require(args.engine and (args.stage / "index.html").is_file(), "Supply --engine and a packaged --stage")
    server = args.engine / "Engine/Platforms/Wasm/Build/Tools/web/serve.py"
    # Keep the server alive only for the test and let the OS choose the port.
    command = [sys.executable, str(server), "--root", str(args.stage), "--immutable",
               "--bind", "127.0.0.1", "--port", "0"]
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as child:
        drain = None
        try:
            match = re.match(rb"serve: (http://127\.0\.0\.1:\d+/) ", child.stdout.readline())
            require(match, "Engine loopback server did not start")
            # Discard request logs while the server runs so the pipe never fills.
            drain = Thread(target=deque, args=(child.stdout, 0))
            drain.start()
            yield match[1].decode("ascii")
        finally:
            if child.poll() is None:
                child.terminate()
            if drain:
                drain.join(timeout=5)


def check_host(engine, base):
    """Run Epic's checks with a descriptive HTTP user agent, including all container hashes."""
    path = engine / "Engine/Platforms/Wasm/Build/Tools/deploy/webdoctor.py"
    require(path.is_file(), "UE 5.9 Wasm host checker not found")
    tool = runpy.run_path(str(path))
    # Cloudflare can return 1010 for the generic Python-urllib agent. This
    # opener belongs to webdoctor. Keep its address, TLS and redirect checks.
    agent = "OpenLevelKit-Pinewater (+https://github.com/OpenLevelKit/Showcase)"
    tool["OPENER"].addheaders = [("User-Agent", agent)]
    report = tool["doctor"](base, hash_containers=True)
    failed = [row["check"] for row in report["checks"] if not row["pass"]]
    for name in failed:
        print("Failed host check:", name)
    require(report["pass"] and report["checks"] and not failed, "WebAssembly host verification failed")
    print(f"Passed {len(report['checks'])} Unreal host checks")


VIEWS = {"river": [], "pines": ["-ValleyPines"], "lookout": ["-ValleyLookout"], "trails": ["-ValleyTrails"],
         "meadow": ["-ValleyMeadow"], "weather": ["-ValleyWeather"], "fog": ["-ValleyFog"],
         "broken": ["-ValleyBroken"]}


def exercise(page, base, scene, tier, shots):
    from io import BytesIO
    from PIL import Image, ImageStat

    flags = VIEWS[scene]
    failures, tiers = [], set()

    def log(message):
        if match := re.search(r"WebGPU tier: (\w+)", message.text):
            tiers.add(match[1])
        if message.type == "error" or re.search(
                r"PAGE STOP|WebGPU (?:validation )?error|Fatal error:|Using a stub .* shader", message.text, re.I):
            failures.append("Browser or WebGPU error")

    page.on("console", log)
    page.on("pageerror", lambda _: failures.append("Page error"))
    page.on("response", lambda r: failures.append(f"HTTP {r.status}") if r.status >= 400 else None)
    page.add_init_script("""
        window.labEvents = {}
        for (const name of ['ue-ready', 'ue-first-canvas-frame']) {
          addEventListener(name, () => { window.labEvents[name] = performance.now() })
        }
    """)
    query = {"tier": tier, "scene": scene, "tab": "browser"}
    if scene == "river":
        query["args"] = "-ValleyLookout"  # Attempt to change the scene through the disabled argument channel.
    page.goto(base + "?" + urlencode(query), wait_until="domcontentloaded", timeout=60000)
    require(page.evaluate("crossOriginIsolated && !!navigator.gpu"), "Missing isolation or WebGPU")
    page.wait_for_function("Object.keys(window.labEvents).length === 2", timeout=180000)
    page.locator("#cover").wait_for(state="hidden", timeout=30000)
    # Edge shows a temporary Chrome recommendation over the sky. Dismiss just
    # this hint before comparing frames, preserving all real engine warnings.
    hint = page.locator("#toast").filter(has_text="plays best in Chrome")
    if hint.is_visible():
        hint.locator("#toast-close").click()
        hint.wait_for(state="hidden", timeout=3000)
        page.locator("#canvas").focus()
    require(page.evaluate("window.ueExtraArgs") == flags, "Incorrect launcher flags")
    require(page.locator('meta[name="ue-query-args"]').get_attribute("content") == "off", "Unsafe arguments")
    require(tiers == {tier}, "Wrong tier or silent fallback")

    def frame():
        if failures:
            raise Failed(failures[0])
        image = Image.open(BytesIO(page.screenshot(timeout=15000))).convert("RGB")
        require(image.size == (1920, 1080), "Expected a full HD canvas")
        return image

    def snapshot(label):
        image = frame()
        if shots:
            shots.mkdir(parents=True, exist_ok=True)
            image.save(shots / f"{label}-{tier}.png")
        return image

    def key(name):
        page.keyboard.press(name, delay=155)
        page.wait_for_timeout(380)

    def selected(image, view):
        # Each active camera fills its left button margin in mint, away from the text.
        left = {"river": 307, "pines": 442, "lookout": 577, "trails": 735, "meadow": 871, "weather": 1023, "fog": 1023,
                "broken": 1023}[view]
        r, g, b = ImageStat.Stat(image.crop((left, 1009, left + 6, 1017))).mean
        return g > 150 and g - r > 30 and b > r

    end = time.monotonic() + 15
    while not selected(frame(), scene) and time.monotonic() < end:
        page.wait_for_timeout(180)
    page.wait_for_timeout(550)
    first = snapshot(scene)
    require(selected(first, scene), "View indicator missing")
    validate_frame(first, trails=scene == "trails")
    if scene == "river":
        validate_river(first)
        key("p")
        still = frame()
        page.wait_for_timeout(480)
        quiet = change(still, frame(), (530, 645, 1450, 941))
        key("r")
        key("p")
        moving = snapshot("ripple")
        require(change(still, moving, (530, 645, 1450, 941)) > quiet + .7, "Water did not resume")
        page.mouse.click(490, 1024, delay=175)
        page.wait_for_timeout(500)
        require(selected(frame(), "pines"), "Pines button did not select the camera")
        key("1")
        require(selected(frame(), "river"), "River key did not return")
        key("h")
        require(change(frame(), first, (0, 985, 1920, 1080)) > 12, "Control bar did not hide")
        key("h")
        require(selected(frame(), "river"), "Control bar did not return")
    else:
        if scene == "meadow":
            key("a")  # Hold the initial wear for the card comparison.
            key("b")
            first = frame()
        if scene == "broken":
            key("p")  # Hold the moving light for the card comparison.
            first = frame()
        key("i")
        highlighted = snapshot(scene + "-cards")
        if scene not in ("fog", "broken"):
            validate_cards(first, highlighted)
        key("i")
        # Wind moves the foreground blades. Compare the tint in the distant forest.
        if scene == "meadow":
            mask = grass_mask(first, highlighted)
            delta = ImageStat.Stat(frame().getchannel("B"), mask).mean[0]
            require(ImageStat.Stat(highlighted.getchannel("B"), mask).mean[0] > delta + 24, "Grass tint did not clear")
        else:
            require(change(first, frame()) < 6, "Card tint did not clear")
        if scene == "trails":
            key("t")
            far = snapshot("trail-far")
            key("t")
            key("g")
            key("g")
            recovered = snapshot("trail-regrown")

            def wait_for_route(rect):
                end = time.monotonic() + 24
                while time.monotonic() < end:
                    if mint(frame(), rect) > 600:
                        return
                    page.wait_for_timeout(250)
                raise Failed("The walking party did not finish on the expected fork")

            # Click the near party, then show the route while it is forming.
            # The two recovery steps have left both forks below the threshold.
            page.mouse.click(605, 52, delay=175)
            page.wait_for_timeout(650)
            snapshot("trail-walk")
            key("t")
            wait_for_route(NEAR)
            near = snapshot("trail-near")
            key("t")
            require(earth(frame(), NEAR) > earth(recovered, NEAR) + 2, "Near walkers left no visible dirt")
            key("b")
            reset = snapshot("trail-reset")
            validate_trails(first, far, recovered, near, reset)
            key("x")
            empty = snapshot("trail-clear")
            require(earth(reset, FAR) > earth(empty, FAR) + 4, "Clear left the field worn")
            key("f")
            key("t")
            wait_for_route(FAR)
            key("1")
            validate_river(frame())
            key("4")
            require(selected(frame(), "trails"), "Trails key did not restore camera")
        elif scene == "meadow":
            key("l")
            forced = snapshot("meadow-forced")
            key("i")
            all_mask = grass_mask(forced, snapshot("meadow-all-tinted"))
            require(all_mask.histogram()[255] > 1.6 * mask.histogram()[255], "Near grass did not switch to cards")
            key("i")
            key("g")
            key("g")
            clear = snapshot("meadow-card-growth")
            require(earth(forced, MEADOW_PATH) > earth(clear, MEADOW_PATH) + 3, "Card path did not recover")
            key("l")
            key("b")
            starting = frame()
            key("a")
            page.wait_for_timeout(14200)
            recovered = snapshot("meadow-growth")
            require(earth(starting, MEADOW_PATH) > earth(recovered, MEADOW_PATH) + 3,
                    "Automatic growth did not change the grass")
            key("4")
            require(selected(frame(), "trails"), "Meadow to Trails switch failed")
            key("5")
            require(selected(frame(), "meadow"), "Meadow key did not restore camera")
        elif scene == "fog":
            key("g")
            clear = snapshot("fog-off")
            key("i")
            clear_tint = snapshot("clear-cards")
            validate_cards(clear, clear_tint)
            validate_fog_cards(clear, clear_tint, first, highlighted)
            key("i")
            key("g")
            key("m")
            combined = snapshot("fog-deck")
            page.mouse.click(1586, 52, delay=150)  # Toggle fog on the weather strip.
            page.wait_for_timeout(500)
            deck = snapshot("deck")
            key("d")
            validate_fog(clear, first, combined, deck, snapshot("fog-cleared"))
            key("g")
            key("1")
            require(selected(frame(), "river"), "Fog did not travel to river view")
            river = snapshot("fog-river")
            key("6")
            key("g")
            key("1")
            dry = snapshot("fog-river-clear")
            require(change(river, dry, (50, 150, 1650, 600)) > 5, "Fog missing on river camera")
            validate_river(dry)
        elif scene == "broken":
            key("p")
            # Shade crosses the river every few minutes of weather, at 4x speed.
            bank = (285, 755, 1680, 950)
            levels = []
            for _ in range(60):
                levels.append(ImageStat.Stat(frame().crop(bank).convert("L")).mean[0])
                page.wait_for_timeout(1000)
            require(max(levels) > 1.12*min(levels), "No cloud shadow crossed the bank")
            key("d")
            require(change(first, snapshot("broken-day"), (480, 116, 1440, 348)) > 9, "Broken cloud did not clear")
        elif scene == "weather":
            key("e")
            sheltered = snapshot("weather-shelter")
            key("e")
            key("s")
            sunset = snapshot("weather-sunset")
            key("n")
            night = snapshot("weather-night")
            page.mouse.click(423, 52, delay=175)
            page.wait_for_timeout(550)
            daylight = snapshot("weather-day")
            validate_weather(daylight, first, sheltered, sunset, night)
            key("f")
            initial = snapshot("weather-front")
            # Follow the progress bar rather than assuming a particular frame rate.
            def progress():
                return mint(frame(), (0, 103, 1920, 105))

            start = progress()
            require(450 < start < 1250, "Storm did not start")
            key("p")
            paused = progress()
            page.wait_for_timeout(600)
            require(abs(progress() - paused) < 10, "Storm did not pause")
            key("p")
            page.wait_for_timeout(2600)
            require(progress() > paused + 50 and change(initial, frame(), (200, 120, 1600, 430)) > 1,
                    "Storm did not advance")
            key("w")
            key("1")
            require(selected(frame(), "river"), "Could not take rain to the river")
            snapshot("weather-river")
            key("6")
            require(selected(frame(), "weather"), "Weather key did not restore camera")
            key("d")
            key("1")
            validate_river(frame())
        elif scene == "pines":
            page.mouse.move(650, 475)
            page.mouse.down()
            page.wait_for_timeout(180)
            page.mouse.move(936, 521, steps=14)
            page.mouse.up()
            page.wait_for_timeout(400)
            require(change(first, frame()) > 7, "Drag did not turn camera")
            key("2")
            require(change(first, frame()) < 6, "Pines key did not restore camera")
        else:
            key("Space")
            page.wait_for_timeout(1500)
            require(change(first, frame()) > 6, "Guided camera did not move")
            key("Space")
            key("3")
            require(selected(frame(), "lookout"), "Lookout key did not restore camera")
            key("1")
            validate_river(frame())
    require(not failures, "Browser or WebGPU error")
    print(f"PASS {tier} {scene} with interactive controls", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--stage", type=Path)
    source.add_argument("--url")
    parser.add_argument("--engine", type=Path)
    parser.add_argument("--host-only", action="store_true", help="Run UE Web Doctor and verify container hashes")
    parser.add_argument("--browser", choices=("chrome", "msedge"), default="chrome")
    parser.add_argument("--tier", nargs="+", choices=("forward", "deferred"), default=["forward", "deferred"])
    parser.add_argument("--scene", nargs="+", choices=VIEWS, default=list(VIEWS))
    parser.add_argument("--shots", type=Path)
    args = parser.parse_args()
    with address(args) as base:
        if args.host_only:
            require(args.engine and args.url, "Supply --engine and --url")
            check_host(args.engine, base)
            return 0
        from playwright.sync_api import sync_playwright
        failed = 0
        with sync_playwright() as api:
            browser = api.chromium.launch(channel=args.browser)
            for tier in args.tier:
                context = browser.new_context(viewport={"width": 1920, "height": 1080})
                for scene in args.scene:
                    page = context.new_page()
                    try:
                        exercise(page, base, scene, tier, args.shots)
                    except Exception as error:
                        failed += 1
                        reason = str(error) if isinstance(error, Failed) else type(error).__name__
                        print(f"FAIL {tier} {scene} / {reason}", flush=True)
                    finally:
                        page.close()
                context.close()
            browser.close()
        return int(bool(failed))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as error:
        sys.exit(str(error) if isinstance(error, Failed) else type(error).__name__)
