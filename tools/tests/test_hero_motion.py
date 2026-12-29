# SPDX-License-Identifier: GPL-3.0-or-later
"""Synthetic field motion archives. No game files required."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "mods"))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "setup"))
import hero_motion as hm  # noqa: E402
import xc3_setup as setup  # noqa: E402


def graph(stem, extra=False):
    data = bytearray(160)
    reloc = []

    def store(pos, value):
        struct.pack_into("<Q", data, pos, value)
        reloc.append(pos)

    def alloc(n):
        pos = len(data)
        data.extend(bytes((n + 7) & ~7))
        return pos

    def text(slot, value):
        pos = alloc(len(value) + 1)
        data[pos:pos+len(value)] = value
        store(slot, pos)

    def array(slot, items):
        pos = alloc(8 * len(items))
        store(slot, pos)
        struct.pack_into("<I", data, slot + 8, len(items))
        for i, value in enumerate(items):
            store(pos + 8 * i, value)

    def transition(target):
        t = alloc(16)
        text(t + 8, target)
        return t

    store(40, 48)
    store(64, 104)
    struct.pack_into("<I", data, 72, 1)
    text(136, b"Base")
    text(144, stem)
    move = alloc(48)
    text(move, b"S_move")
    states = [move]
    if extra:
        for name in (b"S_ladder_up_start", b"S_gimmick_coop_01", b"S_climb_grab", b"S_unrelated"):
            state = alloc(48)
            text(state, name)
            states.append(state)
        array(move + 32, [transition(b"S_ladder_up_start"), transition(b"S_climb_grab"), transition(b"S_unrelated")])
        array(120, [transition(b"S_gimmick_coop_01")])
    else:
        array(move + 32, [transition(b"S_turn")])
    array(104, states)
    end = len(data)
    data.extend(struct.pack("<%dQ" % len(reloc), *sorted(reloc)))
    struct.pack_into("<4sIIIQQ", data, 0, b"BC\0\0", 65536, len(data), len(reloc), 32, end)
    data[36:40] = b"ASMB"
    data.extend(bytes(-len(data) % 64))
    return data


class HeroMotionTests(unittest.TestCase):
    def test_setup_gates_and_fallback(self):
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(hm, "prepare") as prepare:
            root = Path(tmp).resolve()
            layout = setup.Layout(SimpleNamespace(data=root))
            key = "AIONIOS_HERO_MOTIONS"
            env = {key: "inherited"}
            log = []
            setup.convert_mods(layout, env, log.append)
            self.assertNotIn(key, env)
            layout.ini.write_text("[xc3]\nhero_leader=true\n", encoding="utf-8")
            setup.convert_mods(layout, env, log.append, vault=True)
            prepare.assert_not_called()
            prepare.return_value = root / "generated"
            setup.convert_mods(layout, env, log.append)
            self.assertEqual(env[key], str(prepare.return_value))
            prepare.side_effect = ValueError("unavailable")
            setup.convert_mods(layout, env, log.append)
            self.assertNotIn(key, env)
            self.assertIn("extra field actions unavailable", log[-1])

    def test_merge(self):
        hero, donor = b"hero", b"lead"
        header = bytearray(160)
        struct.pack_into("<4sII", header, 0, b"1RAS", 0, 0x102)
        raw = hm.pack(header, {b"hero_field.asm": (5, graph(hero)), b"run.anm": (4, b"A"*64)})
        source = {b"lead_field.asm": (6, graph(donor, True)), b"run.anm": (4, b"B"*64),
                  b"ladder_up.anm": (1, b"L"*64), b"gimmick_coop_01.anm": (3, b"C"*64),
                  b"climb_up.anm": (7, b"V"*64), b"landing_climb.anm": (8, b"D"*64),
                  b"unrelated.anm": (2, b"U"*64)}
        merged = hm.extend(raw, hero, donor, source)
        files = hm.archive(merged)
        self.assertEqual(list(files), [b"ladder_up.anm", b"gimmick_coop_01.anm", b"run.anm", b"hero_field.asm",
                                       b"climb_up.anm", b"landing_climb.anm"])
        self.assertEqual(files[b"run.anm"][1], b"A"*64)
        self.assertEqual(len(merged) % 2048, 0)
        data = files[b"hero_field.asm"][1]
        end = hm.u32(data, 24)
        reloc = [v for v, in struct.iter_unpack("<Q", data[end:hm.u32(data, 8)])]
        self.assertEqual(reloc, sorted(set(reloc)))

        def ptr(slot):
            self.assertIn(slot, reloc)
            return struct.unpack_from("<Q", data, slot)[0]

        def names(slot, field=0):
            return [data[ptr(ptr(ptr(slot) + i * 8) + field):].split(b"\0", 1)[0]
                    for i in range(hm.u32(data, slot + 8))]

        self.assertEqual(names(104), [b"S_climb_grab", b"S_gimmick_coop_01", b"S_ladder_up_start", b"S_move"])
        self.assertEqual(names(120, 8), [b"S_gimmick_coop_01"])
        self.assertEqual(names(ptr(ptr(104) + 24) + 32, 8), [b"S_ladder_up_start", b"S_climb_grab", b"S_turn"])

    def test_invalid_relocation(self):
        bad = graph(b"test")
        struct.pack_into("<Q", bad, hm.u32(bad, 24), len(bad) + 1)
        with self.assertRaises(ValueError):
            hm.add_states(bad, graph(b"party", True))


if __name__ == "__main__":
    unittest.main()
