# SPDX-License-Identifier: GPL-3.0-or-later
"""Linux AppImage packaging and RecompLauncher manifest contracts."""
import json
from pathlib import Path
import sys
import tempfile
import types
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "setup"))
import xc3_setup as setup


class RecompLauncherManifestTests(unittest.TestCase):
    def setUp(self):
        self.m = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))

    def test_programs_cover_windows_and_linux(self):
        for section in ("prepare", "start"):
            programs = self.m[section]["program"]
            self.assertIn("Aionios.exe", programs)
            self.assertIn("Aionios", programs)
            self.assertTrue(any(p.endswith(".AppImage") for p in programs), programs)
        self.assertEqual(self.m["start"].get("opens"), "game")

    def test_prepare_marker_and_zig_option(self):
        self.assertEqual(self.m["prepare"]["done"], ["{data}/prepare.done"])
        self.assertTrue(self.m["prepare"]["keeps_copy"])
        zig = self.m["prepare"]["options"][0]
        self.assertEqual(zig["args"], ["--fetch-zig"])
        self.assertTrue({"windows", "linux"} <= set(zig["os"]))

    def test_linux_system_requirement(self):
        linux = self.m["system"]["linux"]
        self.assertEqual(linux["glibc"], "2.35")
        self.assertEqual(linux["graphics"]["vulkan"], "1.3")

    def test_windows_system_requirement_stays(self):
        win = self.m["system"]["windows"]
        self.assertEqual(win["version"], "10")
        self.assertEqual(win["graphics"]["vulkan"], "1.3")

    def test_linux_appdir_glue_files_exist(self):
        self.assertTrue((ROOT / "tools" / "build" / "linux" / "Aionios").is_file())
        self.assertTrue((ROOT / "tools" / "build" / "linux" / "AppRun").is_file())
        src = (ROOT / "tools" / "build" / "build-linux.py").read_text(encoding="utf-8")
        self.assertIn('appdir / "recomplauncher.json"', src)
        self.assertIn('appdir / "Aionios"', src)
        for name in ("self_update.py", "ffmpeg_cache.py", "pipeline_seed.py", "pipelines.seed"):
            self.assertIn('"%s"' % name, src)
        self.assertIn('"xc3_boot.res"', src)
        app_run = (ROOT / "tools" / "build" / "linux" / "AppRun").read_text(encoding="utf-8")
        self.assertIn("fsr", app_run)


class PrepareDoneMarkerTests(unittest.TestCase):
    def make_layout(self, tmp):
        return types.SimpleNamespace(
            data=tmp,
            done_marker=tmp / "prepare.done",
            exe=tmp / "bin" / "xc3_boot",
            ini=tmp / "nxrt.ini",
        )

    def test_marker_written_atomically_only_when_outputs_exist(self):
        with tempfile.TemporaryDirectory() as t:
            tmp = Path(t)
            L = self.make_layout(tmp)
            state = {"complete": {"recipe": 3, "runtime": "x:1", "lifter": "y"}, "game": {"key": {"build_id": "abc", "size": 7}}}
            with self.assertRaises(RuntimeError):
                setup.publish_prepare_done(L, state)
            self.assertFalse(L.done_marker.exists())
            L.exe.parent.mkdir(parents=True)
            L.exe.write_bytes(b"exe")
            L.ini.write_text("[x]\n", encoding="utf-8")
            setup.publish_prepare_done(L, state)
            raw = L.done_marker.read_text(encoding="utf-8")
            payload = json.loads(raw)
            self.assertEqual(payload["schema"], 1)
            self.assertEqual(payload["recipe"], state["complete"])
            self.assertEqual(payload["build_id"], "abc")
            self.assertEqual(payload["size"], 7)
            self.assertFalse(L.done_marker.with_name("prepare.done.tmp").exists())

    def test_marker_rejects_incomplete_state(self):
        with tempfile.TemporaryDirectory() as t:
            tmp = Path(t)
            L = self.make_layout(tmp)
            L.exe.parent.mkdir(parents=True)
            L.exe.write_bytes(b"exe")
            L.ini.write_text("[x]\n", encoding="utf-8")
            with self.assertRaises(RuntimeError):
                setup.publish_prepare_done(L, {"complete": None})
            self.assertFalse(L.done_marker.exists())


if __name__ == "__main__":
    unittest.main()
