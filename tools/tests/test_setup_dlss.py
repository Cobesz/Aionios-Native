"""Linux DLSS through the sl-ngx NGX provider: provider readiness, build and status."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import types
import unittest
from unittest import mock
import warnings

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "setup"))
import xc3_setup as setup


class DlssLinuxTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.L = types.SimpleNamespace(bin=self.root / "bin", ini=self.root / "nxrt.ini",
                                       data=self.root / "data", zig=self.root / "zig")
        self.L.data.mkdir()
        self.L.zig.write_bytes(b"zig")
        self.args = types.SimpleNamespace(data=str(self.root), app=str(self.root))
        self.lines = []
        self.r = types.SimpleNamespace(log=self.lines.append, raw_progress=lambda *a: None)

    def install_ngx(self):
        d = setup.ngx_dir(self.L)
        d.mkdir(parents=True, exist_ok=True)
        (d / setup.NGX_LINUX_SO).write_bytes(b"provider")
        (d / setup.NGX_MODEL_FILE).write_bytes(b"model")
        (d / setup.NGX_FRAMEGEN_MODEL_FILE).write_bytes(b"framegen model")
        (d / (setup.NGX_LINUX_SO + ".stamp")).write_text(setup._slngx_stamp(), encoding="utf-8")
        return d

    def test_linux_dlss_ready_checks_the_ngx_provider(self):
        self.assertIn(setup.NGX_FILES[setup.NGX_FRAMEGEN_MODEL_FILE][2], setup._slngx_stamp())
        with mock.patch.object(setup, "IS_WIN", False):
            self.assertFalse(setup.dlss_ready(self.L))
            d = self.install_ngx()
            self.assertTrue(setup.dlss_ready(self.L))
            (d / setup.NGX_MODEL_FILE).unlink()
            self.assertFalse(setup.dlss_ready(self.L))
            (d / setup.NGX_MODEL_FILE).write_bytes(b"model")
            (d / setup.NGX_FRAMEGEN_MODEL_FILE).unlink()
            self.assertFalse(setup.dlss_ready(self.L))
            (d / setup.NGX_FRAMEGEN_MODEL_FILE).write_bytes(b"framegen model")
            (d / (setup.NGX_LINUX_SO + ".stamp")).write_text("stale\n", encoding="utf-8")
            self.assertFalse(setup.dlss_ready(self.L))

    def test_windows_dll_check_is_unchanged(self):
        with mock.patch.object(setup, "IS_WIN", True):
            d = setup.dlss_dir(self.L)
            d.mkdir(parents=True, exist_ok=True)
            for n in setup.DLSS_FILES:
                (d / n).write_bytes(b"windows pe")
            self.L.ini.write_text("[dlss]\nframe_gen = 0\n", encoding="utf-8")
            self.assertTrue(setup.dlss_ready(self.L))

    def test_build_sl_ngx_compiles_links_and_installs(self):
        cmds = []

        def fake_fetch(L, local, dest, r, done0, total):
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"x")
            return True

        def fake_run(cmd, r, what, timeout=1800, **kw):
            cmds.append([str(c) for c in cmd])
            if "-shared" in cmd:
                out = Path(cmd[cmd.index("-o") + 1])
                out.write_bytes(b"\x7fELF fake")
            return True

        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "_fetch_ngx_file", side_effect=fake_fetch), \
             mock.patch.object(setup, "_find_libstdcxx", return_value=Path("/usr/lib64/libstdc++.so.6")), \
             mock.patch.object(setup, "_run_fsr_build", side_effect=fake_run):
            self.assertTrue(setup._build_sl_ngx(self.L, self.r))
            self.assertTrue(setup.dlss_ready(self.L))
        d = setup.ngx_dir(self.L)
        self.assertTrue((d / setup.NGX_LINUX_SO).is_file())
        self.assertTrue((d / setup.NGX_MODEL_FILE).is_file())
        self.assertTrue((d / setup.NGX_FRAMEGEN_MODEL_FILE).is_file())
        self.assertTrue((d / "NVIDIA-DLSS-LICENSE.txt").is_file())
        self.assertTrue((d / "sl-ngx.LICENSE").is_file())
        self.assertIn("NVIDIA DLSS SDK", (d / "SOURCE.txt").read_text(encoding="utf-8"))
        self.assertEqual((d / (setup.NGX_LINUX_SO + ".stamp")).read_text(encoding="utf-8"), setup._slngx_stamp())
        compile_cmds = [c for c in cmds if "-c" in c]
        self.assertEqual(len(compile_cmds), 2)
        self.assertTrue(any(c[-3].endswith("sl_ngx.cpp") for c in compile_cmds))
        self.assertTrue(any(c[-3].endswith("presenter.cpp") for c in compile_cmds))
        link = next(c for c in cmds if "-shared" in c)
        self.assertIn("libnvsdk_ngx.a", " ".join(link))
        self.assertTrue(any(x.endswith("exports.map") for x in link))

    def test_build_sl_ngx_stops_when_an_sdk_file_fails(self):
        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "_fetch_ngx_file", return_value=False):
            self.assertFalse(setup._build_sl_ngx(self.L, self.r))
            self.assertFalse(setup.dlss_ready(self.L))

    def test_dlss_command_runs_provider_preparation_on_linux(self):
        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "ensure_dlss", return_value=True), \
             warnings.catch_warnings():
            warnings.simplefilter("ignore", ResourceWarning)
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(setup.cmd_dlss(self.args), setup.EXIT_OK)
        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "ensure_dlss", return_value=False), \
             warnings.catch_warnings():
            warnings.simplefilter("ignore", ResourceWarning)
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(setup.cmd_dlss(self.args), setup.EXIT_FAIL)

    def test_status_reports_ngx_provider_ready_on_linux(self):
        self.L.ini.write_text("[dlss]\nupscaler = dlss\nframe_gen = 0\n", encoding="utf-8")
        with mock.patch.object(setup, "IS_WIN", False):
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(setup.cmd_status(self.args), setup.EXIT_OK)
            self.assertFalse(json.loads(out.getvalue().strip().splitlines()[-1])["dlss"])
            self.install_ngx()
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(setup.cmd_status(self.args), setup.EXIT_OK)
            self.assertTrue(json.loads(out.getvalue().strip().splitlines()[-1])["dlss"])


if __name__ == "__main__":
    unittest.main()
