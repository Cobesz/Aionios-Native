"""Graphics presets: settings table, generated runtime/engine tables, manifest, detection and fresh-install seeding."""
import copy
import json
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "build"))
sys.path.insert(0, str(ROOT / "tools" / "setup"))

import gen_graphics_presets as gen  # noqa: E402
import xc3_setup as setup  # noqa: E402


class PresetTableTests(unittest.TestCase):
    def setUp(self):
        self.table = gen.load()

    def test_table_is_valid_and_generated_files_match(self):
        self.assertEqual(gen.validate(self.table), [])
        self.assertEqual(gen.OUT_CPP.read_text(encoding="utf-8"), gen.render_cpp(self.table))
        engine = gen.ENGINE.read_text(encoding="utf-8")
        self.assertEqual(engine, gen.render_engine(engine, self.table))

    def test_every_preset_key_has_a_default_and_snapshot_values_are_encodable(self):
        defaults, problems = gen.preset_key_defaults(self.table)
        self.assertEqual(problems, [])
        by_key = {(cfg, key): val for cfg, key, val in defaults}
        self.assertEqual(by_key[("main", "am/resolution")], "1920x1080")
        self.assertEqual(by_key[("main", "am/operation_mode")], "docked")
        self.assertEqual(by_key[("main", "gfx/present_mode")], "mailbox")
        self.assertEqual(by_key[("controls", "display/fps_limit")], "auto")
        self.assertEqual(by_key[("controls", "latency/mode")], "auto")
        bad = copy.deepcopy(self.table)
        low = next(c for c in bad["presets"]["choices"] if c["id"] == "low")
        low["values"]["main"]["xc3/grass_distance"] = "1;dropped"
        self.assertTrue(any("without ; = ~" in p for p in gen.validate(bad)))

    def test_steam_machine_uses_fsr4_and_default_workload_without_owning_the_upscaler(self):
        machine = next(c for c in self.table["presets"]["choices"] if c["id"] == "steam_machine")
        self.assertEqual(machine["values"]["main"]["dlss/upscaler"], "fsr4")
        self.assertEqual(machine["values"]["main"]["upscale/render_quality"], "quality")
        for key in ("field_model_distance", "grass_dense_distance", "grass_distance", "pickup_distance",
                    "scenery_distance", "shadow_distance", "shadow_quality"):
            self.assertEqual(machine["values"]["main"]["xc3/" + key], "1", key)
        defaults, problems = gen.preset_key_defaults(self.table)
        self.assertEqual(problems, [])
        self.assertNotIn(("main", "dlss/upscaler"), {(cfg, key) for cfg, key, _val in defaults})
        self.assertNotIn(("main", "dlss/frame_gen"), {(cfg, key) for cfg, key, _val in defaults})

        bad = copy.deepcopy(self.table)
        machine = next(c for c in bad["presets"]["choices"] if c["id"] == "steam_machine")
        machine["values"]["main"]["am/resolution"] = "1920x1080"
        problems = gen.validate(bad)
        self.assertTrue(any("[am] resolution" in p for p in problems), problems)
        bad = copy.deepcopy(self.table)
        low = next(c for c in bad["presets"]["choices"] if c["id"] == "low")
        low["values"]["main"]["dlss/frame_gen"] = "1"
        problems = gen.validate(bad)
        self.assertTrue(any("frame generation" in p for p in problems), problems)
        bad = copy.deepcopy(self.table)
        low = next(c for c in bad["presets"]["choices"] if c["id"] == "low")
        low["values"]["main"]["dlss/upscaler"] = "fsr4"
        problems = gen.validate(bad)
        self.assertTrue(any("only Steam Machine suggests FSR 4" in p for p in problems), problems)
        bad = copy.deepcopy(self.table)
        machine = next(c for c in bad["presets"]["choices"] if c["id"] == "steam_machine")
        machine["values"]["main"]["dlss/upscaler"] = "taau"
        problems = gen.validate(bad)
        self.assertTrue(any("dlss/upscaler must be 'fsr4'" in p for p in problems), problems)

    def test_preset_console_mode_and_frame_friendly_pacing_are_enforced(self):
        for cid in ("low", "medium", "high", "ultra", "steam_deck", "steam_machine"):
            choice = next(c for c in self.table["presets"]["choices"] if c["id"] == cid)
            self.assertEqual(choice["values"]["main"]["gfx/present_mode"], "mailbox", cid)
            self.assertEqual(choice["values"]["controls"]["latency/mode"], "auto", cid)
            expected = "handheld" if cid == "steam_deck" else "docked"
            self.assertEqual(choice["values"]["main"]["am/operation_mode"], expected, cid)
        deck = next(c for c in self.table["presets"]["choices"] if c["id"] == "steam_deck")
        self.assertEqual(deck["values"]["main"]["am/operation_mode"], "handheld")
        machine = next(c for c in self.table["presets"]["choices"] if c["id"] == "steam_machine")
        self.assertNotIn("xc3/aspect", machine["values"]["main"])
        self.assertNotIn("xc3/hud", machine["values"]["main"])
        self.assertEqual(machine["values"]["controls"]["display/fps_limit"], "60")
        self.assertEqual(machine["values"]["main"]["dlss/upscaler"], "fsr4")

        # Validation rejects a non-Deck preset with handheld, a preset without mailbox/Auto latency, or a Steam
        # Machine that writes the display shape again.
        bad = copy.deepcopy(self.table)
        low = next(c for c in bad["presets"]["choices"] if c["id"] == "low")
        low["values"]["main"]["am/operation_mode"] = "handheld"
        self.assertTrue(any("low: am/operation_mode" in p for p in gen.validate(bad)))
        bad = copy.deepcopy(self.table)
        low = next(c for c in bad["presets"]["choices"] if c["id"] == "low")
        low["values"]["main"]["gfx/present_mode"] = "fifo"
        self.assertTrue(any("low: gfx/present_mode" in p for p in gen.validate(bad)))
        bad = copy.deepcopy(self.table)
        machine = next(c for c in bad["presets"]["choices"] if c["id"] == "steam_machine")
        machine["values"]["main"]["xc3/aspect"] = "16:9"
        self.assertTrue(any("steam_machine: must not set xc3/aspect" in p for p in gen.validate(bad)))

    def test_steam_deck_starts_at_720p_handheld_30(self):
        deck = setup.preset_choice("steam_deck")
        self.assertEqual(deck["values"]["main"]["am/resolution"], "1280x720")
        self.assertEqual(deck["values"]["controls"]["display/fps_limit"], "30")
        self.assertEqual(deck["values"]["main"]["xc3/aspect"], "16:10")
        self.assertEqual(deck["values"]["main"]["gfx/present_mode"], "mailbox")
        self.assertEqual(deck["values"]["controls"]["latency/mode"], "auto")

    def test_recomplauncher_manifest_exposes_the_preset_choice(self):
        manifest = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))
        setting = next(s for s in manifest["settings"] if s["id"] == "graphics_preset")
        self.assertEqual(setting["in"], "main")
        self.assertEqual(setting["defaults"], {"xc3/graphics_preset": "custom"})
        choices = [c["set"]["xc3/graphics_preset"] for c in setting["choices"]]
        self.assertEqual(choices, ["custom", "low", "medium", "high", "ultra", "steam_deck", "steam_machine"])
        self.assertEqual([c["label"] for c in setting["choices"]][-2:], ["Steam Deck (30 fps)", "Steam Machine"])


class DeviceDetectionTests(unittest.TestCase):
    def dmi(self, product="", family=""):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        if product:
            (root / "product_name").write_text(product + "\n", encoding="utf-8")
        if family:
            (root / "product_family").write_text(family + "\n", encoding="utf-8")
        return root

    def test_steam_deck_env_and_smbios(self):
        self.assertEqual(setup.detect_device_preset({"SteamDeck": "1"}, self.dmi()), "steam_deck")
        self.assertEqual(setup.detect_device_preset({}, self.dmi("Jupiter")), "steam_deck")
        self.assertEqual(setup.detect_device_preset({}, self.dmi("Galileo")), "steam_deck")

    def test_steam_machine_fremont(self):
        self.assertEqual(setup.detect_device_preset({}, self.dmi("Fremont (Valve)")), "steam_machine")
        self.assertEqual(setup.detect_device_preset({}, self.dmi("FREMONT")), "steam_machine")

    def test_other_pc_and_missing_dmi(self):
        self.assertEqual(setup.detect_device_preset({}, self.dmi("B650M", "Desktop")), "")
        self.assertEqual(setup.detect_device_preset({}, self.dmi().parent / "does-not-exist"), "")


class FreshInstallSeedTests(unittest.TestCase):
    def layout(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        d = Path(tmp.name)
        L = SimpleNamespace(data=d, ini=d / "nxrt.ini", exefs=d / "exefs", romfs=d / "romfs",
                            dlc=d / "dlc", spirv=d / "spirv", missing=d / "missing",
                            save=d / "save", logs=d / "logs")
        L.ini.write_text(setup.ini_text(L), encoding="utf-8")
        return L

    def test_fresh_steam_deck_gets_marker_values_and_30_fps(self):
        L = self.layout()
        logs = []
        with mock.patch.object(setup, "detect_device_preset", return_value="steam_deck"):
            self.assertEqual(setup.seed_device_preset(L, logs.append), "steam_deck")
        self.assertEqual(setup.ini_get(L.ini, "xc3", "graphics_preset"), "steam_deck")
        self.assertEqual(setup.ini_get(L.ini, "xc3", "graphics_preset_applied"), "steam_deck")
        self.assertEqual(setup.ini_get(L.ini, "am", "resolution"), "1280x720")
        self.assertEqual(setup.ini_get(L.ini, "am", "operation_mode"), "handheld")
        self.assertEqual(setup.ini_get(L.ini, "xc3", "aspect"), "16:10")
        self.assertEqual(setup.ini_get(L.ini, "gfx", "present_mode"), "mailbox")
        self.assertEqual(setup.ini_get(L.ini, "am", "resolution"), "1280x720")
        self.assertEqual(setup.ini_get(L.data / "controls.ini", "display", "fps_limit"), "30")
        self.assertEqual(setup.ini_get(L.data / "controls.ini", "display", "anisotropy"), "4")
        self.assertEqual(setup.ini_get(L.data / "controls.ini", "latency", "mode"), "auto")
        self.assertIn("steam_deck", logs[-1])

    def test_fresh_steam_machine_keeps_the_players_resolution_untouched_value(self):
        L = self.layout()
        setup.set_ini_values(L.ini, {"am": {"resolution": "3440x1440"}})
        with mock.patch.object(setup, "detect_device_preset", return_value="steam_machine"):
            setup.seed_device_preset(L, lambda _line: None)
        self.assertEqual(setup.ini_get(L.ini, "xc3", "graphics_preset"), "steam_machine")
        self.assertEqual(setup.ini_get(L.ini, "am", "resolution"), "3440x1440")
        self.assertEqual(setup.ini_get(L.ini, "am", "operation_mode"), "docked")
        self.assertEqual(setup.ini_get(L.ini, "gfx", "present_mode"), "mailbox")
        self.assertEqual(setup.ini_get(L.ini, "dlss", "upscaler"), "fsr4")
        self.assertEqual(setup.ini_get(L.ini, "upscale", "render_quality"), "quality")
        self.assertEqual(setup.ini_get(L.ini, "xc3", "grass_distance"), "1")
        self.assertEqual(setup.ini_get(L.ini, "xc3", "shadow_quality"), "1")
        self.assertNotIn("xc3/aspect", L.ini.read_text(encoding="utf-8"))
        self.assertNotIn("xc3/hud", L.ini.read_text(encoding="utf-8"))
        self.assertEqual(setup.ini_get(L.data / "controls.ini", "display", "fps_limit"), "60")
        self.assertEqual(setup.ini_get(L.data / "controls.ini", "latency", "mode"), "auto")

    def test_other_pc_stays_custom(self):
        L = self.layout()
        with mock.patch.object(setup, "detect_device_preset", return_value=""):
            self.assertEqual(setup.seed_device_preset(L, lambda _line: None), "")
        self.assertEqual(setup.ini_get(L.ini, "xc3", "graphics_preset"), "custom")
        self.assertFalse((L.data / "controls.ini").exists())

    def test_existing_install_is_not_seeded(self):
        L = self.layout()
        L.ini.write_text("[fs]\nromfs = myromfs\n[xc3]\ngraphics_preset = custom\ngraphics_preset_applied = custom\n", encoding="utf-8")
        before = L.ini.read_text(encoding="utf-8")
        with mock.patch.object(setup, "detect_device_preset", return_value="steam_deck"):
            setup.stage_config(L, SimpleNamespace(log=lambda _line: None), seed_preset=False)
        self.assertEqual(L.ini.read_text(encoding="utf-8"), before)
        self.assertFalse((L.data / "controls.ini").exists())


if __name__ == "__main__":
    unittest.main()
