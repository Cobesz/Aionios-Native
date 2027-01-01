# SPDX-License-Identifier: GPL-3.0-or-later
"""Supply the missing field actions for Play as heroes from the player's own game.

Only the generated cache is written. Its files are lower priority than mods.
"""
import hashlib
import re
import struct
import tempfile
from pathlib import Path

RECORD = struct.Struct("<III52s")
# Ladders, ledges, two-person devices and rope slides; Future Redeemed's Ether slides and lifts as well.
ACTIONS = (b"S_ladder_", b"S_climb_", b"S_gimmick_coop_", b"S_ropeslide", b"S_etherslide", b"S_etherlift_")
CLIPS = (b"ladder", b"landing_ladder", b"climb_", b"landing_climb", b"gimmick_coop_",
         b"ropeslide_", b"landing_slope", b"reverse_slope", b"slope", b"lift_")


def check(ok):
    if not ok:
        raise ValueError("unexpected field motion format")


def u32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


def characters(data):
    """CHR_PC in sys.bdat (3.0.0). Use the actual motion names, including add-on heroes."""
    count = u32(data, 8)
    check(count <= 4096)
    for i in range(count):
        table = u32(data, 16 + 4 * i)
        strings = table + u32(data, table + 40)
        if u32(data, strings + 1) != 0xa36067cf:
            continue
        rows, first = struct.unpack_from("<II", data, table + 12)
        start, stride = struct.unpack_from("<II", data, table + 32)
        check(data[table:table+4] == b"BDAT" and stride == 215 and first == 1 and 6 <= rows < 64)
        for number in range(first, first + rows):
            row = table + start + stride * (number - first)
            name = strings + u32(data, row + 43)
            stem = data[name:name+10]
            if re.fullmatch(rb"ch[0-9]{8}", stem) and data[name+10] == 0:
                yield number, stem, data[row+42] == 1, data[row+11] == 1
        return
    raise ValueError("missing character table")


def archive(data):
    size, version, count, table, start = struct.unpack_from("<5I", data, 4)
    check(data[:4] == b"1RAS" and size == len(data) and version == 0x102 and table == 160)
    check(0 < count <= 512 and start == 192 + count * RECORD.size)
    files = {}
    for i in range(count):
        pos, length, key, name = RECORD.unpack_from(data, table + i * RECORD.size)
        name = name.split(b"\0", 1)[0]
        check(name and name not in files and start <= pos < pos + length <= size and length % 64 == 0)
        files[name] = (key, data[pos:pos+length])
    return files


def pack(header, files):
    out = bytearray(header) + bytearray(len(files) * RECORD.size)
    out.extend(bytes(-len(out) % 64))
    struct.pack_into("<III", out, 12, len(files), 160, len(out))
    for i, (name, (key, data)) in enumerate(sorted(files.items(), key=lambda item: item[1][0])):
        RECORD.pack_into(out, 160 + i * RECORD.size, len(out), len(data), key, name)
        out.extend(data)
    out.extend(bytes(-len(out) % 2048))
    struct.pack_into("<I", out, 4, len(out))
    return out


def add_states(hero, party):
    """Append the second BC block and rebase its pointers using its own relocation list.
    Only the requested states and entry transitions become reachable in the hero's Base group.
    All other groups, existing states, transitions and animation clips remain the hero's.
    """
    out = bytearray()
    pointers = set()

    def ptr(offset):
        return struct.unpack_from("<Q", out, offset)[0]

    def name(offset):
        start = ptr(offset)
        return bytes(out[start:out.index(0, start)])

    def links(offset):
        count = u32(out, offset + 8)
        check(count <= 512)
        return [ptr(ptr(offset) + 8 * i) for i in range(count)]

    def replace(offset, items):
        struct.pack_into("<QI", out, offset, len(out), len(items))
        pointers.add(offset)
        for p in items:
            pointers.add(len(out))
            out.extend(struct.pack("<Q", p))

    def append(block):
        magic, version, size, count, root, end = struct.unpack_from("<4sIIIQQ", block)
        check(magic == b"BC\0\0" and version == 65536 and root == 32 and block[36:40] == b"ASMB")
        check(104 <= end and end % 8 == 0 and end + count * 8 == size <= len(block))
        base = len(out)
        out.extend(block[:end])
        for (offset,) in struct.iter_unpack("<Q", block[end:size]):
            slot = base + offset
            check(40 <= offset <= end - 8 and slot not in pointers and 0 < ptr(slot) < end)
            struct.pack_into("<Q", out, slot, base + ptr(slot))
            pointers.add(slot)
        check(ptr(base + 40) == base + 48 and u32(out, base + 72) > 0)
        group = ptr(base + 64)
        check(name(group + 32) == b"Base")
        return group

    target = append(hero)
    source = append(party)
    original = {name(x): x for x in links(target)}
    donor = {name(x): x for x in links(source)}
    check(b"S_move" in original and not any(k.startswith(ACTIONS) for k in original))
    check(b"S_ladder_up_start" in donor and b"S_climb_grab" in donor and b"S_gimmick_coop_01" in donor)
    check(b"S_ropeslide_start" in donor and b"S_ropeslide" in donor)

    def actions(offset):
        return [x for x in links(offset) if name(x + 8).startswith(ACTIONS)]

    for key in sorted(original.keys() & donor.keys()):
        extra = actions(donor[key] + 32)
        if extra:
            slot = original[key] + 32
            replace(slot, extra + links(slot))
    original.update((k, v) for k, v in donor.items() if k.startswith(ACTIONS))
    replace(target, [original[k] for k in sorted(original)])
    replace(target + 16, links(target + 16) + actions(source + 16))
    struct.pack_into("<II", out, 8, len(out) + len(pointers) * 8, len(pointers))
    struct.pack_into("<Q", out, 24, len(out))
    out.extend(struct.pack("<%dQ" % len(pointers), *sorted(pointers)))
    out.extend(bytes(-len(out) % 64))
    return out


def extend(raw, stem, donor, source):
    files = archive(raw)
    main = stem + b"_field.asm"
    if main not in files or b"run.anm" not in files or b"ladder.anm" in files:
        return None
    key, graph = files[main]
    other = source[donor + b"_field.asm"][1]
    check(other.count(donor) == 1 and len(stem) == len(donor))
    files[main] = key, add_states(graph, other.replace(donor, stem))
    for name, entry in source.items():
        if name.endswith(b".anm") and name.startswith(CLIPS):
            files.setdefault(name, entry)
    # Future Redeemed has no two-person devices: its people lack those clips.
    check(b"gimmick_coop_01.anm" in files or b"lift_up.anm" in files)
    check(all(name in files for name in (b"ladder_up.anm", b"climb_up.anm", b"ropeslide_start.anm", b"slope.anm")))
    return pack(raw[:160], files)


def prepare(game, cache, log):
    """Build once per installation revision. Publish only a complete directory."""
    stamp = [(str(p.relative_to(game.dlc)), p.stat().st_size, p.stat().st_mtime_ns)
             for index in game.archives() for p in (index, index.with_suffix(".ard"))]
    key = hashlib.sha256(Path(__file__).read_bytes() + repr(stamp).encode()).hexdigest()[:20]
    folder = Path(cache) / key
    if folder.is_dir():
        return folder

    def path(stem):
        return "chr/ch/" + stem.decode("ascii") + "_field.mot"

    roster = list(characters(game.get("bdat/sys.bdat")))
    regular = {stem for _, stem, hero, _ in roster if not hero}
    sources = {}
    folder.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=folder.parent) as tmp:
        count = 0
        for number, stem, hero, female in roster:
            if not hero or stem in regular or path(stem) not in game.paths():
                continue
            kind = female, stem[:3] == b"ch4"     # Future Redeemed's people can do more than the main game's
            if kind not in sources:
                donor = next(s for _, s, h, f in roster if not h and (f, s[:3] == b"ch4") == kind)
                sources[kind] = donor, archive(game.get(path(donor)))
            merged = extend(game.get(path(stem)), stem, *sources[kind])
            if merged is None:
                continue
            (Path(tmp) / ("%02d-%s_field.mot" % (number, stem.decode("ascii")))).write_bytes(merged)
            count += 1
        check(count > 0)
        try:
            Path(tmp).rename(folder)
        except FileExistsError:
            if not folder.is_dir():
                raise
        log("Play as heroes: prepared field actions for %d heroes" % count)
    return folder
