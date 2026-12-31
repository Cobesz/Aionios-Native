"""AMD's FSR files: fetched once, checked, and never left half there."""
import functools
import hashlib
import http.server
from pathlib import Path
import sys
import tempfile
import threading
import types
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "setup"))
import xc3_setup as setup

FILES = {"loader.dll": ("bin/loader.dll", b"loader" * 50), "upscaler.dll": ("bin/upscaler.dll", b"upscaler" * 9000)}


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        self.server.asked.append(self.path)


class FsrDownloadTests(unittest.TestCase):
    """The Windows download path: fetched once, checked, and never left half there."""

    def setUp(self):
        win = mock.patch.object(setup, "IS_WIN", True)
        win.start()
        self.addCleanup(win.stop)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.site, self.lines = Path(tmp.name) / "site", []
        for path, data in FILES.values():
            (self.site / path).parent.mkdir(parents=True, exist_ok=True)
            (self.site / path).write_bytes(data)
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=self.site))
        self.server.asked = []
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        self.L = types.SimpleNamespace(bin=Path(tmp.name) / "bin", ini=Path(tmp.name) / "nxrt.ini")
        self.r = types.SimpleNamespace(log=self.lines.append, raw_progress=lambda *a: None)
        table = {n: (p, len(d), hashlib.sha256(d).hexdigest()) for n, (p, d) in FILES.items()}
        for name, value in (("FSR_FILES", table), ("FSR_URL", "http://127.0.0.1:%d/" % self.server.server_port), ("IS_WIN", True)):
            patch = mock.patch.object(setup, name, value)
            patch.start()
            self.addCleanup(patch.stop)

    def there(self):
        return sorted(f.name for f in setup.fsr_dir(self.L).iterdir())

    def test_fetches_once(self):
        self.assertFalse(setup.fsr_ready(self.L))
        self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertTrue(setup.fsr_ready(self.L))
        self.assertEqual(self.there(), ["SOURCE.txt", "loader.dll", "upscaler.dll"])
        self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(len(self.server.asked), 2)

    def test_a_damaged_file_is_fetched_again(self):
        setup.ensure_fsr(self.L, self.r)
        (setup.fsr_dir(self.L) / "loader.dll").write_bytes(b"cut short")
        self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual((setup.fsr_dir(self.L) / "loader.dll").read_bytes(), FILES["loader.dll"][1])
        self.assertEqual(self.server.asked[2:], ["/bin/loader.dll"])

    def test_a_wrong_file_is_refused(self):
        for wrong in (b"upscalex" * 9000, b"short", b"upscaler" * 9001):
            with self.subTest(size=len(wrong)):
                (self.site / "bin/upscaler.dll").write_bytes(wrong)
                self.assertFalse(setup.ensure_fsr(self.L, self.r))
                self.assertFalse(setup.fsr_ready(self.L))
                self.assertEqual(self.there(), ["loader.dll"])
        self.assertIn("does not match its checksum", self.lines[-1])

    def test_not_there_or_offline(self):
        (self.site / "bin/upscaler.dll").unlink()
        self.assertFalse(setup.ensure_fsr(self.L, self.r))
        with mock.patch.object(setup, "FSR_URL", "http://127.0.0.1:9/"):
            self.assertFalse(setup.ensure_fsr(self.L, self.r))
        self.assertIn("could not be downloaded", self.lines[-1])

    def test_which_choices_want_it(self):
        for word, want in (("fsr", True), ("fsr3", True), ("FSR4", True), ("dlss", False), ("taau", False), ("", False)):
            self.L.ini.write_text("[dlss]\nupscaler = %s\n" % word, encoding="utf-8")
            self.assertEqual(setup.wants_fsr(self.L), want, word)

    def test_unified_fsr_prepares_the_fsr4_provider(self):
        for word, want in (("fsr", True), ("FSR", True), ("fsr4", True), ("fsr3", False), ("taau", False)):
            self.L.ini.write_text("[dlss]\nupscaler = %s\n" % word, encoding="utf-8")
            self.assertEqual(setup.wants_fsr4(self.L), want, word)
        for word, want_fg, want_fsr4 in (("fsr", True, True), ("fsr4", True, True), ("fsr3", True, False), ("0", False, False)):
            self.L.ini.write_text("[dlss]\nframe_gen = %s\n" % word, encoding="utf-8")
            self.assertEqual(setup.wants_fsr_framegen(self.L), want_fg, word)
            self.assertEqual(setup.wants_fsr4_framegen(self.L), want_fsr4, word)

    def test_custom_fsr_dll_needs_no_download(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\n[upscale]\nfsr_dll = C:/missing/custom.dll\n", encoding="utf-8")
        self.assertTrue(setup.fsr_ready(self.L))
        self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(self.server.asked, [])
        self.assertIn("fsr_dll is set", self.lines[-1])


class FsrLinuxTests(unittest.TestCase):
    """Linux: FSR 3.1 is linked into the runtime; FSR 4 is built on demand from AMD's DLL with fsr4up-vk."""

    def setUp(self):
        win = mock.patch.object(setup, "IS_WIN", False)
        win.start()
        self.addCleanup(win.stop)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.site = root / "site"
        self.files = {
            "amd_fidelityfx_upscaler_vk.dll": ("signedbin/amd_fidelityfx_upscaler_vk.dll", b"dll" * 900),
            "amd_fidelityfx.license.md": ("docs/license.md", b"MIT license text"),
        }
        for path, data in self.files.values():
            (self.site / path).parent.mkdir(parents=True, exist_ok=True)
            (self.site / path).write_bytes(data)
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=self.site))
        self.server.asked = []
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        self.lines = []
        self.r = types.SimpleNamespace(log=self.lines.append, raw_progress=lambda *a: None)
        self.L = types.SimpleNamespace(bin=root / "bin", ini=root / "nxrt.ini", data=root / "data", zig=root / "zig")
        self.L.data.mkdir()
        self.L.zig.write_bytes(b"zig")
        table = {n: (p, len(d), hashlib.sha256(d).hexdigest()) for n, (p, d) in self.files.items()}
        for name, value in (("FSR_FILES", table), ("FSR_URL", "http://127.0.0.1:%d/" % self.server.server_port)):
            patch = mock.patch.object(setup, name, value)
            patch.start()
            self.addCleanup(patch.stop)

    def source(self):
        src = Path(tempfile.mkdtemp(dir=str(self.L.data)))
        (src / "src").mkdir()
        (src / "src" / "fsr4up.cpp").write_text("int main() { return 0; }\n", encoding="utf-8")
        (src / "src" / "assets.S").write_text(".section .rodata\n", encoding="utf-8")
        (src / "tools").mkdir()
        (src / "tools" / "setup.py").write_text("", encoding="utf-8")
        return src

    def test_fsr3_is_built_in_and_downloads_nothing(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr3\n", encoding="utf-8")
        self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(self.server.asked, [])
        self.assertTrue(setup.fsr_ready(self.L))
        self.assertIn("built into the Linux runtime", self.lines[-1])

    def test_unified_fsr_builds_the_fsr4_library_on_linux(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr\n", encoding="utf-8")
        src = self.source()
        cmds = []

        def fake_run(cmd, r, what, timeout=1800):
            cmds.append([str(c) for c in cmd])
            if "-shared" in cmds[-1]:
                Path(cmds[-1][cmds[-1].index("-o") + 1]).write_bytes(b"\x7fELF" + b"\0" * 12)
            return True

        with mock.patch.object(setup, "_fsr4up_source", return_value=src), \
             mock.patch.object(setup, "_run_fsr_build", side_effect=fake_run):
            self.assertFalse(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
            self.assertTrue(setup.fsr_ready(self.L))
        self.assertTrue((setup.fsr_dir(self.L) / setup.FSR_LINUX_SO).is_file())
        self.assertIn("--dll", cmds[0])

    def test_fsr4_downloads_amd_files_and_builds_the_linux_library(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\n", encoding="utf-8")
        src = self.source()
        cmds = []

        def fake_run(cmd, r, what, timeout=1800):
            cmds.append([str(c) for c in cmd])
            if "-shared" in cmds[-1]:
                out = Path(cmds[-1][cmds[-1].index("-o") + 1])
                out.write_bytes(b"\x7fELF" + b"\0" * 12)
            return True

        with mock.patch.object(setup, "_fsr4up_source", return_value=src), \
             mock.patch.object(setup, "_run_fsr_build", side_effect=fake_run):
            self.assertFalse(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
            self.assertTrue(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(sorted(self.server.asked),
                         ["/docs/license.md", "/signedbin/amd_fidelityfx_upscaler_vk.dll"])
        self.assertEqual(len(cmds), 4)
        self.assertIn("--dll", cmds[0])
        self.assertIn("--out", cmds[0])
        self.assertIn("-shared", cmds[-1])
        self.assertIn("x86_64-linux-gnu.2.28", cmds[-1])
        lib = setup.fsr_dir(self.L) / setup.FSR_LINUX_SO
        self.assertTrue(lib.is_file())
        self.assertEqual((lib.with_name(lib.name + ".stamp")).read_text(encoding="utf-8"), setup._fsr4up_stamp())

    def test_fsr4_bad_dll_is_refused_and_not_marked_ready(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\n", encoding="utf-8")
        (self.site / "signedbin/amd_fidelityfx_upscaler_vk.dll").write_bytes(b"wrong")
        with mock.patch.object(setup, "_fsr4up_source", return_value=self.source()):
            self.assertFalse(setup.ensure_fsr(self.L, self.r))
        self.assertFalse(setup.fsr_ready(self.L))
        self.assertIn("does not match its checksum", self.lines[-1])

    def test_custom_fsr_dll_skips_linux_build_even_when_missing(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\n[upscale]\nfsr_dll = /missing/custom.so\n", encoding="utf-8")
        with mock.patch.object(setup, "_run_fsr_build", side_effect=AssertionError("must not build")):
            self.assertTrue(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(self.server.asked, [])
        self.assertEqual(self.lines[-1], "fsr: [upscale] fsr_dll is set; using the configured FSR library and preparing none")



class FsrSelectionTests(unittest.TestCase):
    """FSR frame generation and upscaling choose different AMD files; Linux builds FSR 4 frame generation on demand."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.L = types.SimpleNamespace(bin=self.tmp / "data" / "bin", data=self.tmp / "data", ini=self.tmp / "nxrt.ini",
                                       zig=self.tmp / "zig")
        (self.tmp / "data").mkdir()
        self.lines = []
        self.r = types.SimpleNamespace(log=self.lines.append, raw_progress=lambda *a: None)
        self.table = {
            "amd_fidelityfx_loader_vk.dll": ("signedbin/loader.dll", 6, "a" * 64),
            "amd_fidelityfx_upscaler_vk.dll": ("signedbin/upscaler.dll", 8, "b" * 64),
            "amd_fidelityfx_framegeneration_vk.dll": ("signedbin/framegen.dll", 9, "c" * 64),
            "amd_fidelityfx.license.md": ("docs/license.md", 7, "d" * 64),
        }
        self.patch = mock.patch.object(setup, "FSR_FILES", self.table)
        self.patch.start()
        self.addCleanup(self.patch.stop)

    def test_frame_gen_selects_only_the_framegen_files_on_windows(self):
        self.L.ini.write_text("[dlss]\nupscaler = taau\nframe_gen = fsr4\n", encoding="utf-8")
        got = []
        def fake_fetch(name, dest, r, done0, total):
            got.append(name)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"x")
            return True
        with mock.patch.object(setup, "IS_WIN", True), mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch):
            self.assertFalse(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
            self.assertTrue(setup.fsr_ready(self.L))
        self.assertEqual(set(got), {"amd_fidelityfx_framegeneration_vk.dll", "amd_fidelityfx.license.md"})
        self.assertTrue((setup.fsr_dir(self.L) / "amd_fidelityfx_framegeneration_vk.dll").is_file())
        self.assertFalse((setup.fsr_dir(self.L) / "amd_fidelityfx_loader_vk.dll").is_file())

    def test_upscaler_selects_only_the_upscaler_files_on_windows(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr3\nframe_gen = 0\n", encoding="utf-8")
        got = []
        def fake_fetch(name, dest, r, done0, total):
            got.append(name)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"x")
            return True
        with mock.patch.object(setup, "IS_WIN", True), mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch):
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(set(got), {"amd_fidelityfx_loader_vk.dll", "amd_fidelityfx_upscaler_vk.dll", "amd_fidelityfx.license.md"})

    def test_linux_fsr3_framegen_is_built_in(self):
        self.L.ini.write_text("[dlss]\nupscaler = taau\nframe_gen = fsr3\n", encoding="utf-8")
        with mock.patch.object(setup, "IS_WIN", False):
            self.assertTrue(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertIn("built into the Linux runtime", self.lines[-1])

    def test_linux_fsr4_framegen_downloads_and_builds_the_library(self):
        self.L.ini.write_text("[dlss]\nupscaler = taau\nframe_gen = fsr4\n", encoding="utf-8")
        self.L.zig.write_text("zig", encoding="utf-8")
        src = self.tmp / "fsr4fg-vk"
        (src / "src").mkdir(parents=True)
        (src / "tools").mkdir()
        (src / "third_party" / "amd-fidelityfx-api").mkdir(parents=True)
        (src / "third_party" / "vulkan-headers" / "include").mkdir(parents=True)
        (src / "src" / "fsr4fg.cpp").write_text("int main() { return 0; }\n", encoding="utf-8")
        (src / "src" / "assets.S").write_text("", encoding="utf-8")
        (src / "tools" / "setup.py").write_text("", encoding="utf-8")
        (src / "THIRD_PARTY_NOTICES.md").write_text("notices", encoding="utf-8")
        cmds = []
        def fake_fetch(name, dest, r, done0, total):
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"dll" if name.endswith(".dll") else b"license")
            return True
        def fake_run(cmd, r, what, timeout=1800):
            cmds.append([str(c) for c in cmd])
            if "--out" in cmd:
                out = Path(cmd[cmd.index("--out") + 1])
                out.mkdir(parents=True, exist_ok=True)
            elif "-o" in cmd:
                out = Path(cmd[cmd.index("-o") + 1])
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(b"\x7fELF fake shared library" if "-shared" in [str(c) for c in cmd] else b"obj")
            return True
        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "_fsr4fg_source", return_value=src), \
             mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch), \
             mock.patch.object(setup, "_run_fsr_build", side_effect=fake_run):
            self.assertFalse(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
            self.assertTrue(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        lib = setup.fsr_dir(self.L) / setup.FSR_FRAMEGEN_LINUX_SO
        self.assertTrue(lib.is_file())
        self.assertEqual((lib.with_name(lib.name + ".stamp")).read_text(encoding="utf-8"), setup._fsr4fg_stamp())
        self.assertIn("fsr4fg-vk", (setup.fsr_dir(self.L) / "SOURCE.txt").read_text(encoding="utf-8"))
        self.assertTrue((setup.fsr_dir(self.L) / "amd_fidelityfx_framegen.notices.md").is_file())
        compile_cmd = next(c for c in cmds if any(x.endswith("fsr4fg.cpp") for x in c))
        self.assertIn("-ffp-contract=off", compile_cmd)
        self.assertIn(str(src / "third_party" / "vulkan-headers" / "include"), compile_cmd)

    def test_linux_fsr4_framegen_bad_dll_or_missing_source_fails(self):
        self.L.ini.write_text("[dlss]\nupscaler = taau\nframe_gen = fsr4\n", encoding="utf-8")
        with mock.patch.object(setup, "IS_WIN", False), mock.patch.object(setup, "_fsr4fg_source", return_value=None):
            self.L.zig.write_text("zig", encoding="utf-8")
            self.assertFalse(setup.ensure_fsr(self.L, self.r))
        self.assertIn("no fsr4fg-vk source", self.lines[-1])
        self.assertFalse(setup.fsr_ready(self.L))

    def test_which_choices_want_frame_generation(self):
        for word, want in (("fsr", True), ("fsr3", True), ("fsr4", True), ("FSR", True), ("FSR3", True), ("0", False), ("1", False), ("dynamic", False)):
            self.L.ini.write_text("[dlss]\nframe_gen = %s\n" % word, encoding="utf-8")
            self.assertEqual(setup.wants_fsr_framegen(self.L), want, word)
        for word, want in (("fsr", True), ("fsr4", True), ("fsr3", False), ("0", False)):
            self.L.ini.write_text("[dlss]\nframe_gen = %s\n" % word, encoding="utf-8")
            self.assertEqual(setup.wants_fsr4_framegen(self.L), want, word)
class UnifiedFsrSelectionTests(unittest.TestCase):
    """Upscaling and frame generation prepare independently, including both FSR 4 options together."""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.tmp = root
        self.L = types.SimpleNamespace(bin=root / "data" / "bin", data=root / "data", ini=root / "nxrt.ini",
                                       zig=root / "zig")
        self.L.data.mkdir()
        self.L.zig.write_text("zig", encoding="utf-8")
        self.lines = []
        self.r = types.SimpleNamespace(log=self.lines.append, raw_progress=lambda *a: None)
        self.table = {
            "amd_fidelityfx_loader_vk.dll": ("signedbin/loader.dll", 6, "a" * 64),
            "amd_fidelityfx_upscaler_vk.dll": ("signedbin/upscaler.dll", 8, "b" * 64),
            "amd_fidelityfx_framegeneration_vk.dll": ("signedbin/framegen.dll", 9, "c" * 64),
            "amd_fidelityfx.license.md": ("docs/license.md", 7, "d" * 64),
        }
        for name, value in (("FSR_FILES", self.table), ("IS_WIN", True)):
            patch = mock.patch.object(setup, name, value)
            patch.start()
            self.addCleanup(patch.stop)

    def local_source(self, name, file_name):
        src = self.tmp / name
        (src / "src").mkdir(parents=True)
        (src / "tools").mkdir()
        (src / "third_party" / "amd-fidelityfx-api").mkdir(parents=True)
        (src / "third_party" / "vulkan-headers" / "include").mkdir(parents=True)
        (src / "src" / file_name).write_text("int main() { return 0; }\n", encoding="utf-8")
        (src / "src" / "assets.S").write_text("", encoding="utf-8")
        (src / "tools" / "setup.py").write_text("", encoding="utf-8")
        (src / "THIRD_PARTY_NOTICES.md").write_text("notices", encoding="utf-8")
        return src

    def test_windows_both_fsr4_options_download_both_dlls(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\nframe_gen = fsr4\n", encoding="utf-8")
        got = []
        def fake_fetch(name, dest, r, done0, total):
            got.append(name)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"x")
            return True
        with mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch):
            self.assertFalse(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
            self.assertTrue(setup.fsr_ready(self.L))
        self.assertEqual(set(got), {"amd_fidelityfx_loader_vk.dll", "amd_fidelityfx_upscaler_vk.dll",
                                    "amd_fidelityfx_framegeneration_vk.dll", "amd_fidelityfx.license.md"})

    def test_windows_unified_fsr_downloads_both_dlls(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr\nframe_gen = fsr\n", encoding="utf-8")
        got = []
        def fake_fetch(name, dest, r, done0, total):
            got.append(name)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"x")
            return True
        with mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch):
            self.assertFalse(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
            self.assertTrue(setup.fsr_ready(self.L))
        self.assertEqual(set(got), {"amd_fidelityfx_loader_vk.dll", "amd_fidelityfx_upscaler_vk.dll",
                                    "amd_fidelityfx_framegeneration_vk.dll", "amd_fidelityfx.license.md"})

    def test_windows_custom_upscaler_dll_does_not_suppress_framegen(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\nframe_gen = fsr4\n"
                              "[upscale]\nfsr_dll = C:/missing/up.dll\n", encoding="utf-8")
        got = []
        def fake_fetch(name, dest, r, done0, total):
            got.append(name)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"x")
            return True
        with mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch):
            self.assertTrue(setup._fsr_upscale_available(self.L))
            self.assertFalse(setup._fsr_framegen_available(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(set(got), {"amd_fidelityfx_framegeneration_vk.dll", "amd_fidelityfx.license.md"})
        self.assertTrue(setup.fsr_ready(self.L))

    def test_linux_both_fsr4_options_build_both_libraries(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\nframe_gen = fsr4\n", encoding="utf-8")
        up = self.local_source("fsr4up-vk", "fsr4up.cpp")
        fg = self.local_source("fsr4fg-vk", "fsr4fg.cpp")
        cmds = []
        def fake_fetch(name, dest, r, done0, total):
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"dll" if name.endswith(".dll") else b"license")
            return True
        def fake_run(cmd, r, what, timeout=1800):
            cmds.append([str(c) for c in cmd])
            if "--out" in cmd:
                out = Path(cmd[cmd.index("--out") + 1])
                out.mkdir(parents=True, exist_ok=True)
            elif "-shared" in [str(c) for c in cmd]:
                out = Path(cmd[cmd.index("-o") + 1])
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(b"\x7fELF fake")
            return True
        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "_fsr4up_source", return_value=up), \
             mock.patch.object(setup, "_fsr4fg_source", return_value=fg), \
             mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch), \
             mock.patch.object(setup, "_run_fsr_build", side_effect=fake_run):
            self.assertFalse(setup.fsr_ready(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
            self.assertTrue(setup.fsr_ready(self.L))
            self.assertTrue(setup._fsr_upscale_available(self.L))
            self.assertTrue(setup._fsr_framegen_available(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertTrue((setup.fsr_dir(self.L) / setup.FSR_LINUX_SO).is_file())
        self.assertTrue((setup.fsr_dir(self.L) / setup.FSR_FRAMEGEN_LINUX_SO).is_file())
        source = (setup.fsr_dir(self.L) / "SOURCE.txt").read_text(encoding="utf-8")
        self.assertIn("fsr4up-vk", source)
        self.assertIn("fsr4fg-vk", source)
        dlls = [Path(c[c.index("--dll") + 1]).name for c in cmds if "--dll" in c]
        self.assertEqual(sorted(dlls), ["amd_fidelityfx_framegeneration_vk.dll", "amd_fidelityfx_upscaler_vk.dll"])

    def test_linux_custom_paths_skip_only_their_own_feature(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\nframe_gen = fsr4\n"
                              "[upscale]\nfsr_dll = /missing/up.so\n", encoding="utf-8")
        fg = self.local_source("fsr4fg-vk", "fsr4fg.cpp")
        built = []
        def fake_fetch(name, dest, r, done0, total):
            built.append(name)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"dll" if name.endswith(".dll") else b"license")
            return True
        def fake_run(cmd, r, what, timeout=1800):
            if "--out" in cmd:
                out = Path(cmd[cmd.index("--out") + 1])
                out.mkdir(parents=True, exist_ok=True)
            elif "-shared" in [str(c) for c in cmd]:
                out = Path(cmd[cmd.index("-o") + 1])
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(b"\x7fELF fake")
            return True
        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "_fsr4up_source", side_effect=AssertionError("custom upscaler must not build")), \
             mock.patch.object(setup, "_fsr4fg_source", return_value=fg), \
             mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch), \
             mock.patch.object(setup, "_run_fsr_build", side_effect=fake_run):
            self.assertTrue(setup._fsr_upscale_available(self.L))
            self.assertFalse(setup._fsr_framegen_available(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(built, ["amd_fidelityfx_framegeneration_vk.dll", "amd_fidelityfx.license.md"])
        self.assertFalse((setup.fsr_dir(self.L) / setup.FSR_LINUX_SO).is_file())
        self.assertTrue((setup.fsr_dir(self.L) / setup.FSR_FRAMEGEN_LINUX_SO).is_file())

    def test_linux_custom_framegen_path_does_not_suppress_upscaler(self):
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\nframe_gen = fsr4\n"
                              "[dlss]\nframe_gen_dll = /missing/fg.so\n", encoding="utf-8")
        # keep a single [dlss] section with both keys
        self.L.ini.write_text("[dlss]\nupscaler = fsr4\nframe_gen = fsr4\nframe_gen_dll = /missing/fg.so\n", encoding="utf-8")
        up = self.local_source("fsr4up-vk", "fsr4up.cpp")
        built = []
        def fake_fetch(name, dest, r, done0, total):
            built.append(name)
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(b"dll" if name.endswith(".dll") else b"license")
            return True
        def fake_run(cmd, r, what, timeout=1800):
            if "--out" in cmd:
                out = Path(cmd[cmd.index("--out") + 1])
                out.mkdir(parents=True, exist_ok=True)
            elif "-shared" in [str(c) for c in cmd]:
                out = Path(cmd[cmd.index("-o") + 1])
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(b"\x7fELF fake")
            return True
        with mock.patch.object(setup, "IS_WIN", False), \
             mock.patch.object(setup, "_fsr4up_source", return_value=up), \
             mock.patch.object(setup, "_fsr4fg_source", side_effect=AssertionError("custom framegen must not build")), \
             mock.patch.object(setup, "_fetch_fsr_file", side_effect=fake_fetch), \
             mock.patch.object(setup, "_run_fsr_build", side_effect=fake_run):
            self.assertTrue(setup._fsr_framegen_available(self.L))
            self.assertFalse(setup._fsr_upscale_available(self.L))
            self.assertTrue(setup.ensure_fsr(self.L, self.r))
        self.assertEqual(built, ["amd_fidelityfx_upscaler_vk.dll", "amd_fidelityfx.license.md"])
        self.assertTrue((setup.fsr_dir(self.L) / setup.FSR_LINUX_SO).is_file())
        self.assertFalse((setup.fsr_dir(self.L) / setup.FSR_FRAMEGEN_LINUX_SO).is_file())



if __name__ == "__main__":
    unittest.main()
