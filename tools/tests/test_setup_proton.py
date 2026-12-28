"""Windows setup under Wine shares game data with the Linux build (PR #65)."""
import io
import json
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "setup"))
import xc3_setup as setup


class ProtonCompilerTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "game & data"
        self.tools = self.root / "cache" / "tools"
        self.win = self.tools / ("zig-" + setup.ZIG_VERSION) / "zig.exe"
        self.win.parent.mkdir(parents=True)
        self.native = self.win.with_name("zig")
        self.private = self.tools / ("zig-proton-" + setup.ZIG_VERSION) / "zig"
        wine = mock.patch.object(setup, "linux_wine", return_value=True)
        self.wine = wine.start()
        self.addCleanup(wine.stop)

    def test_only_managed_windows_zig_under_linux_wine(self):
        self.native.touch()
        self.assertIsNone(setup.proton_zig(self.native))
        self.assertIsNone(setup.proton_zig(self.root / "tools" / "zig" / "zig.exe"))
        self.assertIsNone(setup.proton_zig(self.root / "custom" / "zig.exe"))
        self.wine.return_value = False
        self.assertIsNone(setup.proton_zig(self.win, True))

    def test_native_cache_then_private_then_offline_windows(self):
        self.win.touch()
        self.assertIsNone(setup.proton_zig(self.win))
        self.assertEqual(setup.proton_zig(self.win, True), self.private)
        self.private.parent.mkdir()
        self.private.touch()
        self.assertEqual(setup.proton_zig(self.win), self.private)
        self.native.touch()
        self.assertEqual(setup.proton_zig(self.win), self.native)
        with mock.patch.object(setup, "download_zig") as download:
            setup.ensure_zig(SimpleNamespace(zig=self.win), mock.Mock(), True)
            download.assert_not_called()

    def test_no_fetch_without_permission_or_unpack_before_checksum(self):
        layout = SimpleNamespace(zig=self.win)
        with mock.patch("urllib.request.urlopen", return_value=io.BytesIO(b"wrong")) as fetch, \
                mock.patch.object(setup, "host_command") as launch:
            with self.assertRaisesRegex(RuntimeError, "fetch-zig"):
                setup.ensure_zig(layout, mock.Mock(), False)
            fetch.assert_not_called()
            with self.assertRaisesRegex(RuntimeError, "checksum"):
                setup.ensure_zig(layout, mock.Mock(), True)
            deps = json.loads(Path(setup.__file__).with_name("deps.lock.json").read_text(encoding="utf-8"))
            pin = next(s for s in deps["sources"] if s["name"] == "zig-proton")
            self.assertEqual(fetch.call_args.args[0].full_url, pin["url"])
            launch.assert_not_called()
            self.assertFalse(self.private.exists())

    def test_windows_target_and_paths_pass_as_distinct_arguments(self):
        def mapped(p):
            return "/linux/" + Path(p).name

        flags = ["c++", "-target", "x86_64-windows-gnu", "-O1", "-include"]
        cmd = [self.win, *flags, self.root / "api.h", "-I" + str(self.root),
               "@" + str(self.root / "objects.rsp"), "-o" + str(self.root / "out file.o")]
        with mock.patch.object(setup, "unix_path", side_effect=mapped), \
                mock.patch.object(setup, "host_command") as launch:
            setup.host_zig(self.native, cmd)
        self.assertEqual(launch.call_args.args[1], ["/linux/zig", *flags, "/linux/api.h",
                         "-I/linux/game & data", "@/linux/objects.rsp", "-o/linux/out file.o"])

    def test_link_propagates_host_failure(self):
        self.native.touch()
        reporter = mock.Mock()
        failure = SimpleNamespace(returncode=1, stderr="link failed")
        with mock.patch.object(setup, "host_zig", return_value=failure):
            self.assertEqual(setup.run([self.win, "c++"], reporter), 1)
        reporter.log.assert_called_once_with("link failed")
