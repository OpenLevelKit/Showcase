"""Build an inspected browser ZIP from one Pinewater Wasm Shipping stage. Never upload."""
import argparse
import assemble
from hashlib import sha1, sha256
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

from browser_release import ARCHIVE, RECEIPT, ROOT, VERSION, checksum_record
from check_cooked import ContainerError
from release_check import Policy, Rejected, check_archive, check_path, embedded_paths, files

OUT = ROOT / "build"
WEB = "Content/Pinewater/Web/"
BIN = "Pinewater/Binaries/Wasm/Pinewater-Wasm-Shipping."
CONTENT = "Pinewater/Content/"
SHELL = {
    "index.html", "sw.js", "_headers", "UECommandLine.txt", "NOTICES.txt",
    "wasm-tiers.json", "wasm-manifest.json", "wasm-cache.json",
    *("wasm-" + name + ".js" for name in
      ("compat", "debug", "gate", "harness", "loader", "memory", "play", "prewarm", "profile", "strings")),
}
DATA = {
    "Engine/Config/StagedBuild_Pinewater.ini", "Engine/Content/Renderer/TessellationTable.bin",
    "Engine/GlobalShaderCache-SP_WEBGPU_ES3_1_DEFERRED.bin", BIN + "js", BIN + "wasm",
    *("Pinewater/" + WEB + "pinewater." + ext for ext in ("css", "js")),
    *(CONTENT + "Paks/" + name for name in ("global.ucas", "global.utoc", "Pinewater-Wasm.pak",
                                            "Pinewater-Wasm.ucas", "Pinewater-Wasm.utoc")),
    *(f"{CONTENT}{kind}-{owner}-SF_WEBGPU_ES3_1_DEFERRED-SP_WEBGPU_ES3_1_DEFERRED.{ext}"
      for kind, ext in (("ShaderArchive", "ushaderbytecode"), ("ShaderTypeInfo", "stinfo"))
      for owner in ("Global", "Pinewater")),
}
RAW = SHELL | DATA | {CONTENT + "Paks/WasmPakLayout.json"}


def require(ok, reason):
    if not ok:
        raise Rejected(reason)


def copy_project(project, local=None):
    """Copy only committed inputs. Editors, local config and plugins outside the sample stay out."""
    policy = Policy()
    inputs = ["Source", "Pinewater.uproject", "Dependencies.json", "Config",
              "Platforms/Wasm/Config", "Content/Pinewater"]
    require(not subprocess.check_output(["git", "status", "--porcelain", "--", *inputs], cwd=ROOT),
            "commit the sample inputs first")
    paths = subprocess.check_output(["git", "ls-files", "-z", "--", *inputs], cwd=ROOT)
    project.mkdir()
    for name in paths.decode("utf-8").split("\0")[:-1]:
        policy.filename(name)
        file = ROOT / name
        require(file.resolve(strict=True) == file and file.is_file()
                and file.suffix in {".h", ".cpp", ".cs", ".uasset", ".ini", ".js", ".css", ".json", ".uproject"},
                "unexpected build input")
        expected = subprocess.check_output(["git", "show", "HEAD:" + name], cwd=ROOT)
        require(file.read_bytes() == expected, "build input differs from Git")
        policy.check(expected, name)
        target = project / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(expected)
    require((project / "Pinewater.uproject").is_file(), "missing game project")
    pins = json.loads((project / "Dependencies.json").read_bytes())
    assemble.install(project, pins, local)
    for directory in ("Plugins", "Content/WaterLab"):
        for name, path in files(project / directory):
            policy.filename(name)
            policy.check(path.read_bytes(), name)


def digest(stream):
    result = sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
        result.update(chunk)
    return result.hexdigest()


def file_hash(path):
    with path.open("rb") as stream:
        return digest(stream)


def match_inputs(archive, entries):
    """Bind recorded candidates to the current sources and the tested stage."""
    with zipfile.ZipFile(archive) as bundle:
        if set(bundle.namelist()) != entries.keys() or len(bundle.infolist()) != len(entries):
            raise Rejected("unexpected release inventory")
        for name, source in entries.items():
            with bundle.open(name) as member:
                if digest(member) != file_hash(source):
                    raise Rejected("archive content differs from build input")


def checked_zip(archive, entries, unreal_pak=None):
    """Publish only the exact file that passed. Keep filesystem dates out of ZIP metadata."""
    policy = Policy()
    policy.check(archive.name.encode("utf-8"), archive.name)
    archive.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=archive.parent) as folder:
        temp = Path(folder) / "candidate.zip"
        with zipfile.ZipFile(temp, "w") as bundle:
            for name, path in sorted(entries.items()):
                policy.filename(name)
                if path.is_symlink() or not path.is_file():
                    raise Rejected("invalid archive input")
                info = zipfile.ZipInfo(name)
                info.create_system = 0
                info.compress_type = zipfile.ZIP_DEFLATED
                with path.open("rb") as source, bundle.open(info, "w") as target:
                    shutil.copyfileobj(source, target, 1024 * 1024)
        count = check_archive(temp, policy, unreal_pak)
        if count != len(entries):
            raise Rejected("incomplete archive")
        temp.replace(archive)
    print(f"{archive.name}    {count} files    {archive.stat().st_size:,} bytes    privacy check passed")


def check_module(path):
    # Match the stripped Shipping module. Reject names, source maps, compiler
    # metadata, embedded DWARF and unrecognized trailing sections.
    size = path.stat().st_size
    with path.open("rb") as data:
        require(data.read(8) == b"\0asm\x01\0\0\0", "invalid Wasm header")
        seen = set()
        while data.tell() < size:
            section = data.read(1)[0]
            require(1 <= section <= 13 and section not in seen, "unexpected Wasm section")
            seen.add(section)
            count = 0
            for shift in range(0, 35, 7):
                value = data.read(1)
                require(value and (shift < 28 or value[0] < 16), "invalid Wasm section length")
                count |= (value[0] & 127) << shift
                if value[0] < 128:
                    break
            require(count and data.tell() + count <= size, "truncated Wasm section")
            data.seek(count, 1)
        require({1, 3, 7, 10} <= seen, "missing Wasm program")


def inventory(stage):
    entries = dict(files(stage))
    require({name for name in entries if not name.endswith(".br")} == RAW, "unexpected web inventory")
    sidecars = {name + ".br" for name in RAW if entries[name].stat().st_size >= 1024
                and not name.endswith((".pak", ".ucas")) and name != "wasm-cache.json"}
    require(entries.keys() == RAW | sidecars, "unexpected Brotli inventory")
    return entries


def check_manifests(entries):
    for name, expected in (("wasm-cache.json", DATA), ("wasm-manifest.json", DATA - {BIN + "js", BIN + "wasm"})):
        rows = json.loads(entries[name].read_bytes())
        require(len(rows) == len(expected) and {r["url"] for r in rows} == expected, "unexpected web manifest")
        for row in rows:
            url = row["url"]
            path = entries[url]
            with path.open("rb") as stream:
                digest = sha1(usedforsecurity=False)  # Match the engine cache format only.
                for chunk in iter(lambda: stream.read(1024**2), b""):
                    digest.update(chunk)
            require(row["size"] == path.stat().st_size and row["sha1"] == digest.hexdigest(), "stale web file")
            if name == "wasm-cache.json":
                compressed = entries.get(url + ".br")
                require(row["br"] == (compressed.stat().st_size if compressed else 0), "stale transfer size")
            else:
                require(row["path"] == "/" + url, "unexpected virtual mount")


def check_stage(stage, engine):
    import brotli

    entries = inventory(stage)
    require(entries["UECommandLine.txt"].read_bytes() == b'-project="../../../Pinewater/Pinewater.uproject"',
            "unexpected command line")
    page = entries["index.html"].read_text(encoding="utf-8")
    defaults = "-TaskGraphUseDynamicThreadCreation=1 -oversubscriptionratio=1.25 -NoLogThread -WebGPUSyncPipelines"
    settings = {"query-args": "off", "args": defaults, "shell": "Pinewater/" + WEB + "pinewater.js"}
    for name, value in settings.items():
        tag = f'<meta name="ue-{name}"'
        require(page.count(tag) == 1 and f'{tag} content="{value}">' in page, "unsafe page settings")
    tiers = json.loads(entries["wasm-tiers.json"].read_bytes())
    require(tiers["sm5"] is False and tiers["deferred"] is True and
            tiers["shaderPlatforms"] == ["ES3_1", "ES3_1_DEFERRED"], "unexpected renderer tiers")
    for ext in ("js", "css"):
        name = WEB + "pinewater." + ext
        require(file_hash(entries["Pinewater/" + name]) == file_hash(ROOT / name), "unreviewed web controls")
    binary = entries[BIN + "wasm"]
    check_module(binary)
    stock = engine / "Binaries/Wasm/UnrealGame-Wasm-Shipping.wasm"
    require(set(embedded_paths(binary)) <= set(embedded_paths(stock)), "unreviewed Wasm build path")
    check_manifests(entries)
    for name, path in entries.items():
        if name.endswith(".br"):
            original = entries[name[:-3]]
            require(brotli.decompress(path.read_bytes()) == original.read_bytes(), "Brotli response differs")
    return {name: file_hash(path) for name, path in entries.items()}


def third_party(engine, sdk):
    em = sdk / "upstream/emscripten"
    dawn = engine / "Platforms/Wasm/Build/ThirdParty/emdawnwebgpu"
    licenses = engine / "Source/ThirdParty/Licenses"
    notices = [
        ("Emscripten", em / "LICENSE"),
        ("musl", em / "system/lib/libc/musl/COPYRIGHT"),
        *((lib, em / "system/lib" / lib / "LICENSE.TXT")
          for lib in ("compiler-rt", "libcxx", "libcxxabi", "libunwind", "llvm-libc")),
        ("WebGPU", dawn / "webgpu/src/LICENSE"),
        ("WebGPU C++", dawn / "webgpu_cpp/LICENSE"),
        ("BLAKE3", licenses / "Blake3_License.txt"),
        ("libpng", licenses / "libPNG_v1.6.44_License.txt"),
        ("Opus", licenses / "Opus_License.txt"),
    ]
    sections = [
        "Pinewater browser runtime notices\n\nSee also Wasm/NOTICES.txt and Showcase-LICENSE.txt.",
        "Pinewater uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. "
        "in the United States of America and elsewhere.\nUnreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. "
        "All rights reserved.",
        (ROOT / "Docs/Credits.md").read_text(encoding="utf-8").strip(),
        "zlib by Jean-loup Gailly and Mark Adler\nhttps://zlib.net/zlib_license.html",
        "WasmFS fetch backend\nCopyright 2022 The Emscripten Authors. MIT license (below).",
    ]
    for title, path in notices:
        text = path.read_text(encoding="utf-8-sig").strip()
        if title == "musl":
            # Include the entire license and additional copyright notices.
            # Link to the optional contributor directory instead of republishing personal names.
            first, sep, rest = text.partition("Authors/contributors include:")
            _, tail, last = rest.partition("Portions of this software are derived")
            require(sep and tail and "Rich Felker" in first, "review musl notices")
            text = first + "Contributor list: https://musl.libc.org/\n\n" + tail + last
        sections.append(title + "\n\n" + text)
    return "\n\n".join(sections) + "\n"


def release_entries(stage, engine, sdk, work):
    (work / "ThirdParty.txt").write_text(third_party(engine, sdk), encoding="utf-8", newline="\n")
    return {**{"Wasm/" + k: v for k, v in inventory(stage).items()},
            "Showcase-LICENSE.txt": ROOT / "LICENSE", "Pinewater-Terms.txt": ROOT / "Docs/Pinewater-Terms.txt",
            "ThirdParty.txt": work / "ThirdParty.txt"}


def exercise(stage, root, work, shots=None):
    """Run engine checks with the build identity. Scan in the caller's own context too."""
    deploy = root / "Engine/Platforms/Wasm/Build/Tools/deploy"
    child = dict(os.environ, USER="builder", USERNAME="builder")
    checks = [
        ("Unreal stage", [deploy / "check_stage.py", stage, "--json", work / "stage.json"]),
        ("R2 hosting", [deploy / "deploy.py", "--stage", stage, "--host", "r2worker",
                            "--prefix", "v" + VERSION, "--out", work / "plan"]),
        ("WebGPU", [ROOT / "Tools/check_wasm.py", "--stage", stage, "--engine", root,
                    *(["--shots", shots] if shots else [])]),
    ]
    for name, command in checks:
        print(f"Checking {name}", flush=True)
        browser = name == "WebGPU"
        result = subprocess.run([sys.executable, *command], env=None if browser else child,
                                stdout=None if browser else subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        require(result.returncode == 0, f"{name} check failed")


def record(stage, folder, root, sdk, shots=None):
    require(not folder.exists() and not folder.resolve().is_relative_to(ROOT), "use a new external release directory")
    engine = root / "Engine"
    pak = engine / "Binaries/Win64/UnrealPak.exe"
    OUT.mkdir(exist_ok=True)
    require(not (OUT / RECEIPT).exists(), "review the existing browser release pin")
    original = check_stage(stage, engine)
    check_path(stage, Policy(), pak)
    print("Browser shipping inventory, bytecode, cooked data and privacy passed", flush=True)
    folder.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=folder.parent) as scratch:
        work = Path(scratch)
        exercise(stage, root, work, shots)
        entries = release_entries(stage, engine, sdk, work)
        require(original == {k: file_hash(p) for k, p in inventory(stage).items()}, "stage changed during tests")
        release = work / "release"
        archive = release / ARCHIVE
        checked_zip(archive, entries, pak)
        match_inputs(archive, entries)
        require(original == {k: file_hash(p) for k, p in inventory(stage).items()}, "stage changed during packaging")
        receipt = checksum_record(file_hash(archive))
        (release / RECEIPT).write_bytes(receipt)
        # Keep an independent copy outside the two-file upload directory.
        with (OUT / RECEIPT).open("xb") as pin:
            pin.write(receipt)
        release.rename(folder)
    print("Recorded browser release. Run verify immediately before publication.")


def check_record(folder, trusted):
    members = dict(files(folder))
    require(members.keys() == {ARCHIVE, RECEIPT} and len(list(folder.iterdir())) == 2,
            "expected just the browser ZIP and SHA-256 file")
    digest = file_hash(members[ARCHIVE])
    receipt = checksum_record(digest)
    require(trusted.is_file() and not trusted.is_symlink() and trusted.parent.resolve() != folder.resolve()
            and members[RECEIPT].read_bytes() == trusted.read_bytes() == receipt,
            "browser release differs from independent local checksums")
    return digest


def verify(folder, root):
    trusted = OUT / RECEIPT
    digest = check_record(folder, trusted)
    count = check_archive(folder / ARCHIVE, Policy(), root / "Engine/Binaries/Win64/UnrealPak.exe")
    require(digest == check_record(folder, trusted), "browser release changed during verification")
    print(f"Verified {count} browser files, cooked containers and independent SHA-256 record")
    print(f"Checksums SHA-256: {file_hash(trusted)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    inputs = commands.add_parser("inputs")
    inputs.add_argument("project", type=Path)
    inputs.add_argument("--local", type=Path, help="Read the pins from local repositories")
    build = commands.add_parser("record")
    build.add_argument("--stage", type=Path, required=True)
    build.add_argument("--sdk", type=Path, required=True)
    build.add_argument("--shots", type=Path, help="Optional private capture directory")
    for cmd in (build, commands.add_parser("verify")):
        cmd.add_argument("--engine", type=Path, required=True)
        cmd.add_argument("--folder", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "inputs":
        copy_project(args.project, args.local)
    elif args.command == "record":
        record(args.stage, args.folder, args.engine, args.sdk, args.shots)
    else:
        verify(args.folder, args.engine)


if __name__ == "__main__":
    try:
        main()
    except (Rejected, ContainerError) as error:
        sys.exit(f"Browser release rejected. {error}")
    except Exception as error:
        sys.exit(f"Browser release incomplete. {type(error).__name__}")
