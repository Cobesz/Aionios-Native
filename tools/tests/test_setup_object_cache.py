"""Reusing recompdata when switching between Proton and native Linux (PR #65)."""
import json
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "setup"))
import xc3_setup as setup


class ObjectCacheTests(unittest.TestCase):
    HEADERS = {"win32": b"\x64\x86" + bytes(18),
               "linux": b"\x7fELF\x02\x01" + bytes(10) + b"\x01\x00\x3e\x00"}

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.layout = setup.Layout(SimpleNamespace(data=str(root)))
        self.layout.include = root / "include"
        src = self.layout.lift / "sdk" / "sample.cpp"
        src.parent.mkdir(parents=True)
        src.write_text("int sample;", encoding="ascii")
        self.obj = self.layout.obj / "sdk" / "sample.o"
        self.manifest = self.layout.obj / setup.OBJ_MANIFEST
        self.state = {"cpu": "fma"}

    def compile(self, platform, expected):
        def fake_zig(args, **kwargs):
            self.obj.write_bytes(self.HEADERS[platform])
            return mock.Mock(returncode=0, stderr="")

        with mock.patch.object(sys, "platform", platform):
            with mock.patch.object(setup.subprocess, "run", side_effect=fake_zig) as calls:
                setup.stage_compile(self.layout, mock.Mock(), self.state, jobs=1)
                self.assertEqual(calls.call_count, expected)
        self.assertEqual(self.obj.read_bytes(), self.HEADERS[platform])
        return self.state["compile"]

    def test_change_build_and_return(self):
        windows = self.compile("win32", 1)
        self.compile("win32", 0)
        linux = self.compile("linux", 1)
        self.assertNotEqual(windows, linux)  # stage_link uses this stamp
        self.compile("linux", 0)
        self.assertEqual(self.compile("win32", 1), windows)

    def test_untagged_manifest_checks_the_object(self):
        for target in ("win32", "linux"):
            self.compile(target, 1)
            for data, expected in ((self.HEADERS[target], 0), (b"?", 1),
                                   (self.HEADERS["linux" if target == "win32" else "win32"], 1)):
                manifest = json.loads(self.manifest.read_text(encoding="utf-8"))
                manifest["key"].pop("platform", None)
                self.manifest.write_text(json.dumps(manifest), encoding="utf-8")
                self.obj.write_bytes(data)
                self.compile(target, expected)

    def test_legacy_stamps_cannot_relabel_windows_objects_as_linux(self):
        self.compile("win32", 1)
        self.manifest.unlink()
        self.state["compile"] = {"cpu": "fma", "zig": setup.zig_sig(self.layout), "lift": None}
        with mock.patch.object(sys, "platform", "linux"):
            setup.seed_obj_manifest(self.layout, mock.Mock(), self.state)
        self.compile("linux", 1)
