"""Verify the DOS probe's TGZ/ZIP packages without running DOS."""
from __future__ import annotations

import hashlib
import importlib.util
from pathlib import Path
import struct
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace
import json
import zipfile

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
spec = importlib.util.spec_from_file_location("package_dos_probe", TOOLS / "package_dos_probe.py")
module = importlib.util.module_from_spec(spec)
assert spec.loader is not None
spec.loader.exec_module(module)
import publish_dos_probe as publisher
SOURCE = "a" * 40
WATCOM = "b" * 40


def fixture() -> bytes:
    image = bytearray(512)
    image[:2] = b"MZ"
    struct.pack_into("<4H", image, 2, 0, 1, 1, 2)
    struct.pack_into("<H", image, 0x18, 0x1c)
    return bytes(image)


class TestDOSPackages(unittest.TestCase):
    def test_both_archives_match_and_are_repeatable(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            exe = root / "WHPPROBE.EXE"
            exe.write_bytes(fixture())
            tgz, zip_path = module.package(exe, root / "out", SOURCE, WATCOM)
            with tarfile.open(tgz, "r:gz") as archive:
                tar_files = {entry.name: archive.extractfile(entry).read() for entry in archive.getmembers()}
            with zipfile.ZipFile(zip_path) as archive:
                zip_files = {name: archive.read(name) for name in archive.namelist()}
            self.assertEqual(tar_files, zip_files)
            self.assertEqual(tar_files["WHPPROBE/WHPPROBE.EXE"], fixture())
            self.assertIn(SOURCE.encode(), tar_files["WHPPROBE/BUILD.TXT"])
            self.assertIn(WATCOM.encode(), tar_files["WHPPROBE/BUILD.TXT"])
            self.assertIn(b"/A20", tar_files["WHPPROBE/README.TXT"])
            self.assertIn(b"/XMS", tar_files["WHPPROBE/README.TXT"])
            self.assertIn(b"/EMS", tar_files["WHPPROBE/README.TXT"])
            self.assertIn(b"/STACKS", tar_files["WHPPROBE/README.TXT"])
            self.assertIn(b"/BUFFERS", tar_files["WHPPROBE/README.TXT"])
            self.assertIn(b"/LASTDRIVE", tar_files["WHPPROBE/README.TXT"])
            self.assertIn(b"MIT License", tar_files["WHPPROBE/LICENSE.TXT"])
            self.assertEqual(len(tar_files), 4)
            sums = (root / "out" / "SHA256SUMS").read_text(encoding="ascii")
            for path in (tgz, zip_path):
                self.assertIn(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}", sums)
            original = (tgz.read_bytes(), zip_path.read_bytes())
            module.package(exe, root / "out", SOURCE, WATCOM)
            self.assertEqual(original, (tgz.read_bytes(), zip_path.read_bytes()))

    def test_reject_corrupt_executable(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            exe = root / "WHPPROBE.EXE"
            exe.write_bytes(b"PE" + b"\x00" * 510)
            with self.assertRaises(ValueError):
                module.package(exe, root / "out", SOURCE, WATCOM)
            self.assertFalse((root / "out").exists())

    def test_reject_symlink_and_invalid_commit(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            exe = root / "WHPPROBE.EXE"
            exe.write_bytes(fixture())
            with self.assertRaises(ValueError):
                module.package(exe, root / "out", "main", WATCOM)
            link = root / "LINK.EXE"
            link.symlink_to(exe)
            with self.assertRaises(ValueError):
                module.package(link, root / "out", SOURCE, WATCOM)

    def test_release_validator(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            exe = root / "WHPPROBE.EXE"
            exe.write_bytes(fixture())
            directory = root / "out"
            tgz, zip_path = module.package(exe, directory, SOURCE, WATCOM)
            paths = publisher.validate(directory, SOURCE, WATCOM)
            self.assertEqual(paths, [tgz, zip_path, directory / "SHA256SUMS"])
            with self.assertRaises(ValueError):
                publisher.validate(directory, SOURCE, "c" * 40)
            with self.assertRaises(ValueError):
                publisher.validate(directory, "a" * 12 + "c" * 28, WATCOM)
            zip_path.write_bytes(zip_path.read_bytes() + b"junk")
            with self.assertRaisesRegex(ValueError, "SHA256SUMS"):
                publisher.validate(directory, SOURCE, WATCOM)

    def test_release_workflow_never_overwrites(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            exe = root / "WHPPROBE.EXE"
            exe.write_bytes(fixture())
            module.package(exe, root / "out", SOURCE, WATCOM)
            paths = publisher.validate(root / "out", SOURCE, WATCOM)
            release = None
            uploads = {}
            operations = []
            tag = f"whpprobe-{SOURCE}"

            def mock_gh(repo, *args, check=True):
                nonlocal release
                self.assertEqual(repo, "owner/repo")
                self.assertEqual(args[:1], ("release",))
                self.assertEqual(args[2], tag)
                command = args[1]
                operations.append(command)
                if command == "view":
                    if release is None:
                        return SimpleNamespace(returncode=1, stdout="")
                    return SimpleNamespace(returncode=0, stdout=json.dumps(release))
                if command == "create":
                    self.assertIsNone(release)
                    self.assertEqual(args[args.index("--target")+1], SOURCE)
                    self.assertIn("--draft", args)
                    self.assertIn("--prerelease", args)
                    release = {"tagName": tag, "isDraft": True, "isPrerelease": True,
                               "targetCommitish": SOURCE, "assets": [], "url": "release-url"}
                elif command == "upload":
                    path = Path(args[3])
                    self.assertNotIn("--clobber", args)
                    self.assertNotIn(path.name, uploads)
                    uploads[path.name] = path.read_bytes()
                    release["assets"].append({"name": path.name})
                elif command == "download":
                    filename = args[args.index("--pattern")+1]
                    directory = Path(args[args.index("--dir")+1])
                    (directory / filename).write_bytes(uploads[filename])
                elif command == "edit":
                    self.assertEqual(len(uploads), 3)
                    release["isDraft"] = False
                else:
                    self.fail(f"unexpected gh invocation {args}")
                return SimpleNamespace(returncode=0, stdout="")

            with patch.object(publisher, "gh", mock_gh), patch.object(
                    publisher, "tag_target", return_value=SOURCE):
                self.assertEqual(publisher.publish("owner/repo", SOURCE, paths), "release-url")
                self.assertEqual(operations.count("create"), 1)
                self.assertEqual(operations.count("upload"), 3)
                self.assertEqual(operations.count("edit"), 1)
                operations.clear()
                publisher.publish("owner/repo", SOURCE, paths)
                self.assertNotIn("create", operations)
                self.assertNotIn("upload", operations)
                self.assertNotIn("edit", operations)
                # Interrupted, matching draft resumes only missing assets.
                release["isDraft"] = True
                release["assets"].pop()
                del uploads[paths[-1].name]
                operations.clear()
                publisher.publish("owner/repo", SOURCE, paths)
                self.assertEqual(operations.count("upload"), 1)
                self.assertEqual(operations.count("edit"), 1)
                # A conflicting prior publication fails closed.
                uploads[paths[0].name] = b"different package"
                with self.assertRaisesRegex(ValueError, "differs"):
                    publisher.publish("owner/repo", SOURCE, paths)



if __name__ == "__main__":
    unittest.main()
