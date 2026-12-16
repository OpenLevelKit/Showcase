"""Install pinned plugin source and the CC0 scene subset without copying working trees."""

import argparse
import fnmatch
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
import tempfile

PROJECT = Path(__file__).resolve().parents[1]


def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args])


def validate_pin(name, pin):
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9-]*", name):
        raise ValueError("Invalid repository name")
    if not re.fullmatch(r"[0-9a-f]{40}(?:[0-9a-f]{24})?", pin["commit"]):
        raise ValueError(f"Expected a full Git object ID for {name}")
    if not pin["include"] or not all(isinstance(p, str) for p in pin["include"]):
        raise ValueError(f"Missing allowlist for {name}")


def read_tree(repo, revision, patterns):
    files = {}
    found = set()
    for record in git(repo, "ls-tree", "-r", "-z", revision).split(b"\0"):
        if not record:
            continue
        meta, raw = record.split(b"\t", 1)
        path = raw.decode("utf-8")
        matches = {p for p in patterns if fnmatch.fnmatchcase(path, p)}
        if not matches:
            continue
        mode, kind, oid = meta.decode("ascii").split()
        if mode not in ("100644", "100755") or kind != "blob":
            raise ValueError(f"Refusing non-file {path}")
        if not path.startswith(("Plugins/", "Content/WaterLab/")) or not all(
            re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_.-]*", part) for part in path.split("/")
        ):
            raise ValueError(f"Unexpected dependency path {path}")
        found.update(matches)
        files[path] = oid
    if set(patterns) != found:
        raise ValueError(f"Unmatched dependencies {sorted(set(patterns) - found)}")
    # Only request the selected committed blobs. No checkout, filters or local build products.
    raw = subprocess.check_output(["git", "-C", str(repo), "cat-file", "--batch"],
                                  input="".join(f"{oid}\n" for oid in files.values()).encode("ascii"))
    data = io.BytesIO(raw)
    for path, oid in files.items():
        header = data.readline().decode("ascii").split()
        if header[:2] != [oid, "blob"]:
            raise ValueError(f"Missing blob for {path}")
        blob = data.read(int(header[2]))
        digest = hashlib.new("sha256" if len(oid) == 64 else "sha1")
        digest.update(f"blob {len(blob)}\0".encode())
        digest.update(blob)
        if digest.hexdigest() != oid or data.read(1) != b"\n":
            raise ValueError(f"Corrupt input {path}")
        yield path, blob


def sources(name, pin, local):
    validate_pin(name, pin)
    revision = pin["commit"]
    if local:
        yield from read_tree(local / name, revision, pin["include"])
        return
    with tempfile.TemporaryDirectory(prefix="pinewater-") as temp:
        fmt = "sha256" if len(revision) == 64 else "sha1"
        git(temp, "init", "--bare", "--quiet", f"--object-format={fmt}")
        git(temp, "fetch", "--quiet", "--no-tags", "--depth=1",
            f"https://github.com/OpenLevelKit/{name}.git", revision)
        yield from read_tree(temp, revision, pin["include"])


def install(root, pins, local=None, check=False):
    root = root.resolve()
    pending, seen = [], set()
    for name, pin in pins.items():
        count = 0
        for path, blob in sources(name, pin, local):
            target = root / PurePosixPath(path)
            if target.resolve() != target or path.casefold() in seen or target.is_symlink():
                raise ValueError(f"Ambiguous target {path}")
            seen.add(path.casefold())
            count += 1
            if target.exists():
                if target.read_bytes() != blob:
                    raise ValueError(f"Local dependency differs at {path}. Use a fresh project folder.")
            elif check:
                raise ValueError(f"Dependency missing at {path}")
            else:
                pending.append((target, blob))
        print(f"{name} {pin['commit'][:12]}   {count} files")
    for target, blob in pending:
        target.parent.mkdir(exist_ok=True, parents=True)
        with target.open("xb") as stream:
            stream.write(blob)
    print(f"Checked {len(seen)} pinned inputs and added {len(pending)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local", type=Path, help="Read pinned commits from sibling repositories under this folder")
    parser.add_argument("--destination", type=Path, default=PROJECT)
    parser.add_argument("--check", action="store_true", help="Compare installed dependencies without writing files")
    args = parser.parse_args()
    install(args.destination, json.loads((PROJECT / "Dependencies.json").read_text("utf-8")), args.local, args.check)


if __name__ == "__main__":
    main()
