"""Pinning and fail-closed dependency installation, independent of a UE installation."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
import assemble


class Assembly(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.sources = Path(tmp.name)
        self.dest = self.sources / "game"
        self.repo = self.sources / "Demo"
        subprocess.run(["git", "init", "--quiet", str(self.repo)], check=True)
        self.file = "Plugins/Example/Source/File.h"
        self.path = self.repo / self.file
        self.path.parent.mkdir(parents=True)
        self.path.write_bytes(b"pinned\n")
        (self.repo / "excluded").write_bytes(b"out")
        assemble.git(self.repo, "-c", "core.autocrlf=false", "add", ".")
        # Build a tree directly. No commit, user identity or remote required.
        tree = assemble.git(self.repo, "write-tree").decode("ascii").strip()
        self.pins = {"Demo": {"commit": tree, "include": ["Plugins/Example/*"]}}

    def test_clean_source_and_read_only_check(self):
        self.path.write_bytes(b"uncommitted")
        with self.assertRaises(ValueError):
            assemble.install(self.dest, self.pins, self.sources, check=True)
        self.assertFalse(self.dest.exists())
        assemble.install(self.dest, self.pins, self.sources)
        self.assertEqual((self.dest / self.file).read_bytes(), b"pinned\n")
        self.assertFalse((self.dest / "excluded").exists())
        assemble.install(self.dest, self.pins, self.sources, check=True)

    def test_never_overwrite_a_local_edit(self):
        local = self.dest / self.file
        local.parent.mkdir(parents=True)
        local.write_bytes(b"edited")
        with self.assertRaisesRegex(ValueError, "differs"):
            assemble.install(self.dest, self.pins, self.sources)
        self.assertEqual(local.read_bytes(), b"edited")

    def test_preflight_rejects_collisions_and_unmatched_inputs(self):
        for patterns in (["missing"], ["*"], ["Plugins/Example/*", "empty/*"]):
            with self.subTest(patterns=patterns), self.assertRaises(ValueError):
                self.pins["Demo"]["include"] = patterns
                assemble.install(self.dest, self.pins, self.sources)
        with patch.object(assemble, "sources", return_value=[(self.file, b"1"), (self.file.upper(), b"2")]):
            with self.assertRaisesRegex(ValueError, "Ambiguous"):
                assemble.install(self.dest, self.pins)
        self.assertFalse(self.dest.exists())

    def test_links_and_untrusted_paths(self):
        revision = self.pins["Demo"]["commit"]
        oid = assemble.git(self.repo, "rev-parse", revision + ":" + self.file).strip()
        for mode, name in [(b"120000", self.file), (b"100644", "Plugins/../User"),
                           (b"100644", "Plugins/.git/a"), (b"100644", "Plugins/file:stream")]:
            tree = mode + b" blob " + oid + b"\t" + name.encode("ascii") + b"\0"
            with patch.object(assemble, "git", return_value=tree), self.assertRaises(ValueError):
                list(assemble.read_tree(self.repo, revision, ["*"]))

    def test_full_pins_cover_catalog(self):
        pins = json.loads((ROOT / "Dependencies.json").read_bytes())
        self.assertTrue({"OpenImpostor", "OpenWater", "OpenFootpaths", "OpenGrass", "OpenClouds"} <= pins.keys())
        for plugin in ("OpenFootpaths", "OpenGrass", "OpenClouds"):
            self.assertEqual(pins[plugin]["include"], [f"Plugins/{plugin}/*"])
        for name, pin in pins.items():
            assemble.validate_pin(name, pin)
        for name, revision in (("local/path", "a" * 40), ("Demo", "main"), ("Demo", "0" * 41)):
            with self.assertRaises(ValueError):
                assemble.validate_pin(name, {"commit": revision, "include": ["Plugins/*"]})

    def test_project_enables_every_runtime_plugin(self):
        plugins = json.loads((ROOT / "Pinewater.uproject").read_bytes())["Plugins"]
        names = {p["Name"] for p in plugins if p["Enabled"] and "TargetAllowList" not in p}
        self.assertTrue(json.loads((ROOT / "Dependencies.json").read_bytes()).keys() <= names)
        agent = next(p for p in plugins if p["Name"] == "OpenWaterAgents")
        self.assertTrue(agent["Enabled"])
        self.assertEqual(agent["TargetAllowList"], ["Editor"])


if __name__ == "__main__":
    unittest.main()
