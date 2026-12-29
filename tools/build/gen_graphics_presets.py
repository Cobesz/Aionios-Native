#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes the runtime and setup-engine graphics preset tables from launcher/settings.json.

launcher/settings.json is the source of truth for the presets shown by the launcher, the F1 menu and RecompLauncher. This
script validates the table and writes:
  - third_party/fefw-recomp/runtime/src/core/graphics_presets.inc (the runtime's C++ table)
  - the GRAPHICS_PRESETS block in tools/setup/xc3_setup.py (the fresh-install seed)

    python tools/build/gen_graphics_presets.py           # rewrite both generated tables
    python tools/build/gen_graphics_presets.py --check   # exit 1 when a table is stale or invalid
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SETTINGS = ROOT / "launcher" / "settings.json"
OUT_CPP = ROOT / "third_party" / "fefw-recomp" / "runtime" / "src" / "core" / "graphics_presets.inc"
ENGINE = ROOT / "tools" / "setup" / "xc3_setup.py"
BEGIN = "# BEGIN GENERATED GRAPHICS PRESETS (tools/build/gen_graphics_presets.py)"
END = "# END GENERATED GRAPHICS PRESETS (tools/build/gen_graphics_presets.py)"

# controls.ini preset keys play mode knows how to apply. Extending this needs support in play_presets.cpp.
CONTROLS_KEYS = {"display/anisotropy", "display/fps_limit", "latency/mode"}
# The player's choices: presets may suggest an applied default (Steam Machine applies FSR 4), but never own or restore
# them, and changing them afterwards never turns the preset into Custom.
NON_OWNED_MAIN = {"dlss/upscaler", "dlss/frame_gen"}
# Options no preset may touch: frame generation and the legacy upscale section. Steam Deck is the one preset that sets
# its own handheld output size; Steam Machine deliberately leaves [am] resolution alone (TVs differ).
FORBIDDEN_MAIN = {"upscale/mode", "upscale/frame_generation", "dlss/frame_gen"}


def load():
    return json.loads(SETTINGS.read_text(encoding="utf-8"))


def validate(table):
    """Return a list of problems: every preset key must name a known setting and a valid, allowed value."""
    problems = []
    presets = table.get("presets")
    if not presets:
        return ["launcher/settings.json has no presets block"]
    setting_id = presets.get("setting")
    settings = {s["id"]: s for s in table["settings"]}
    marker = settings.get(setting_id)
    if marker is None:
        problems.append("presets.setting %r is not a setting" % setting_id)
    elif marker.get("in") != "main" or marker.get("key") != "xc3/graphics_preset":
        problems.append("presets.setting %s must live at main xc3/graphics_preset" % setting_id)
    by_key = {(s["in"], s["key"]): s for s in table["settings"]}
    ids, labels = [], []
    for c in presets.get("choices", []):
        cid, label = c.get("id"), c.get("label")
        if not cid or cid in ids:
            problems.append("preset id %r is missing or repeated" % cid)
        if not label:
            problems.append("preset %s has no label" % cid)
        ids.append(cid)
        labels.append(label)
        values = c.get("values") or {}
        if cid == "custom":
            if values:
                problems.append("preset custom must not change any values")
            continue
        if not values:
            problems.append("preset %s changes no values" % cid)
        for cfg, keys in values.items():
            if cfg not in ("main", "controls"):
                problems.append("preset %s uses unknown config %r" % (cid, cfg))
                continue
            for key, val in keys.items():
                s = by_key.get((cfg, key))
                if not s:
                    problems.append("preset %s names %s/%s, which is not a setting" % (cid, cfg, key))
                    continue
                if cfg == "controls" and key not in CONTROLS_KEYS:
                    problems.append("preset %s uses controls key %s, which play mode cannot apply" % (cid, key))
                if cfg == "main" and key in FORBIDDEN_MAIN:
                    problems.append("preset %s must not change %s (frame generation is the player's choice)" % (cid, key))
                if cfg == "main" and key == "dlss/upscaler":
                    if cid != "steam_machine":
                        problems.append("preset %s must not change dlss/upscaler (only Steam Machine suggests FSR 4)" % cid)
                    elif val != "fsr4":
                        problems.append("preset steam_machine: dlss/upscaler must be 'fsr4'")
                if key == "am/resolution" and cid != "steam_deck":
                    problems.append("preset %s must not change [am] resolution" % cid)
                if not isinstance(val, str) or not val or any(ch in val for ch in ";=~"):
                    problems.append("preset %s: %s/%s value %r must be non-empty text without ; = ~" % (cid, cfg, key, val))
                if "choices" in s:
                    if not any(ch["value"] == val for ch in s["choices"]):
                        problems.append("preset %s: %s/%s = %r is not one of its choices" % (cid, cfg, key, val))
                elif "slider" in s:
                    try:
                        x = float(val)
                    except ValueError:
                        problems.append("preset %s: %s/%s = %r is not a number" % (cid, cfg, key, val))
                        continue
                    sl = s["slider"]
                    if not (sl["min"] <= x <= sl["max"]):
                        problems.append("preset %s: %s/%s = %r is outside %s..%s" % (cid, cfg, key, val, sl["min"], sl["max"]))
    if marker:
        marker_ids = [c["value"] for c in marker.get("choices", [])]
        if ids != marker_ids:
            problems.append("preset ids %r do not match %s choices %r" % (ids, setting_id, marker_ids))
    choices = {c.get("id"): c for c in presets.get("choices", [])}
    deck = choices.get("steam_deck")
    if deck:
        vals = deck.get("values") or {}
        want = {("main", "am/resolution"): "1280x720", ("main", "am/operation_mode"): "handheld",
                ("main", "xc3/aspect"): "16:10", ("main", "gfx/present_mode"): "mailbox",
                ("controls", "display/fps_limit"): "30", ("controls", "latency/mode"): "auto"}
        for (cfg, key), expected in want.items():
            got = (vals.get(cfg) or {}).get(key)
            if got != expected:
                problems.append("steam_deck: %s/%s must be %r (got %r)" % (cfg, key, expected, got))
    machine = choices.get("steam_machine")
    if machine:
        vals = machine.get("values") or {}
        want = {("main", "am/operation_mode"): "docked", ("main", "gfx/present_mode"): "mailbox",
                ("main", "dlss/upscaler"): "fsr4", ("controls", "display/fps_limit"): "60",
                ("controls", "latency/mode"): "auto"}
        for (cfg, key), expected in want.items():
            got = (vals.get(cfg) or {}).get(key)
            if got != expected:
                problems.append("steam_machine: %s/%s must be %r (got %r)" % (cfg, key, expected, got))
        for cfg, key in (("main", "xc3/aspect"), ("main", "xc3/hud"), ("main", "am/resolution")):
            if key in (vals.get(cfg) or {}):
                problems.append("steam_machine: must not set %s/%s (leave the display to the TV/PC)" % (cfg, key))
    for c in choices_or_problem(table):
        cid = c.get("id")
        vals = c.get("values") or {}
        # Every preset is frame-generation-friendly: Fast (mailbox) presenting and Auto low latency.
        if (vals.get("main") or {}).get("gfx/present_mode") != "mailbox":
            problems.append("%s: gfx/present_mode must be 'mailbox'" % cid)
        if (vals.get("controls") or {}).get("latency/mode") != "auto":
            problems.append("%s: latency/mode must be 'auto'" % cid)
        # Console mode: only Steam Deck may set handheld; every other preset explicitly docks.
        mode = (vals.get("main") or {}).get("am/operation_mode")
        expected_mode = "handheld" if cid == "steam_deck" else "docked"
        if mode != expected_mode:
            problems.append("%s: am/operation_mode must be %r" % (cid, expected_mode))
        # Output shape and fps belong to the device presets only.
        if cid != "steam_deck":
            for key in ("xc3/aspect", "xc3/hud"):
                if key in (vals.get("main") or {}):
                    problems.append("%s: must not set %s" % (cid, key))
        if cid not in ("steam_deck", "steam_machine") and "display/fps_limit" in (vals.get("controls") or {}):
            problems.append("%s: must not set display/fps_limit" % cid)
    problems.extend(preset_key_defaults(table)[1])
    return problems


def choices_or_problem(table):
    p = table["presets"]
    return [c for c in p.get("choices", []) if c.get("id") != "custom"]


def preset_key_defaults(table):
    """Every key any preset owns (the player-choice defaults applied by presets excluded), with the built-in default.

    The runtime saves the values these keys had before a preset changed them, so switching to a preset that does not
    own a key can restore it. A key with no saved value falls back to this default (fresh installs, older files).
    """
    by_setting = {(s["in"], s["key"]): s for s in table["settings"]}
    keys = set()
    for c in choices_or_problem(table):
        for cfg, values in (c.get("values") or {}).items():
            for key in values:
                if cfg == "main" and key in NON_OWNED_MAIN:
                    continue
                keys.add((cfg, key))
    defaults, problems = [], []
    for cfg, key in sorted(keys):
        s = by_setting.get((cfg, key))
        if not s or "default" not in s:
            problems.append("preset key %s/%s has no setting default" % (cfg, key))
            continue
        val = s["default"]
        if not isinstance(val, str) or any(ch in val for ch in ";=~"):
            problems.append("preset key %s/%s default %r must be text without ; = ~" % (cfg, key, val))
            continue
        defaults.append((cfg, key, val))
    return defaults, problems


def render_cpp(table):
    out = ["// Generated by tools/build/gen_graphics_presets.py from launcher/settings.json -- do not edit.",
           "// The preset values: config (\"main\" = nxrt.ini, \"controls\" = controls.ini), section, key, value."]
    arrays = []
    for c in choices_or_problem(table):
        arr = "kGraphicsPresetValues_" + c["id"]
        out.append("static const GraphicsPresetValue %s[] = {" % arr)
        rows = []
        for cfg in sorted(c["values"]):
            for key in sorted(c["values"][cfg]):
                section, name = key.split("/", 1)
                val = c["values"][cfg][key].replace("\\", "\\\\").replace('"', '\\"')
                rows.append('    {"%s", "%s", "%s", "%s"},' % (cfg, section, name, val))
        out.extend(rows)
        out.append("};")
        arrays.append((c["id"], c["label"], arr, len(rows)))
    defaults, problems = preset_key_defaults(table)
    if problems:
        raise SystemExit("\n".join(problems))
    out.append("static const GraphicsPresetValue kGraphicsPresetDefaults[] = {")
    for cfg, key, val in defaults:
        section, name = key.split("/", 1)
        val = val.replace("\\", "\\\\").replace('"', '\\"')
        out.append('    {"%s", "%s", "%s", "%s"},' % (cfg, section, name, val))
    out.append("};")
    out.append("static const GraphicsPreset kGraphicsPresetTable[] = {")
    for cid, label, arr, count in arrays:
        out.append('    {"%s", "%s", %s, %d},' % (cid, label, arr, count))
    out.append("};")
    out.append("")
    return "\n".join(out)


def py_literal(value, indent=0):
    pad = " " * indent
    if isinstance(value, dict):
        if not value:
            return "{}"
        lines = ["{"]
        items = list(value.items())
        for i, (k, v) in enumerate(items):
            lines.append("%s    %r: %s%s" % (pad, k, py_literal(v, indent + 4), "," if i + 1 < len(items) else ""))
        lines.append(pad + "}")
        return "\n".join(lines)
    if isinstance(value, list):
        if not value:
            return "[]"
        lines = ["["]
        for i, v in enumerate(value):
            lines.append("%s    %s%s" % (pad, py_literal(v, indent + 4), "," if i + 1 < len(value) else ""))
        lines.append(pad + "]")
        return "\n".join(lines)
    return repr(value)


def render_engine_block(table):
    presets = table["presets"]
    data = {"setting": presets["setting"], "custom": presets.get("custom", "custom"), "choices": []}
    for c in presets.get("choices", []):
        vals = {}
        for cfg in sorted((c.get("values") or {}).keys()):
            vals[cfg] = {k: c["values"][cfg][k] for k in sorted(c["values"][cfg])}
        data["choices"].append({"id": c["id"], "label": c["label"], "values": vals})
    body = "GRAPHICS_PRESETS = " + py_literal(data)
    return BEGIN + "\n" + body + "\n" + END


def render_engine(source, table):
    block = render_engine_block(table)
    pattern = re.compile(re.escape(BEGIN) + r".*?" + re.escape(END), re.S)
    if pattern.search(source):
        return pattern.sub(lambda _m: block, source, count=1)
    # First insertion: after the RECIPE line, before the program constants.
    anchor = re.search(r"^RECIPE = .*$", source, re.M)
    if not anchor:
        raise SystemExit("cannot find the RECIPE line in tools/setup/xc3_setup.py")
    at = anchor.end()
    return source[:at] + "\n\n" + block + source[at:]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true", help="exit 1 when a generated table is stale or invalid")
    a = ap.parse_args(argv)
    table = load()
    problems = validate(table)
    if problems:
        for p in problems:
            print("preset: " + p)
        return 1
    cpp = render_cpp(table)
    old_cpp = OUT_CPP.read_text(encoding="utf-8") if OUT_CPP.is_file() else ""
    engine_src = ENGINE.read_text(encoding="utf-8")
    engine = render_engine(engine_src, table)
    if a.check:
        bad = False
        if old_cpp != cpp:
            print("%s is out of date: run python tools/build/gen_graphics_presets.py" % OUT_CPP.relative_to(ROOT))
            bad = True
        if engine_src != engine:
            print("%s graphics preset block is out of date: run python tools/build/gen_graphics_presets.py" % ENGINE.relative_to(ROOT))
            bad = True
        if not bad:
            print("graphics presets: runtime and setup tables match launcher/settings.json")
        return 1 if bad else 0
    changed = False
    if old_cpp != cpp:
        OUT_CPP.parent.mkdir(parents=True, exist_ok=True)
        OUT_CPP.write_text(cpp, encoding="utf-8", newline="\n")
        print("wrote " + str(OUT_CPP.relative_to(ROOT)))
        changed = True
    if engine_src != engine:
        if BEGIN not in engine:
            raise SystemExit("generated block missing from tools/setup/xc3_setup.py")
        ENGINE.write_text(engine, encoding="utf-8", newline="\n")
        print("updated " + str(ENGINE.relative_to(ROOT)))
        changed = True
    if not changed:
        print("graphics presets tables are up to date")
    return 0


if __name__ == "__main__":
    sys.exit(main())
