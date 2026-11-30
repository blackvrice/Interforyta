"""P13-07 LSP/clangd 및 GXML LSP 실기 비교 계약 테스트."""

from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import lsp_comparison  # noqa: E402


class LanguageServiceComparisonTests(unittest.TestCase):
    def test_real_gxml_lsp_session(self) -> None:
        result = lsp_comparison.evaluate_gxml_lsp()
        self.assertTrue(result["available"])
        self.assertIn("GXML", result["server_name"])
        self.assertGreater(result["completion_count"], 0)
        self.assertTrue(result["hover_present"])
        self.assertTrue(result["diagnostic_error_detected"])
        self.assertEqual(result["exit_code"], 0)

    def test_real_clangd_when_installed(self) -> None:
        clangd = lsp_comparison.find_clangd()
        if not clangd:
            self.skipTest("clangd not installed in this environment")
        result = lsp_comparison.evaluate_clangd(clangd)
        self.assertTrue(result["available"])
        self.assertTrue(result["cross_file_definition_ok"])
        self.assertTrue(result["completion_ok"])
        self.assertTrue(result["hover_ok"])
        self.assertTrue(result["cancellation_protocol_ok"])
        self.assertTrue(result["semantic_type_error_detected"])
        self.assertEqual(result["exit_code"], 0)
        own = result["own_cpp_indexer_baseline"]
        self.assertTrue(own["definition_found"])
        self.assertFalse(own["type_error_diagnostics"])


if __name__ == "__main__":
    unittest.main()
