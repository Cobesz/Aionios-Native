"""Linux has no native Streamline/DLSS runtime: never report ready, fail the dlss command, and report status false."""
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
        self.L = types.SimpleNamespace(bin=self.root / "bin", ini=self.root / "nxrt.ini")
        d = setup.dlss_dir(self.L)
        d.mkdir(parents=True)
        for name in setup.DLSS_FILES:
            (d / name).write_bytes(b"windows pe")
        for name in setup.DLSSG_FILES:
            (d / name).write_bytes(b"windows pe")
        self.args = types.SimpleNamespace(data=str(self.root), app=str(self.root))

    def test_hand_copied_windows_dlls_never_report_ready_on_linux(self):
        self.L.ini.write_text("[dlss]\nupscaler = dlss\nframe_gen = 1\n", encoding="utf-8")
        with mock.patch.object(setup, "IS_WIN", False):
            self.assertFalse(setup.dlss_ready(self.L))
        with mock.patch.object(setup, "IS_WIN", True):
            self.assertTrue(setup.dlss_ready(self.L))

    def test_dlss_command_fails_with_an_error_on_linux(self):
        out = io.StringIO()
        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "ensure_dlss", side_effect=AssertionError("Linux must not try to download DLSS")), \
             warnings.catch_warnings():
            warnings.simplefilter("ignore", ResourceWarning)   # Reporter keeps its log file open until process exit
            with contextlib.redirect_stdout(out):
                code = setup.cmd_dlss(self.args)
        self.assertEqual(code, setup.EXIT_FAIL)
        self.assertIn("error: NVIDIA DLSS is only available on Windows", out.getvalue())
        log = (self.root / "logs" / "setup.log").read_text(encoding="utf-8")
        self.assertIn("error: NVIDIA DLSS is only available on Windows", log)

    def test_status_reports_dlss_false_on_linux_even_with_windows_dlls(self):
        self.L.ini.write_text("[dlss]\nupscaler = dlss\nframe_gen = 1\n", encoding="utf-8")
        out = io.StringIO()
        with mock.patch.object(setup, "IS_WIN", False):
            with contextlib.redirect_stdout(out):
                code = setup.cmd_status(self.args)
        self.assertEqual(code, setup.EXIT_OK)
        status = json.loads(out.getvalue().strip().splitlines()[-1])
        self.assertFalse(status["dlss"])


if __name__ == "__main__":
    unittest.main()
