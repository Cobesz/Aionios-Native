"""The declared inbox host is public. Builder details elsewhere must still fail."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "build"))
from check_package_private import outside_report_domain


class DomainTest(unittest.TestCase):
    def test_only_exact_declarations(self):
        for path, phrase in (
            ("engine/game_report.py", b'host = "puddz.org"'),
            ("runtime/xc3_rt.dll", b"private inbox at puddz.org. reports expire after 7 days."),
            ("usr/share/aionios/runtime/libxc3_rt.so", "仅点击发送才会上传至 puddz.org 的项目维护者私人收件箱".encode()),
        ):
            self.assertNotIn(b"puddz", outside_report_domain(path, phrase))
            self.assertIn(b"puddz", outside_report_domain(path, phrase + phrase))
            self.assertIn(b"puddz", outside_report_domain("unrelated", phrase))
            for private in (b"c:\\users\\puddz\\data", b"/home/puddz", b"puddz@example.com", b"puddz.org"):
                self.assertIn(private, outside_report_domain(path, phrase + private))
