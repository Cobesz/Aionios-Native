#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""The launcher's update: what counts as newer, and that only the whole, right download is made ready."""
import functools
import hashlib
import http.server
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest import mock
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "setup"))
import self_update as up

NAME = "Aionios-Native-v0.1.140-Windows-x64"


def package(version="0.1.140", extra=(), leave_out=(), top=NAME):
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as z:
        for n in up.NEEDED:
            if n not in leave_out:
                z.writestr("%s/%s" % (top, n), version if n == "version.txt" else "new " + n)
        for n in extra:
            z.writestr(n, "x")
    return buf.getvalue()


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        self.server.asked.append(self.path)


class UpdateTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.app, self.site, self.steps = Path(tmp.name) / "app", Path(tmp.name) / "site", []
        self.app.mkdir()
        self.site.mkdir()
        (self.app / "version.txt").write_text("0.1.139\r\n")
        (self.app / "recomplauncher.json").write_text('{"repo": "someone/some-project"}')
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=self.site))
        self.server.asked = []
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        base = "http://127.0.0.1:%d/" % self.server.server_port
        for name, value in (("API", base + "latest?%s"), ("DOWNLOAD", base + "file.zip?%s%s%s")):
            patch = mock.patch.object(up, name, value)
            patch.start()
            self.addCleanup(patch.stop)
        self.release(package())

    def release(self, data, tag="v0.1.140", name=NAME + ".zip", **asset):
        (self.site / "file.zip").write_bytes(data)
        a = {"name": name, "size": len(data), "digest": "sha256:" + hashlib.sha256(data).hexdigest(), **asset}
        (self.site / "latest").write_text(json.dumps({"tag_name": tag, "assets": [{"name": "other"}, a]}))

    def fetch(self):
        return up.fetch(self.app, lambda f, t: self.steps.append((f, t)))

    def refused(self, words):
        with self.assertRaisesRegex(up.UpdateError, words):
            self.fetch()
        self.assertFalse((self.app / up.FOLDER).exists())

    def test_versions(self):
        self.assertEqual(up.version_of("v0.1.139\n"), (0, 1, 139))
        for bad in ("", None, "0.1", "0.1.1-rc1", "v0.1.x", "../0.1.1"):
            self.assertIsNone(up.version_of(bad), bad)

    def test_what_is_newer(self):
        for tag, newer in (("v0.1.140", True), ("v0.1.139", False), ("v0.1.99", False), ("v0.2.0", True), ("v0.1.1000", True)):
            self.release(b"x", tag=tag)
            got = up.check(self.app)
            self.assertEqual((got["newer"], got["latest"], got["current"]), (newer, tag[1:], "0.1.139"))
            self.assertEqual(got["page"], "https://github.com/someone/some-project/releases/tag/" + tag)

    def test_makes_it_ready(self):
        self.assertEqual(self.fetch(), "0.1.140")
        room = self.app / up.FOLDER
        self.assertEqual(sorted(p.name for p in room.iterdir()), ["READY", "new"])
        self.assertEqual((room / "new/engine/xc3_setup.py").read_text(), "new engine/xc3_setup.py")
        self.assertEqual((self.app / "version.txt").read_text().strip(), "0.1.139")      # nothing in place yet
        self.assertEqual(self.steps, sorted(self.steps, key=lambda s: s[0]))
        self.assertEqual(self.fetch(), "0.1.140")                                         # again over the first

    def test_nothing_newer(self):
        self.release(package(), tag="v0.1.139")
        self.assertIsNone(self.fetch())
        self.assertFalse((self.app / up.FOLDER).exists())

    def test_a_damaged_download(self):
        good = package()
        for wrong in (good[:-9], good + b"more", good[:50] + b"X" + good[51:]):
            self.release(good)
            (self.site / "file.zip").write_bytes(wrong)
            self.refused("checksum")

    def test_without_a_checksum_nothing_is_fetched(self):
        for asset in ({"digest": None}, {"digest": "md5:00"}, {"size": 0}, {"size": up.SIZE_LIMIT + 1}, {"name": "Iris.zip"}):
            self.release(package(), **asset)
            self.server.asked.clear()
            self.refused("release page")
            self.assertFalse([p for p in self.server.asked if "file" in p])

    def test_wrong_contents(self):
        self.release(package("0.1.138"))
        self.refused("complete release")
        self.release(package(leave_out=["Aionios.exe"]))
        self.refused("complete release")
        self.release(b"not a zip")
        self.refused("could not be fetched")
        self.release(package(extra=["elsewhere/a.txt"]))
        self.refused("laid out")
        for bad in ("/../../evil.txt", "/recompdata/save/bf3game00.sav", "/C:/evil.txt", "/a\\..\\..\\evil.txt", "//evil.txt"):
            with self.subTest(bad):
                info = zipfile.ZipInfo("x")
                info.filename = NAME + bad
                self.release(package(extra=[info]))
                with self.assertRaises(up.UpdateError):
                    self.fetch()
                self.assertFalse((self.app / up.FOLDER).exists())
                self.assertEqual(sorted(p.name for p in self.app.iterdir()), ["recomplauncher.json", "version.txt"])

    def test_the_files_of_a_cut_off_update_are_kept(self):
        keep = self.app / up.FOLDER / "old" / "Aionios.exe"
        keep.parent.mkdir(parents=True)
        keep.write_text("the only copy")
        with self.assertRaisesRegex(up.UpdateError, "cut off"):
            self.fetch()
        self.assertTrue(keep.is_file())
        (self.app / up.FOLDER / "swapped").write_text("0.1.139")                          # that one was finished
        self.assertEqual(self.fetch(), "0.1.140")

    def test_the_engine_finds_it_as_the_packaged_python_runs_it(self):
        engine = Path(up.__file__).with_name("xc3_setup.py")
        for cmd in ("update-check", "update-fetch"):
            got = subprocess.run([sys.executable, "-I", str(engine), cmd, "--data", str(self.app / "data"), "--app", str(self.site)],
                                 capture_output=True, text=True)
            self.assertEqual(got.returncode, 1, got.stderr)
            self.assertIn("not an unpacked release", got.stdout)

    def test_offline_or_no_release_folder(self):
        with mock.patch.object(up, "API", "http://127.0.0.1:9/%s"):
            self.refused("could not be asked")
        (self.site / "latest").write_text("<html>")
        self.refused("could not be asked")
        (self.site / "latest").write_text("[]")
        self.refused("names no release")
        (self.app / "version.txt").unlink()
        self.refused("not an unpacked release")


if __name__ == "__main__":
    unittest.main()
