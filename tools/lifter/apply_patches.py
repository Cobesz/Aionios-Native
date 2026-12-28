#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Apply this project's patches to the nxrecomp checkout (third_party/nxrecomp).

    python tools/lifter/apply_patches.py                 # apply what is missing, idempotent
    python tools/lifter/apply_patches.py --check         # report only; exit 1 when a patch is missing
    python tools/lifter/apply_patches.py --nx PATH       # another extracted nxrecomp tree

The patches live in tools/lifter/patches/*.patch (unified diffs whose paths start at recomp/nxrecomp/).
Pure Python so both the Linux build (tools/build/build-linux.py) and Windows/CI use the same code without
needing a git repository around the git-ignored checkout.
"""
import argparse
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
HUNK = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")


def parse_patch(path):
    """Return [(target_path_in_nx, [(old_start, old_lines, new_lines), ...]), ...]."""
    files = []
    lines = path.read_text(encoding="utf-8").splitlines()
    i = 0
    cur = None
    while i < len(lines):
        line = lines[i]
        if line.startswith("--- ") and i + 1 < len(lines) and lines[i + 1].startswith("+++ "):
            old = line[4:].split("\t", 1)[0].strip()
            new = lines[i + 1][4:].split("\t", 1)[0].strip()
            if old == "/dev/null" or new == "/dev/null":
                raise SystemExit("%s: adding or deleting files is not supported" % path.name)
            for prefix in ("a/", "b/"):
                if old.startswith(prefix):
                    old = old[len(prefix):]
                if new.startswith(prefix):
                    new = new[len(prefix):]
            if old != new:
                raise SystemExit("%s: source and target paths differ (%s, %s)" % (path.name, old, new))
            cur = (old, [])
            files.append(cur)
            i += 2
            continue
        m = HUNK.match(line)
        if m and cur is not None:
            old_start = int(m.group(1))
            old_count = int(m.group(2)) if m.group(2) is not None else 1
            new_count = int(m.group(4)) if m.group(4) is not None else 1
            old_lines, new_lines = [], []
            i += 1
            saw_no_newline = False
            while i < len(lines) and not lines[i].startswith("@@ ") and not lines[i].startswith("diff --git "):
                h = lines[i]
                if h.startswith("--- ") and i + 1 < len(lines) and lines[i + 1].startswith("+++ "):
                    break
                if h.startswith(" "):
                    old_lines.append(h[1:])
                    new_lines.append(h[1:])
                elif h.startswith("-"):
                    old_lines.append(h[1:])
                elif h.startswith("+"):
                    new_lines.append(h[1:])
                elif h.startswith("\\"):
                    saw_no_newline = True
                else:
                    raise SystemExit("%s: unexpected line in hunk: %r" % (path.name, h))
                i += 1
            if len(old_lines) != old_count or len(new_lines) != new_count:
                raise SystemExit("%s: hunk line count mismatch at line %d" % (path.name, i))
            if saw_no_newline:
                raise SystemExit("%s: no-newline markers are not supported" % path.name)
            cur[1].append((old_start, old_lines, new_lines))
            continue
        i += 1
    if not files:
        raise SystemExit("%s: no file diffs found" % path.name)
    return files


def read_text(path):
    raw = path.read_bytes()
    if b"\r\n" in raw:
        raise SystemExit("%s: CRLF file is not expected in the recompiler tree" % path)
    return raw.decode("utf-8").splitlines()


def added_lines_of_hunk(old_lines, new_lines):
    """Lines that the hunk adds (present in new, not accounted for as context/removals).

    A unified hunk does not tag additions separately once parsed, so use a small diff of old vs new: common lines
    that appear in both are context, the rest of new are additions. Patches are small and ordered edits, so a
    longest-common-subsequence match is exact.
    """
    n, m = len(old_lines), len(new_lines)
    dp = [[0] * (m + 1) for _ in range(n + 1)]
    for a in range(n - 1, -1, -1):
        for b in range(m - 1, -1, -1):
            dp[a][b] = dp[a + 1][b + 1] + 1 if old_lines[a] == new_lines[b] else max(dp[a + 1][b], dp[a][b + 1])
    out = []
    a = b = 0
    while a < n and b < m:
        if old_lines[a] == new_lines[b]:
            a += 1
            b += 1
        elif dp[a + 1][b] >= dp[a][b + 1]:
            a += 1
        else:
            out.append(new_lines[b])
            b += 1
    out.extend(new_lines[b:])
    return out


def patch_applied(nx, files, parsed):
    for rel, hunks in files:
        target = nx / rel
        if not target.is_file():
            return False
        present = set(read_text(target))
        for old_lines, new_lines in parsed[rel]:
            added = added_lines_of_hunk(old_lines, new_lines)
            if added and not all(ln in present for ln in added):
                return False
    return True


def apply_hunks(text, hunks, patch_name, rel):
    offset = 0
    for old_start, old_lines, new_lines in hunks:
        expected = old_start - 1 + offset
        pos = None
        if 0 <= expected <= len(text) - len(old_lines) and text[expected:expected + len(old_lines)] == old_lines:
            pos = expected
        else:
            # Search outward from the expected line; tolerate earlier hunks having changed the line count.
            for delta in range(1, max(len(text), 2000)):
                for cand in (expected - delta, expected + delta):
                    if 0 <= cand <= len(text) - len(old_lines) and text[cand:cand + len(old_lines)] == old_lines:
                        pos = cand
                        break
                if pos is not None:
                    break
        if pos is None:
            raise SystemExit("%s: hunk at %s:%d does not match the target" % (patch_name, rel, old_start))
        text[pos:pos + len(old_lines)] = new_lines
        offset += len(new_lines) - len(old_lines)
    return text


def apply_one(nx, patch_path):
    files = parse_patch(patch_path)
    parsed = {rel: [(old, new) for _, old, new in hunks] for rel, hunks in files}
    if patch_applied(nx, files, parsed):
        return "ok"
    # Refuse a partial state: applying a hunk over a file that already has another hunk of the same patch applied
    # is not idempotent; every file is checked as a whole above.
    for rel, hunks in files:
        target = nx / rel
        if not target.is_file():
            raise SystemExit("%s: missing target %s" % (patch_path.name, target))
        original = read_text(target)
        trailing_nl = target.read_bytes().endswith(b"\n")
        updated = apply_hunks(list(original), hunks, patch_path.name, rel)
        if updated != original:
            target.write_text("\n".join(updated) + ("\n" if trailing_nl else ""), encoding="utf-8", newline="\n")
    # Confirm the postcondition so a wrong partial write cannot be reported as success.
    check = {
        rel: [(old, new) for _, old, new in hunks]
        for rel, hunks in parse_patch(patch_path)
    }
    if not patch_applied(nx, files, check):
        raise SystemExit("%s: still missing after applying" % patch_path.name)
    return "applied"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--nx", default=str(REPO / "third_party" / "nxrecomp"), help="extracted nxrecomp tree")
    ap.add_argument("--check", action="store_true", help="report missing patches without changing files")
    a = ap.parse_args(argv)
    nx = Path(a.nx)
    if not (nx / "recomp").is_dir():
        raise SystemExit("no recompiler checkout at %s (see docs/BUILD.md section 2)" % nx)
    patches = sorted((Path(__file__).resolve().parent / "patches").glob("*.patch"))
    if not patches:
        raise SystemExit("no patch files beside %s" % __file__)
    missing = 0
    for p in patches:
        files = parse_patch(p)
        parsed = {rel: [(old, new) for _, old, new in hunks] for rel, hunks in files}
        done = patch_applied(nx, files, parsed)
        if a.check:
            print("%-8s %s" % ("ok" if done else "MISSING", p.name))
            missing += 0 if done else 1
            continue
        if done:
            print("ok       %s" % p.name)
        else:
            print("applied  %s" % p.name)
            apply_one(nx, p)
    if missing:
        print("%d patch(es) missing" % missing)
        return 1
    print("the recompiler tree matches this project's patch set")
    return 0


if __name__ == "__main__":
    sys.exit(main())
