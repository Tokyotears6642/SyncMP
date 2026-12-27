"""Local integration tests for .syncpack creation and installation."""

import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from common import SyncError
from packfile import local_meta, verify_archive


SCRIPT = Path(__file__).with_name("syncmp.py")
CLI = [os.environ["SYNCMP_TEST_EXE"]] if os.environ.get("SYNCMP_TEST_EXE") else [sys.executable, str(SCRIPT)]


def resource(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    kind = 0x10 if path.suffix == ".dff" else 0x16
    path.write_bytes(struct.pack("<III", kind, len(data), 0x1803FFFF) + data)


def cli(root, *args, success=True):
    process = subprocess.run([*CLI, "--root", str(root), *map(str, args)],
                             capture_output=True, encoding="utf-8", timeout=20)
    if not success:
        if process.returncode == 0:
            raise AssertionError(f"Comando debía fallar: {args}")
        return process.stderr.strip()
    if process.returncode:
        raise AssertionError(f"{args}: {process.stderr}")
    return json.loads(process.stdout)


class SyncMPTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="syncmp-local-")
        self.addCleanup(self.tmp.cleanup)
        self.base = Path(self.tmp.name)

    def pack(self, version="1.0", payload=b"skin", nick="Alice"):
        source = self.base / f"source-{nick}-{version}"
        for alias in ("default", "street"):
            for extension in (".dff", ".txd"):
                resource(source / "Skins" / f"{alias}{extension}", payload + alias.encode())
        resource(source / "Vehicles" / "sultan.txd", b"texture only")
        archive = self.base / f"{nick}-{version}.syncpack"
        result = cli(self.base, "pack", source, archive, "--nick", nick,
                     "--name", "Pack local", "--author", "Tokyo", "--version", version)
        return archive, result["sha256"]

    def test_local_package_lifecycle_and_rejection(self):
        root = self.base / "local"
        first, digest = self.pack()
        self.assertIn("consent", cli(root, "install", first, success=False))
        self.assertEqual(cli(root, "inspect", first)["sha256"], digest)
        self.assertEqual(cli(root, "install", first, "--consent")["status"], "installed")
        self.assertTrue((root / "Packs" / "Alice" / "Vehicles" / "sultan.txd").is_file())
        self.assertTrue(cli(root, "list")[0]["managed"])
        self.assertEqual(cli(root, "install", first, "--consent")["status"], "unchanged")
        second, _ = self.pack("2.0", b"updated")
        self.assertIn("update", cli(root, "install", second, "--consent", success=False))
        self.assertEqual(cli(root, "install", second, "--consent", "--update")["status"], "updated")
        self.assertIn(b"updated", (root / "Packs" / "Alice" / "Skins" / "street.dff").read_bytes())
        self.assertEqual(cli(root, "remove", "Alice")["status"], "removed")
        self.assertFalse((root / "Packs" / "Alice").exists())

    def test_legacy_origin_is_validated_but_not_activated(self):
        root = self.base / "local"
        first, _ = self.pack()
        self.assertEqual(cli(root, "install", first, "--consent")["status"], "installed")
        metadata_path = root / "Packs" / "Alice" / ".syncmp.json"
        metadata = json.loads(metadata_path.read_text(encoding="utf-8"))
        metadata["origin"] = "https://legacy.invalid|server:7777"
        metadata_path.write_text(json.dumps(metadata), encoding="utf-8")
        self.assertEqual(local_meta(metadata_path.parent)["origin"], metadata["origin"])
        second, _ = self.pack("2.0", b"updated")
        for pack in (first, second):
            self.assertIn("origen", cli(root, "install", pack, "--consent", "--update", success=False))
        self.assertEqual(json.loads(metadata_path.read_text(encoding="utf-8")), metadata)
        self.assertEqual(cli(root, "remove", "Alice")["status"], "removed")
        self.assertEqual(cli(root, "install", second, "--consent")["status"], "installed")
        self.assertNotIn("origin", local_meta(metadata_path.parent))

    def test_archive_validation(self):
        first, _ = self.pack()
        with self.assertRaises(SyncError):
            verify_archive(first.read_bytes(), "0" * 64)
        self.assertIn("invalid choice", cli(self.base, "sync", success=False).lower())


if __name__ == "__main__":
    unittest.main()
