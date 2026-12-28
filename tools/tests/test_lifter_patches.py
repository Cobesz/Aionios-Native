# SPDX-License-Identifier: GPL-3.0-or-later
"""The recompiler patch set: unified-diff parsing and hunk application without a git checkout."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "lifter"))
import apply_patches as ap


PATCH_DIR = Path(__file__).resolve().parents[1] / "lifter" / "patches"


class PatchToolTests(unittest.TestCase):
    def test_every_patch_parses_and_has_additions(self):
        names = sorted(PATCH_DIR.glob("*.patch"))
        self.assertGreaterEqual(len(names), 5)
        for p in names:
            text = p.read_text(encoding="utf-8")
            self.assertTrue(text.isascii(), p.name)
            files = ap.parse_patch(p)
            self.assertTrue(files, p.name)
            for rel, hunks in files:
                self.assertTrue(rel.startswith("recomp/nxrecomp/"), (p.name, rel))
                self.assertTrue(hunks, (p.name, rel))
                for _, old, new in hunks:
                    self.assertTrue(ap.added_lines_of_hunk(old, new), (p.name, rel))

    def test_apply_hunks_matches_at_an_offset(self):
        original = ["a", "b", "c", "d", "e"]
        hunks = [(3, ["b", "c"], ["B", "C", "extra"]), (4, ["d"], ["D"])]
        out = ap.apply_hunks(list(original), hunks, "test.patch", "recomp/nxrecomp/x.py")
        self.assertEqual(out, ["a", "B", "C", "extra", "D", "e"])

    def test_apply_one_keeps_lf_for_verification_and_reapply(self):
        with tempfile.TemporaryDirectory() as tmp:
            nx = Path(tmp)
            target = nx / "recomp/nxrecomp/example.py"
            target.parent.mkdir(parents=True)
            patch = nx / "example.patch"
            patch.write_bytes(b"--- a/recomp/nxrecomp/example.py\n+++ b/recomp/nxrecomp/example.py\n"
                              b"@@ -1,2 +1,2 @@\n first\n-old\n+new\n")
            for ending in (b"\n", b""):
                with self.subTest(ending=ending):
                    target.write_bytes(b"first\nold" + ending)
                    self.assertEqual(ap.apply_one(nx, patch), "applied")
                    self.assertEqual(target.read_bytes(), b"first\nnew" + ending)
                    self.assertEqual(ap.apply_one(nx, patch), "ok")

    def test_patch_applied_requires_the_added_line(self):
        p = PATCH_DIR / "0002-register-pac-forms.patch"
        files = ap.parse_patch(p)
        parsed = {rel: [(old, new) for _, old, new in hunks] for rel, hunks in files}
        with tempfile.TemporaryDirectory() as tmp:
            nx = Path(tmp)
            for rel, hunks in files:
                dst = nx / rel
                dst.parent.mkdir(parents=True, exist_ok=True)
                lines = []
                for _, old, new in hunks:
                    lines += [ln for ln in new if ln in ap.added_lines_of_hunk(old, new)]
                dst.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
            self.assertTrue(ap.patch_applied(nx, files, parsed))
            first = nx / files[0][0]
            first.write_text("nothing here\n", encoding="utf-8", newline="\n")
            self.assertFalse(ap.patch_applied(nx, files, parsed))


if __name__ == "__main__":
    unittest.main()
