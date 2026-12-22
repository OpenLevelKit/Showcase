"""Inspect the named contents of our UE 5.9 pak and IoStore files with UnrealPak."""
import csv
from pathlib import Path, PurePosixPath
import re
import subprocess
import tempfile


class ContainerError(Exception):
    pass


def run(tool, work, *args):
    result = subprocess.run([tool, *args, "-unattended", "-NoCrashDialog",
                             "-abslog=" + str(work / "tool.log")],
                            cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            timeout=300, check=False)
    if result.returncode or re.search(rb": (?:Fatal )?Error:|including [1-9]\d* errors", result.stdout):
        raise ContainerError("UnrealPak failed")
    return result.stdout


def expected_files(rows, policy, iostore):
    """UnrealPak splits each Zen package into a header and its exports."""
    expected = set()
    for row in rows:
        name = row["Filename"].removeprefix("../../../") if iostore else row["Filename"]
        if not name or name.startswith("<"):
            # Unnamed chunks have no file to extract. Only accept data we can
            # inspect in the raw .ucas stream, including global script objects.
            if (not iostore or row["ChunkType"] not in ("ScriptObjects", "ShaderCode", "ContainerHeader")
                    or int(row["CompressedSize"]) != int(row["Size"])):
                raise ContainerError("unreadable anonymous cooked chunk")
            continue
        policy.filename(name)
        if row.get("ChunkType") == "ExportBundleData":
            names = [PurePosixPath(name).with_suffix(ext).as_posix() for ext in (".uheader", ".uexp")]
        else:
            names = [name]
        for entry in names:
            if entry.casefold() in expected:
                raise ContainerError("duplicate cooked entry")
            expected.add(entry.casefold())
    return expected


def matches_slate_image(tool, name, member):
    # Stock engine UI images can contain Adobe and color profile metadata.
    # Accept those fields only in exact copies from the matching UE install.
    if not name.startswith("Engine/Content/Slate/") or not name.lower().endswith(".png"):
        return False
    original = tool.parents[3] / name
    if not original.is_file() or original.stat().st_size != member.stat().st_size:
        return False
    with member.open("rb") as staged, original.open("rb") as stock:
        while chunk := staged.read(1024 * 1024):
            if stock.read(len(chunk)) != chunk:
                return False
    return True


def check_containers(paths, policy, tool, files):
    if not tool or not Path(tool).is_file():
        raise ContainerError("UnrealPak required for cooked data")
    tool = Path(tool).resolve()
    tables = {p.with_suffix("") for p in paths if p.suffix.lower() == ".utoc"}
    data = {p.with_suffix("") for p in paths if p.suffix.lower() == ".ucas"}
    if tables != data:
        raise ContainerError("missing IoStore table or payload")
    contents = set()
    for path in paths:
        if path.suffix.lower() == ".ucas":
            continue
        path = path.resolve()
        iostore = path.suffix.lower() == ".utoc"
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            output = work / "listing.csv"
            if iostore:
                header = run(tool, work, path, "-Info")
                if b"Encrypted: 0" not in header:
                    raise ContainerError("encrypted or unknown IoStore format")
                run(tool, work, "IoStore", "-List=" + str(path), "-csv=" + str(output))
            else:
                run(tool, work, path, "-List", "-csv=" + str(output))
            with output.open(encoding="utf-8-sig", newline="") as stream:
                rows = list(csv.DictReader(stream, skipinitialspace=True, strict=True))
            if not rows:
                raise ContainerError("empty cooked inventory")
            expected = expected_files(rows, policy, iostore)
            if not expected:
                if iostore and b"Compressed: 0" in header:
                    continue
                raise ContainerError("no readable cooked entries")
            root = work / "contents"
            run(tool, work, path, "-Extract", root)
            seen = set()
            for name, member in files(root):
                policy.filename(name)
                stock_image = matches_slate_image(tool, name, member)
                with member.open("rb") as source:
                    policy.stream(source, name, stock_image=stock_image)
                seen.add(name.casefold())
            if expected != seen:
                raise ContainerError("incomplete cooked extraction")
            contents.update(PurePosixPath(name).with_suffix("").as_posix() for name in seen)
    check_clouds(contents)


def check_clouds(contents):
    names = {name.rsplit("/", 1)[-1] for name in contents}
    needed = {"m_skyprojection", "t_weather", "m_rain", "m_liquidpath", "m_bank",
              "m_brokensky", "m_sunwindow", "m_sunshafts"}
    desktop = {"m_earthsky", "m_starfield", "t_vapour", "m_cloudvolume", "m_cloudbeer"}
    # Both folders hold an M_SunShafts, so also reject the desktop one by path.
    native = any("openclouds/content/native/" in name for name in contents)
    if not needed <= names or desktop & names or native:
        raise ContainerError("missing projected assets or unexpected native sky assets in the web cook")
