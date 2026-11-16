import contextlib
import copy
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import dsl_source_map as mapping
import verify_dsl_source_mapping as probe
import verify_dsl_incremental as incremental

GENERATOR = None
if '--generator' in sys.argv:
    index = sys.argv.index('--generator'); GENERATOR = sys.argv[index + 1]; del sys.argv[index:index + 2]


class MapTests(unittest.TestCase):
    def fixture(self, directory, ambiguous=False):
        root = Path(directory)
        source = root / 'view.gui'
        text = 'view settings {\n  label "x" {\n    layout: fill();\n    text: username;' + (' value: volume;' if ambiguous else '') + '\n  }\n}\n'
        source.write_text(text, encoding='utf-8')
        marker = dict(source_file='view.gui', source_line=4, source_column=11, context='property.text')
        markers = [marker]
        if ambiguous: markers.append({**marker, 'source_column': 28, 'context': 'property.value'})
        lines = []
        for item in markers:
            lines += ['// gui-map ' + json.dumps(item), '#line 4 "view.gui"', 'node.text=lookup(env);', f'#line {len(lines)+5} "generated.hpp"']
        header = root / 'generated.hpp'; header.write_text('\n'.join(lines) + '\n', encoding='utf-8')
        output = root / 'generated.map.json'
        mapping.seal(header, [source], output)
        return source, header, output

    def test_msvc_mapping_keeps_compiler_column_separate(self):
        with tempfile.TemporaryDirectory() as directory:
            source, header, output = self.fixture(directory)
            result = mapping.translate('view.gui(4,999): error C2039: missing native member', mapping.load_verified(output, header))[0]
            self.assertEqual(result['status'], 'mapped')
            self.assertEqual(result['source'], dict(file=str(source.resolve()), line=4, column=11, context='property.text'))
            self.assertEqual(result['compiler_column'], 999)

    def test_ambiguous_native_dsl_line_does_not_invent_column(self):
        with tempfile.TemporaryDirectory() as directory:
            _, header, output = self.fixture(directory, True)
            result = mapping.translate('view.gui(4,50): error C2039: missing', mapping.load_verified(output, header))[0]
            self.assertEqual(result['status'], 'ambiguous'); self.assertIsNone(result['source'])
            self.assertEqual(len(result['candidates']), 2)

    def test_physical_generated_span_and_gnu_format(self):
        with tempfile.TemporaryDirectory() as directory:
            _, header, output = self.fixture(directory, True)
            data = mapping.load_verified(output, header)
            result = mapping.translate('generated.hpp:3:5: error: missing', data)[0]
            self.assertEqual(result['status'], 'mapped'); self.assertEqual(result['source']['column'], 11)
            self.assertEqual(mapping.translate('runtime.hpp(6): error C2039: unrelated', data)[0]['status'], 'unmapped')

    def test_stale_source_and_header_are_rejected(self):
        for kind in ('source', 'header'):
            with tempfile.TemporaryDirectory() as directory:
                source, header, output = self.fixture(directory)
                path = source if kind == 'source' else header
                path.write_bytes(path.read_bytes() + b'\n')
                with self.subTest(kind=kind), self.assertRaises(ValueError): mapping.load_verified(output, header)

    def test_missing_duplicate_or_wrong_position_map_entries_fail(self):
        for kind in ('missing', 'duplicate', 'bool', 'column'):
            with tempfile.TemporaryDirectory() as directory:
                _, header, output = self.fixture(directory)
                data = json.loads(output.read_text(encoding='utf-8'))
                if kind == 'missing': data['entries'].clear()
                elif kind == 'duplicate': data['entries'].append(copy.deepcopy(data['entries'][0]))
                elif kind == 'bool': data['entries'][0]['source_column'] = True
                else: data['entries'][0]['source_column'] = 12
                output.write_text(json.dumps(data), encoding='utf-8')
                with self.subTest(kind=kind), self.assertRaises(ValueError): mapping.load_verified(output, header)

    def test_archive_adjacent_source_copy_is_hash_verified(self):
        with tempfile.TemporaryDirectory() as directory:
            source, header, output = self.fixture(directory)
            archive = Path(directory) / 'archive'; archive.mkdir()
            for path in (source, header, output): (archive / path.name).write_bytes(path.read_bytes())
            source.write_bytes(b'changed original')
            data = mapping.load_verified(archive / output.name, archive / header.name)
            result = mapping.translate('view.gui(4,99): error C2039: missing', data)[0]
            self.assertEqual(result['source']['file'], str((archive / source.name).resolve()))

    def test_component_call_chain_is_preserved_and_tampering_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            source, header, output = self.fixture(directory)
            lines = header.read_text(encoding='utf-8').splitlines()
            marker = json.loads(lines[0].removeprefix('// gui-map '))
            calls = [dict(name='Outer', line=2, column=3), dict(name='Inner', line=4, column=11)]
            marker['component_calls'] = calls
            lines[0] = '// gui-map ' + json.dumps(marker)
            header.write_text('\n'.join(lines) + '\n', encoding='utf-8')
            mapping.seal(header, [source], output)
            data = mapping.load_verified(output, header)
            result = mapping.translate('generated.hpp(3,90): error C2039: missing', data)[0]
            self.assertEqual(result['source']['component_calls'], calls)
            changed = json.loads(output.read_text(encoding='utf-8'))
            changed['entries'][0]['component_calls'][0]['name'] = 'Other'
            output.write_text(json.dumps(changed), encoding='utf-8')
            with self.assertRaises(ValueError): mapping.load_verified(output, header)

    def test_invalid_component_call_chain_is_not_sealed(self):
        for calls in ([], {}, [dict(name='Item', line=True, column=1)], [dict(name='Item', line=999, column=1)]):
            with tempfile.TemporaryDirectory() as directory:
                source, header, output = self.fixture(directory)
                lines = header.read_text(encoding='utf-8').splitlines()
                marker = json.loads(lines[0].removeprefix('// gui-map ')); marker['component_calls'] = calls
                lines[0] = '// gui-map ' + json.dumps(marker)
                header.write_text('\n'.join(lines) + '\n', encoding='utf-8')
                with self.subTest(calls=calls), self.assertRaises(ValueError): mapping.seal(header, [source], output)

    def test_translation_does_not_overwrite_existing_output(self):
        with tempfile.TemporaryDirectory() as directory, contextlib.redirect_stderr(io.StringIO()):
            _, header, output = self.fixture(directory)
            log = Path(directory) / 'compiler.log'; log.write_text('view.gui(4,9): error C2039: test', encoding='utf-8')
            result = Path(directory) / 'result.json'; result.write_bytes(b'keep')
            self.assertEqual(mapping.main(['--header', str(header), '--map', str(output), '--diagnostics', str(log), '--output', str(result)]), 1)
            self.assertEqual(result.read_bytes(), b'keep')

    def test_incremental_mutation_inputs_stay_outside_user_tree(self):
        manifest = {'file': 'hash', 'other': 'digest'}
        self.assertEqual(incremental.manifest_digest(manifest), incremental.manifest_digest(dict(reversed(list(manifest.items())))))
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'file'; self.assertIsNone(incremental.file_state(path))
            path.write_bytes(b'content'); before = incremental.file_state(path)
            path.write_bytes(b'changed'); after = incremental.file_state(path)
            self.assertNotEqual(before['sha256'], after['sha256'])

    @unittest.skipUnless(GENERATOR, 'CMake supplies native DSL generator')
    def test_actual_native_compile_error_maps_and_infrastructure_stays_native(self):
        with tempfile.TemporaryDirectory(dir=ROOT / 'out', prefix='dsl-map-test-') as directory, contextlib.redirect_stdout(io.StringIO()):
            root = Path(directory).resolve(); self.assertTrue(root.is_relative_to((ROOT / 'out').resolve()))
            summary = probe.verify(Path(GENERATOR).resolve(), root / 'source', root / 'evidence')
            self.assertEqual(summary['status'], 'passed')
            self.assertTrue(summary['results']['mapped']['expected_failure_observed'])
            self.assertTrue(summary['results']['infrastructure']['expected_failure_observed'])
            self.assertEqual(summary['results']['healthy']['exit_code'], 0)


if __name__ == '__main__': unittest.main()
