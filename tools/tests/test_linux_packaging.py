# SPDX-License-Identifier: GPL-3.0-or-later
"""Linux AppImage packaging and RecompLauncher manifest contracts."""
import json
import os
from pathlib import Path
import shutil
import subprocess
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
        self.assertIn('"hero_motion.py"', src)
        app_run = (ROOT / "tools" / "build" / "linux" / "AppRun").read_text(encoding="utf-8")
        self.assertIn("fsr", app_run)

    def test_linux_package_ships_the_fsr4_framegen_source(self):
        src = (ROOT / "tools" / "build" / "build-linux.py").read_text(encoding="utf-8")
        self.assertIn('"fsr4fg-vk"', src)
        self.assertTrue((ROOT / "third_party" / "fsr4fg-vk" / "src" / "fsr4fg.cpp").is_file())
        self.assertTrue((ROOT / "third_party" / "fsr4fg-vk" / "data" / "model.json").is_file())

    def test_linux_package_ships_the_sl_ngx_source(self):
        src = (ROOT / "tools" / "build" / "build-linux.py").read_text(encoding="utf-8")
        self.assertIn('"sl-ngx"', src)
        self.assertTrue((ROOT / "third_party" / "sl-ngx" / "src" / "sl_ngx.cpp").is_file())
        self.assertTrue((ROOT / "third_party" / "sl-ngx" / "include" / "sl" / "sl_helpers_vk.h").is_file())


class ReleaseWorkflowTests(unittest.TestCase):
    def test_linux_builds_share_compiler_setup(self):
        for name in ("cpp-build.yml", "release.yml"):
            wf = (ROOT / ".github" / "workflows" / name).read_text(encoding="utf-8")
            self.assertIn("uses: ./.github/actions/linux-cpp", wf, name)
        setup = (ROOT / ".github/actions/linux-cpp/action.yml").read_text(encoding="utf-8")
        for required in ("apt-cache policy clang-18", "Candidate: [0-9]", "libxtst-dev",
                         "cmake-3.31.6-linux-x86_64.tar.gz", '= "3.22.1"', "nxrt_tests --all"):
            self.assertIn(required, setup)
        self.assertNotIn("apt-cache show clang-18", setup)
        self.assertNotIn("glslang-tools", setup)

    def test_release_assembly_requires_tests_and_checked_components(self):
        wf = (ROOT / ".github/workflows/release.yml").read_text(encoding="utf-8")
        tests = wf.split("  linux-tests:\n")[1].split("  linux-components:\n")[0]
        components, assembly = wf.split("  linux-components:\n")[1].split("  linux-appimage:\n")
        self.assertIn("target: tests", tests)
        self.assertIn("target: runtime", components)
        self.assertLess(components.index("check_package_private.py"), components.index("upload-artifact"))
        self.assertIn("needs: [linux-tests, linux-components]", assembly)
        self.assertLess(assembly.index("sha256sum --check SHA256SUMS"), assembly.index("build-linux.py"))
        self.assertLess(assembly.index("--appimage-extract"), assembly.index("upload-artifact"))

    def test_linux_package_ships_the_fsr4_source(self):
        src = (ROOT / "tools" / "build" / "build-linux.py").read_text(encoding="utf-8")
        self.assertIn('"fsr4up-vk"', src)
        self.assertTrue((ROOT / "third_party" / "fsr4up-vk" / "src" / "fsr4up.cpp").is_file())
        self.assertTrue((ROOT / "third_party" / "fsr4up-vk" / "data" / "model.json").is_file())

    def test_release_workflow_uploads_artifacts_only(self):
        wf = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        self.assertIn("actions/upload-artifact", wf)
        self.assertIn("linux-appimage", wf)
        self.assertNotIn("gh release", wf)
        self.assertNotIn("--clobber", wf)
        self.assertNotIn("publish-release", wf)
        self.assertNotIn("contents: write", wf)


@unittest.skipUnless(sys.platform == "linux", "AppRun executes Linux shell scripts")
class AppRunDispatchTests(unittest.TestCase):
    def image(self, tmp, launcher_fails=False):
        root = Path(tmp)
        shutil.copy2(ROOT / "tools" / "build" / "linux" / "AppRun", root / "AppRun")
        py = root / "usr/share/aionios/tools/python/bin/python3"
        py.parent.mkdir(parents=True)
        py.write_text('#!/bin/sh\nprintf "%s\\n" "$@" > "$AIONIOS_TEST_OUT"\n', encoding="utf-8")
        py.chmod(0o755)
        exe = root / "usr/bin/Aionios"
        exe.parent.mkdir(parents=True)
        exe.write_text("#!/bin/sh\necho launcher > \"$AIONIOS_TEST_OUT\"\nexit %d\n" % (127 if launcher_fails else 0), encoding="utf-8")
        exe.chmod(0o755)
        return root

    def dispatch(self, root, *args):
        out = root / "out.txt"
        env = dict(os.environ, AIONIOS_TEST_OUT=str(out), RECOMPLAUNCHER_DATA=str(root / "data"))
        r = subprocess.run([str(root / "AppRun"), *args], env=env, capture_output=True, text=True, timeout=10)
        self.assertEqual(r.returncode, 0, r.stderr)
        return out.read_text(encoding="utf-8").splitlines()

    def test_recomplauncher_double_dash_commands_run_the_engine_not_the_webkit_launcher(self):
        with tempfile.TemporaryDirectory() as t:
            root = self.image(t, launcher_fails=True)
            got = self.dispatch(root, "--prepare", "--game=/tmp/game.nup", "--data", "/tmp/data", "--fetch-zig")
            self.assertEqual(got[:6], [str(root / "usr/share/aionios/engine/xc3_setup.py"), "prepare", "--app", str(root / "usr/share/aionios"), "--game=/tmp/game.nup", "--data"])
            self.assertEqual(got[-2:], ["/tmp/data", "--fetch-zig"])
            got = self.dispatch(root, "--play", "--data", "/tmp/data")
            self.assertEqual(got[:2], [str(root / "usr/share/aionios/engine/xc3_setup.py"), "play"])
            got = self.dispatch(root, "--emit-env")
            self.assertEqual(got[1], "emit-env")

    def test_engine_subcommands_without_dashes_still_work(self):
        with tempfile.TemporaryDirectory() as t:
            root = self.image(t, launcher_fails=True)
            got = self.dispatch(root, "status")
            self.assertEqual(got[1], "status")

    def test_no_arguments_start_the_launcher(self):
        with tempfile.TemporaryDirectory() as t:
            root = self.image(t)
            self.assertEqual(self.dispatch(root), ["launcher"])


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
