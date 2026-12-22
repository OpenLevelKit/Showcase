"""Offline tests for distribution gates. No engine installation or credentials needed."""
from hashlib import sha256
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
import package_wasm as package
import publish_release as publish
from browser_release import ARCHIVE, RECEIPT, checksum_record
from check_cooked import check_clouds, ContainerError
from release_check import BLOCK, Policy, Rejected, check_archive


def digest(data):
    return sha256(data).hexdigest()


class BrowserReleaseTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.policy = Policy(["private-example"])

    def test_web_sky_inventory(self):
        web = {"m_skyprojection", "t_weather", "m_rain", "m_liquidpath", "m_bank",
               "m_brokensky", "m_sunwindow", "m_sunshafts"}
        check_clouds(web)
        for missing in web:
            with self.assertRaises(ContainerError):
                check_clouds(web - {missing})
        for desktop in ("t_vapour", "m_cloudvolume", "m_cloudbeer", "m_starfield", "m_earthsky",
                        "pinewater/plugins/openclouds/content/native/m_sunshafts"):
            with self.assertRaises(ContainerError):
                check_clouds(web | {desktop})

    def test_private_metadata_and_split_fields(self):
        for data in (b"private-example", "PRIVATE-EXAMPLE".encode("utf-16le"),
                     b"private%252Dexample", b"file:%2F%2F%2F" + b"home%2Fname%2Fbuild"):
            with self.subTest(length=len(data)), self.assertRaises(Rejected) as caught:
                self.policy.stream(io.BytesIO(b"." * (BLOCK - 5) + data), "output.bin")
            self.assertNotIn("private-example", str(caught.exception))

    def test_extra_runtime_file_is_not_shipped(self):
        for name in package.RAW:
            path = self.root / name
            path.parent.mkdir(exist_ok=True, parents=True)
            path.write_bytes(b"x")
        package.inventory(self.root)
        for name in ("debug.js", "game.symbols", "cache.json.br"):
            extra = self.root / name
            extra.write_bytes(b"x")
            with self.assertRaises(Rejected):
                package.inventory(self.root)
            extra.unlink()

    def test_reject_custom_and_truncated_sections(self):
        module = self.root / "app.wasm"
        minimal = b"\0asm\x01\0\0\0" + b"".join(bytes([section, 1, 0]) for section in (1, 3, 7, 10))
        module.write_bytes(minimal)
        package.check_module(module)
        for bad in (minimal + b"\0\x01x", minimal[:-1], minimal + b"\x0b\x81", minimal + b"\x0a\x01x"):
            module.write_bytes(bad)
            with self.assertRaises(Rejected):
                package.check_module(module)

    def test_zip_rejects_metadata_and_bad_members(self):
        archive = self.root / ARCHIVE
        for name, comment in [("ok.txt", b"x"), ("../hidden.txt", b""), ("test.log", b""),
                              ("body.symbols", b""), ("engine.pak", b"")]:
            with zipfile.ZipFile(archive, "w") as bundle:
                entry = zipfile.ZipInfo(name)
                entry.create_system = 0
                bundle.writestr(entry, b"sample")
                bundle.comment = comment
            with self.subTest(name=name), self.assertRaises(Rejected):
                check_archive(archive, self.policy)

    def test_upload_folder_requires_an_independent_pin(self):
        folder = self.root / "release"
        folder.mkdir()
        (folder / ARCHIVE).write_bytes(b"build")
        trusted = self.root / "pin"
        receipt = folder / RECEIPT
        trusted.write_bytes(checksum_record(digest(b"build")))
        receipt.write_bytes(trusted.read_bytes())
        self.assertEqual(package.check_record(folder, trusted), digest(b"build"))
        with self.assertRaises(Rejected):
            package.check_record(folder, receipt)
        (folder / ARCHIVE).write_bytes(b"changed")
        receipt.write_bytes(checksum_record(digest(b"changed")))
        with self.assertRaises(Rejected):
            package.check_record(folder, trusted)

    def test_github_recomputes_the_receipt(self):
        assets = {ARCHIVE: b"build", RECEIPT: checksum_record(digest(b"build"))}
        expected = digest(assets[RECEIPT])
        with patch.object(publish, "download_hash", side_effect=digest):
            publish.verify(assets, expected)
            assets[ARCHIVE] = b"changed"
            with self.assertRaises(publish.Refused):
                publish.verify(assets, expected)
            assets[RECEIPT] = checksum_record(digest(b"changed"))
            with self.assertRaises(publish.Refused):
                publish.verify(assets, expected)

    def test_publication_rejects_modified_notes_and_extra_files(self):
        draft = dict(draft=True, prerelease=True, tag_name=publish.TAG, name=publish.TITLE,
                     body=publish.NOTES, assets=[dict(id=i, state="uploaded", name=name, size=5)
                                                 for i, name in enumerate((ARCHIVE, RECEIPT), 1)])
        self.assertEqual(len(publish.inventory(draft)), 2)
        for update in (dict(draft=False), dict(prerelease=False), dict(body="other"),
                       dict(assets=draft["assets"] + [{"name": "test.zip"}])):
            with self.assertRaises(publish.Refused):
                publish.inventory(draft | update)


    def test_wrong_ref_or_changed_tag_stops_publication(self):
        commit = "a" * 40
        with patch.object(publish, "api", side_effect=[
            {"object": {"type": "commit", "sha": commit}},
            {"object": {"type": "commit", "sha": "b" * 40}},
        ]) as api:
            with self.assertRaises(publish.Refused):
                publish.check_refs(commit)
            self.assertEqual(api.call_count, 2)

    def test_dry_run_never_publishes_and_rechecks_the_draft(self):
        assets = [dict(id=i, state="uploaded", name=name, size=5)
                  for i, name in enumerate((ARCHIVE, RECEIPT), 1)]
        draft = dict(draft=True, prerelease=True, tag_name=publish.TAG, name=publish.TITLE,
                     body=publish.NOTES, assets=assets)
        env = dict(RELEASE_ID="42", CHECKSUMS_SHA256="b" * 64, GITHUB_SHA="a" * 40,
                   GITHUB_REPOSITORY=publish.REPO, GITHUB_REF="refs/heads/main",
                   GITHUB_EVENT_NAME="workflow_dispatch", PUBLISH="false")
        with patch.object(publish, "check_refs") as refs, patch.object(publish, "verify") as verify, \
                patch.object(publish, "api", return_value=draft) as api:
            publish.run(env)
            self.assertEqual(refs.call_count, 2)
            verify.assert_called_once()
            self.assertEqual([call.args for call in api.call_args_list], [("releases/42",)] * 2)
            api.side_effect = [draft, draft | {"assets": [assets[0] | {"id": 3}, assets[1]]}]
            with self.assertRaises(publish.Refused):
                publish.run(env | {"PUBLISH": "true"})
            self.assertEqual(api.call_count, 4)


if __name__ == "__main__":
    unittest.main()
