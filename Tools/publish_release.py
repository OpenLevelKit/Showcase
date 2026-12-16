"""Verify a reviewed GitHub draft against the independent build record. Never run its contents."""
from hashlib import sha256
import json
import os
import re
import subprocess
import sys
import tempfile

from browser_release import ARCHIVE, RECEIPT, ROOT, VERSION, checksum_record

REPO = "OpenLevelKit/Showcase"
TAG = "v" + VERSION
TITLE = f"Pinewater {VERSION} for WebGPU"
NOTES = (ROOT / ".github/wasm-release.md").read_text(encoding="utf-8").rstrip()


class Refused(Exception):
    pass


def api(path, *options):
    data = subprocess.check_output(["gh", "api", f"repos/{REPO}/{path}", *options],
                                   stderr=subprocess.DEVNULL, timeout=60)
    return json.loads(data)


def check_refs(commit):
    head = api("git/ref/heads/main")["object"]
    tag = api(f"git/ref/tags/{TAG}")["object"]
    if tag["type"] == "tag":
        tag = api(f"git/tags/{tag['sha']}")["object"]
    if any(ref["type"] != "commit" or ref["sha"] != commit for ref in (head, tag)):
        raise Refused("Main, the release tag and the workflow must point to the same commit")


def inventory(release):
    if (release["draft"] is not True or release["prerelease"] is not True or
            release["tag_name"] != TAG or release["name"] != TITLE or
            release["body"].replace("\r\n", "\n").rstrip() != NOTES):
        raise Refused("Expected the reviewed prerelease draft and notes")
    assets = {asset["name"]: asset for asset in release["assets"]}
    if len(assets) != len(release["assets"]) or set(assets) != {ARCHIVE, RECEIPT}:
        raise Refused("Expected the exact named archives and their checksum file")
    for asset in assets.values():
        if (asset["state"] != "uploaded" or asset.get("label") or asset["size"] <= 0
                or type(asset["id"]) is not int or asset["id"] <= 0):
            raise Refused("Unexpected asset metadata or incomplete upload")
    return assets


def download_hash(asset):
    # Use the authenticated asset API for drafts. Never print temporary URLs or response bodies.
    with tempfile.TemporaryFile() as data:
        subprocess.run(["gh", "api", f"repos/{REPO}/releases/assets/{asset['id']}",
                        "-H", "Accept: application/octet-stream"], stdout=data,
                       stderr=subprocess.DEVNULL, check=True, timeout=300)
        if data.tell() != asset["size"]:
            raise Refused("Incomplete download")
        data.seek(0)
        result = sha256()
        for chunk in iter(lambda: data.read(1024 * 1024), b""):
            result.update(chunk)
        digest = result.hexdigest()
        if asset.get("digest") not in (None, f"sha256:{digest}"):
            raise Refused("Asset differs from GitHub's digest")
        return digest


def verify(assets, expected):
    # Reproduce the canonical checksum file. Replacing both the ZIP and
    # the draft checksum file cannot change the independently supplied pin.
    if download_hash(assets[RECEIPT]) != expected:
        raise Refused("Draft checksum file differs from the local record")
    record = checksum_record(download_hash(assets[ARCHIVE]))
    if sha256(record).hexdigest() != expected:
        raise Refused("Downloaded archives differ from the local record")


def run(env):
    release_id = env["RELEASE_ID"]
    expected = env["CHECKSUMS_SHA256"].lower()
    commit = env["GITHUB_SHA"]
    if (env["GITHUB_REPOSITORY"] != REPO or env["GITHUB_REF"] != "refs/heads/main" or
            env["GITHUB_EVENT_NAME"] != "workflow_dispatch" or env["PUBLISH"] not in ("false", "true") or
            not re.fullmatch(r"[1-9][0-9]*", release_id) or not re.fullmatch(r"[0-9a-f]{64}", expected) or
            not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+-wasm\.[0-9]+", VERSION)):
        raise Refused("Invalid workflow context, prerelease version or inputs")
    check_refs(commit)
    path = f"releases/{release_id}"
    assets = inventory(api(path))
    verify(assets, expected)
    check_refs(commit)
    # Download counts can change while verification runs. Asset IDs, digests,
    # names, sizes and modification times must stay fixed.
    current = inventory(api(path))
    for name, asset in assets.items():
        if any(asset.get(key) != current[name].get(key) for key in ("id", "size", "digest", "updated_at")):
            raise Refused("Draft assets changed during verification")
    print(f"Verified {TAG} and all {len(assets)} downloads against the local SHA-256 record")
    if env["PUBLISH"] == "false":
        print("Dry run complete. The draft remains private.")
        return
    result = api(path, "--method", "PATCH", "-F", "draft=false", "-F", "prerelease=true",
                 "-f", "make_latest=false")
    if result["draft"] or not result["prerelease"] or result["tag_name"] != TAG:
        raise Refused("Unexpected publication response. Inspect the release before retrying")
    print(f"Published https://github.com/{REPO}/releases/tag/{TAG}")


if __name__ == "__main__":
    try:
        run(os.environ)
    except Refused as error:
        sys.exit(str(error))
    except (KeyError, OSError, TypeError, ValueError, subprocess.SubprocessError) as error:
        sys.exit(f"Publication check incomplete. Review the draft and workflow. {type(error).__name__}")
