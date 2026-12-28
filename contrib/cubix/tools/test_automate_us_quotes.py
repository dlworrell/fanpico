"""Offline RFQ archive regression checks; no vendor requests."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from zipfile import ZipFile

import automate_us_quotes as rfq


class QuotePackageTests(unittest.TestCase):
    def test_required_quote_assets_and_no_network(self):
        with tempfile.TemporaryDirectory() as tmp, patch(
            "urllib.request.urlopen", side_effect=AssertionError("unexpected network")
        ):
            result = rfq.build_vendor_packages(Path(tmp))
            with ZipFile(result["pcba_zip"]) as board, ZipFile(result["mech_zip"]) as mech:
                self.assertIsNone(board.testzip())
                self.assertIsNone(mech.testzip())
                for path in rfq.REQUIRED_PCBA:
                    self.assertEqual(board.read(path.relative_to(rfq.BOARD_DIR).as_posix()),
                                     path.read_bytes())
                for path in rfq.REQUIRED_MECH:
                    self.assertEqual(mech.read(path.relative_to(rfq.REPO_ROOT).as_posix()),
                                     path.read_bytes())
                self.assertFalse(any("jlcpcb" in name for name in board.namelist()))
                self.assertFalse(any("optional-swirl" in name for name in mech.namelist()))
                self.assertIn(b"Quote only", board.read("US_PCBA_RFQ_SPEC.txt"))
                self.assertIn(b"DESIGN NOT INCLUDED", mech.read("US_MECH_RFQ_SPEC.txt"))

    def test_missing_required_file_does_not_create_archives(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "not-created"
            missing = rfq.REPO_ROOT / "missing-rfq-fixture"
            with patch.object(rfq, "REQUIRED_PCBA", [missing]):
                with self.assertRaisesRegex(FileNotFoundError, "missing-rfq-fixture"):
                    rfq.build_vendor_packages(out)
            self.assertFalse(out.exists())


if __name__ == "__main__":
    unittest.main()
