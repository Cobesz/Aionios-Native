"""A lost graphics device: what is known about it is kept, reaches a bug report, and fails a test run."""
import argparse
import contextlib
import io
import os
from pathlib import Path
import re
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "setup"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import settings_smoke
import xc3_setup as setup

LOST = "[ 36.449471 E t1 main] gfx: VK_ERROR_DEVICE_LOST observed at nvn wait_serial; device fault: description '(none)'\n"


class DeviceLossTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name) / "recompdata"
        self.args = argparse.Namespace(data=str(self.data), app=None, out=None, note="")
        self.L = L = setup.Layout(self.args)
        for p in (L.logs, L.bin):
            p.mkdir(parents=True)
        L.ini.write_text("[gfx]\n")
        (self.data / "controls.ini").write_text("[pad]\n")

    def play(self, stamp, text, since=1000.0):
        log = self.L.logs / ("play-%s.log" % stamp)
        log.write_text(text)
        with contextlib.redirect_stdout(io.StringIO()):
            return setup.keep_device_loss(self.L, log, since)

    def card_data(self, ending, when):
        f = self.L.bin / ("xc3_boot_devicelost" + ending)
        f.write_bytes(b"x")
        os.utime(f, (when, when))

    def test_a_good_run_keeps_nothing(self):
        self.assertIsNone(self.play("1", "all fine\n"))
        self.assertFalse((self.data / "device-lost").exists())

    def test_a_loss_is_kept_with_this_runs_data_only(self):
        self.card_data(".txt", 1010)
        self.card_data(".nv-gpudmp", 500)           # from an older loss
        to = self.play("20261226-230853", LOST)
        self.assertEqual(sorted(f.name for f in to.iterdir()),
                         ["controls.ini", "nxrt.ini", "play-20261226-230853.log", "xc3_boot_devicelost.txt"])

    def test_only_the_last_ones_stay(self):
        for i in range(setup.LOSSES_KEPT + 3):
            self.play("%03d" % i, LOST)
        left = sorted(d.name for d in (self.data / "device-lost").iterdir())
        self.assertEqual((len(left), left[-1]), (setup.LOSSES_KEPT, "%03d" % (setup.LOSSES_KEPT + 2)))

    def test_a_bug_report_has_it(self):
        self.play("7", LOST)
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(setup.cmd_report(self.args), setup.EXIT_OK)
        with zipfile.ZipFile(next((self.data / "reports").glob("*.zip"))) as z:
            self.assertIn("device-lost/7/play-7.log", z.namelist())

    def test_a_test_run_fails(self):
        self.assertTrue(any(re.search(rx, LOST, re.M) for rx in settings_smoke.ALWAYS_REJECT))


if __name__ == "__main__":
    unittest.main()
