import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import validate_themes_tree  # noqa: E402


class ThemesTreeValidationTest(unittest.TestCase):
    def test_common_and_official_tree_valid(self):
        errors, stats = validate_themes_tree.validate_themes_tree()
        self.assertEqual(errors, [])
        self.assertEqual(stats["common_files"], len(validate_themes_tree.REQUIRED_COMMON_FILES))

    def test_cli_check_exits_zero(self):
        res = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "validate_themes_tree.py"), "--check"],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, msg=res.stderr)
        self.assertIn("Themes resource tree validation PASS", res.stdout)


if __name__ == "__main__":
    unittest.main()
