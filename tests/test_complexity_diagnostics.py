import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import compare_complexity_diagnostics as study


class ComplexityDiagnosticsTests(unittest.TestCase):
    def test_count_preserves_literals_and_discounts_comments(self):
        self.assertEqual(study.measure(['// comment', 'label: "//"; /* inline */', '/*', 'more comment */', '']),
                         dict(physical_lines=5, code_lines=1, lexical_items=4))

    def test_pinpoint_mutation_without_moving_lines(self):
        actual, line, col = study.inject('header\n  text:label;\n', 'text:label;', {'after': 'text:true;', 'token': 'true'})
        self.assertEqual((actual, line, col), ('header\n  text:true;\n', 2, 8))

    def test_ambiguous_injection_rejected(self):
        with self.assertRaisesRegex(ValueError, 'Ambiguous'):
            study.inject('text:label; text:label;', 'text:label;', {'after': 'text:true;', 'token': 'true'})

    def test_same_source_line_cannot_be_counted_twice(self):
        config = dict(framework='test', component='component.qml', concepts=['label'],
                      spans=[['main.qml', 1, 2, 'binding'], ['main.qml', 2, 2, 'update']])
        with self.assertRaisesRegex(ValueError, 'overlapping'):
            study.surface(config, lambda path: b'label\nupdate\n')

    def test_qt_warning_can_be_strict_failure_and_exact_match(self):
        path = ROOT / 'MetricCard.qml'
        tool = dict(tool='qmllint', mutations={'wrong-type': dict(token='true', code='incompatible-type')})
        warning = dict(id='incompatible-type', line=3, column=8, message='Cannot assign literal of type bool to QString',
                       suggestions=[], type='warning')
        process = dict(exit_code=1, stderr='', stdout=json.dumps({'files': [{'filename': str(path), 'warnings': [warning]}]}))
        result = study.assess(tool, 'wrong-type', process, path, 3, 8)
        self.assertTrue(result['type_pair_in_primary'] and result['exact_token_span'])
        self.assertFalse(result['offers_fix_suggestion'])

    def test_foreign_compiler_error_cannot_validate_fault(self):
        path = ROOT / 'metric_card.hpp'
        target = dict(tool='msvc-release', mutations={'missing-input': dict(token='absent', code='C2065')})
        reports = f"{path}(11,20): error C2065: 'absent': undeclared identifier\nOther.cpp(9,2): error C1001: failed\n"
        with self.assertRaisesRegex(ValueError, 'another primary'):
            study.assess(target, 'missing-input', dict(exit_code=1, stdout=reports, stderr=''), path, 11, 20)

    def test_msvc_uses_error_code_for_localized_missing_symbol(self):
        path = ROOT / 'metric_card.hpp'
        target = dict(tool='msvc-release', mutations={'missing-input': dict(token='absent', code='C2065')})
        report = f"{path}(11,20): error C2065: 'absent': 선언되지 않은 식별자입니다.\n"
        result = study.assess(target, 'missing-input', dict(exit_code=1, stdout=report, stderr=''), path, 11, 20)
        self.assertTrue(result['exact_token_span'])

    def test_slint_removes_terminal_color_without_hiding_severity(self):
        report = '\x1b[31merror: Cannot convert bool to string\x1b[0m\r\n  --> file.slint:8:72\r\n'
        rows = study.native('slint-compiler', dict(stdout='', stderr=report))
        self.assertEqual((rows[0]['line'], rows[0]['column'], rows[0]['level']), (8, 72, 'error'))

    def test_localized_output_bytes_can_be_reconstructed(self):
        raw = '정확한 위치'.encode('cp949')
        display, encoding = study.decode_output(raw, 'cp949')
        self.assertEqual(display, '정확한 위치')
        self.assertEqual(display.encode(encoding), raw)


if __name__ == '__main__':
    unittest.main()
