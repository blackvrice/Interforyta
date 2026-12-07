import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import audit_theme_registry  # noqa: E402


class ThemeIdRegistryTest(unittest.TestCase):
    def test_audit_passes_without_errors(self):
        errors = audit_theme_registry.audit_registry()
        self.assertEqual(errors, [])

    def test_exact_50_static_and_2_dynamic(self):
        cpp_static, cpp_dynamic = audit_theme_registry.extract_cpp_theme_ids()
        self.assertEqual(len(cpp_static), 50)
        self.assertEqual(len(set(cpp_static)), 50)
        self.assertEqual(cpp_dynamic, ["material3.dynamic.dark", "material3.dynamic.light"])

    def test_cli_check_exits_zero(self):
        res = subprocess.run(
            [sys.executable, str(ROOT / "tools" / "audit_theme_registry.py"), "--check"],
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, msg=res.stderr)
        self.assertIn("Theme ID registry audit PASS", res.stdout)


if __name__ == "__main__":
    unittest.main()
