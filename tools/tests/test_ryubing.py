"""Offline tests for shader translator source staging on both package runners."""
import hashlib
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch


script = Path(__file__).resolve().parents[1] / "build" / "build-harness.py"
spec = importlib.util.spec_from_file_location("build_harness", script)
harness = importlib.util.module_from_spec(spec)
spec.loader.exec_module(harness)


class RyubingTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.cache = Path(tmp.name)
        self.entry = dict(url="local", commit="a" * 40,
                          sha256=hashlib.sha256(b"tar").hexdigest(),
                          legacy_gzip_sha256=hashlib.sha256(b"gzip").hexdigest())

    def test_verified_caches_work_offline(self):
        old = self.cache / "ryubing.tar.gz"
        new = self.cache / "ryubing.tar"
        with patch.object(harness.subprocess, "run") as run:
            old.write_bytes(b"gzip")
            self.assertEqual(harness.ryubing_archive(self.entry, self.cache), old)
            old.write_bytes(b"corrupt")
            new.write_bytes(b"tar")
            self.assertEqual(harness.ryubing_archive(self.entry, self.cache), new)
            run.assert_not_called()

    def test_only_verified_git_archive_enters_cache(self):
        def fake_git(args, **kwargs):
            if "fetch" in args or "archive" in args:
                self.assertEqual(args[-1], self.entry["commit"])
            if "archive" in args:
                Path(args[args.index("-o") + 1]).write_bytes(content)

        with patch.object(harness.subprocess, "run", side_effect=fake_git):
            content = b"unexpected"
            with self.assertRaisesRegex(SystemExit, "checksum mismatch"):
                harness.ryubing_archive(self.entry, self.cache)
            self.assertEqual(list(self.cache.iterdir()), [])
            content = b"tar"
            self.assertEqual(harness.ryubing_archive(self.entry, self.cache).read_bytes(), content)

    def test_stage_only_does_not_publish(self):
        with patch.object(harness, "stage_ryubing") as stage, patch.object(harness.subprocess, "run") as run:
            self.assertEqual(harness.main(["--stage-only"]), 0)
            stage.assert_called_once_with()
            run.assert_not_called()
