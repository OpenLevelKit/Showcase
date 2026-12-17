"""Profile a fixed camera with the same water, forest, grass roots and wind. Keep raw CSVs private."""
import csv
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys
import uuid

METRICS = ("FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime")
csv.field_size_limit(8 * 1024 * 1024)


def summarize(path, token):
    with path.open(encoding="utf-8-sig", errors="replace") as file:
        rows = list(csv.reader(file))
    if not any(token in field for field in rows[-1]):
        raise ValueError("Capture belongs to a different run")
    header = next(row for row in reversed(rows) if "FrameTime" in row)
    if rows[0] != header[:len(rows[0])]:
        raise ValueError("Unexpected counter order")
    indices = [header.index(metric) for metric in METRICS]
    frames = []
    for row in rows[1:]:
        if len(row) <= max(indices):
            continue
        try:
            values = [float(row[index]) for index in indices]
        except ValueError:
            continue
        if values[0] > 0:
            frames.append(values)
    if len(frames) < 680:
        raise ValueError("Incomplete 720-frame capture")
    frame, game, render, gpu = zip(*frames[-480:])
    median = statistics.median
    if median(gpu) <= 0:
        raise ValueError("GPU clock unavailable")
    return median(frame), sorted(frame)[455], median(game), median(render), median(gpu)


def profile(editor, project, mode, pairs):
    folder = project.parent / "Saved/Profiling"
    # Installed engines may place CSVs in the per-user engine folder.
    roots = {(folder / "CSV").resolve(),
             (Path(os.environ["LOCALAPPDATA"]) / "UnrealEngine/5.9/Saved/Profiling/CSV").resolve()}
    runs = {"blades": [], "adaptive": []}
    flags = ["-d3d12", "-sm6"]
    if mode == "Portable":
        flags = ["-ValleyPortable", "-d3d11", "-FeatureLevelES31",
                 "-ini:Engine:[/Script/Engine.RendererSettings]:r.Mobile.ShadingPath=0,"
                 "[/Script/Engine.RendererSettings]:r.Mobile.AllowFramebufferFetch=0,"
                 "[SystemSettings]:r.Water.SingleLayer.MobileFallback=1,[SystemSettings]:r.ForceDebugViewModes=2"]
    print(f"{mode} 1920x1080   frame p95 game render GPU (ms)", flush=True)
    population = None
    for pair in range(pairs):
        for detail in (tuple(runs) if pair % 2 == 0 else tuple(reversed(runs))):
            key = uuid.uuid4().hex
            out = folder / "Grass" / key
            out.mkdir(parents=True)
            log = out / "game.log"
            command = [editor, project, "-game", "-RenderOffscreen", "-windowed", "-ForceRes", "-ResX=1920",
                       "-ResY=1080", "-NoTextureStreaming", "-unattended", "-nosplash", "-nosound", "-NoP4",
                       "-NoCrashDialog", "-NoLiveCoding", "-ValleyMeadow", "-GrassStudy", "-NoVSync",
                       "-csvCaptureFrames=720", "-ExitAfterCsvProfiling", f"-abslog={log}", *flags]
            if detail == "blades":
                command.append("-GrassBlades")
            with (out/"console.log").open("wb") as console:
                subprocess.run(command, stdout=console, stderr=subprocess.STDOUT, check=True, timeout=360)
            text = log.read_text(encoding="utf-8-sig", errors="replace")
            new = re.findall(r"Writing CSV to file\s*:\s*([^\r\n]+?\.csv)", text)
            row = re.search(r"Initial meadow (\d+) tufts (\d+) cards at 1920 pixels", text)
            if len(new) != 1 or not row or re.search(r"Error:|Fatal:|Failed to compile Material|Ensure condition", text):
                raise ValueError("Check capture, resolution, material and grass counts")
            tufts, cards = map(int, row.groups())
            if population is None:
                population = tufts + cards
            if (tufts + cards != population or tufts == 0 or (cards > 0) != (detail == "adaptive")):
                raise ValueError("Grass population or requested representation changed")
            csv_file = Path(new[0]).resolve(strict=True)
            if csv_file.parent not in roots:
                raise ValueError("Unexpected CSV output folder")
            result = summarize(csv_file, key)
            runs[detail].append(result)
            print(detail, pair + 1, *(round(v, 3) for v in result), f"({tufts} tufts, {cards} cards)", flush=True)
    for name, samples in runs.items():
        print(name, "median", *(round(statistics.median(group), 3) for group in zip(*samples)))


if __name__ == "__main__":
    editor, project, mode, pairs = sys.argv[1:]
    profile(Path(editor), Path(project), mode, int(pairs))
