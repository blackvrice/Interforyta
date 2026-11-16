"""Exercise DSL-to-native diagnostic mapping with controlled native API faults in an isolated build."""
import argparse
import json
from pathlib import Path
import sys

import dsl_source_map as mapping
import run_experiment as runner

ROOT = Path(__file__).resolve().parents[1]


def run(command, workspace, output, name):
    inputs = {path.name: runner.sha256(path) for path in workspace.iterdir() if path.is_file()}
    runner.main(['--id', name, '--framework', 'graphics-ui', '--workload', 'p2-dsl-source-mapping', '--configuration', 'Release',
                 '--timeout', '60', '--output', str(output), '--', *command], workspace=workspace)
    record = json.loads(output.read_text(encoding='utf-8'))
    mapping.require(not record['source_changed_during_run'] and not record['executable_changed_during_run'], 'Probe inputs changed during run')
    mapping.require(all(runner.sha256(workspace / name) == digest for name, digest in inputs.items()), 'Probe files changed during command')
    record['probe_inputs_sha256'] = inputs
    record['parent_source_sha256'] = runner.source_manifest(ROOT)
    output.write_text(json.dumps(record, ensure_ascii=False, indent=2) + '\n', encoding='utf-8', newline='\n')
    return record


def verify(generator, workspace, output):
    workspace.mkdir(parents=True, exist_ok=False)
    output.mkdir(parents=True, exist_ok=False)
    (workspace / 'dependencies.lock.json').write_bytes((ROOT / 'dependencies.lock.json').read_bytes())
    source = workspace / 'probe_view.gui'
    source.write_text('view settings {\n  label "probe" {\n    layout: fill();\n    text: username;\n  }\n}\n', encoding='utf-8', newline='\n')
    header = workspace / 'generated_probe.hpp'
    generated = run([str(generator), '--output', str(header), str(source)], workspace, output / 'generate.json', 'dsl-map-generate')
    mapping.require(generated['status'] == 'passed', 'Probe source generation failed')
    map_path = workspace / 'generated_probe.map.json'
    data = mapping.seal(header, [source], map_path)
    mapping.load_verified(map_path, header)
    (workspace / 'probe.cpp').write_text('#include "aot_runtime.hpp"\n#if defined(PROBE_MAPPED)\n#define lookup controlled_missing_lookup\n#endif\n'
        '#include "generated_probe.hpp"\n#if defined(PROBE_INFRASTRUCTURE)\nstatic_assert(false, "controlled infrastructure failure");\n#endif\nint main(){return 0;}\n', encoding='utf-8')
    include_paths = [ROOT / 'include', ROOT / 'prototypes/common', ROOT / 'prototypes/declarative-dsl', workspace]
    directories = ' '.join('"' + path.as_posix() + '"' for path in include_paths)
    (workspace / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.25)\nproject(DslDiagnosticProbe LANGUAGES CXX)\n'
        'foreach(kind IN ITEMS mapped infrastructure healthy)\n add_executable(probe_${kind} probe.cpp)\n'
        ' target_compile_features(probe_${kind} PRIVATE cxx_std_23)\n'
        f' target_include_directories(probe_${{kind}} PRIVATE {directories})\n'
        ' if(MSVC)\n target_compile_options(probe_${kind} PRIVATE /utf-8 /permissive-)\n endif()\n'
        'endforeach()\ntarget_compile_definitions(probe_mapped PRIVATE PROBE_MAPPED)\n'
        'target_compile_definitions(probe_infrastructure PRIVATE PROBE_INFRASTRUCTURE)\n', encoding='utf-8')
    build = workspace / 'build'
    configured = run(['cmake', '-S', str(workspace), '-B', str(build), '-G', 'Visual Studio 17 2022', '-A', 'x64'], workspace,
                     output / 'configure.json', 'dsl-map-configure')
    mapping.require(configured['status'] == 'passed', 'Probe configure failed')
    results = {}
    for kind in ('mapped', 'infrastructure', 'healthy'):
        record = run(['cmake', '--build', str(build), '--config', 'Release', '--target', 'probe_' + kind, '--parallel', '2'],
                     workspace, output / f'compile-{kind}.json', 'dsl-map-compile-' + kind)
        text = record['stdout'] + record['stderr']
        diagnostics = mapping.translate(text, mapping.load_verified(map_path, header))
        (output / f'diagnostics-{kind}.json').write_text(json.dumps(diagnostics, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        if kind == 'healthy':
            mapping.require(record['status'] == 'passed' and record['exit_code'] == 0, 'Healthy generated C++ failed')
        else:
            mapping.require(record['status'] == 'failed' and type(record['exit_code']) is int and record['exit_code'] != 0
                            and record['failure'] is None, 'Controlled compiler failure was not observed')
            if kind == 'mapped':
                matches = [item for item in diagnostics if item['status'] == 'mapped' and item['source']['line'] == 4
                           and item['source']['column'] == 11 and item['source']['context'] == 'property.text']
                mapping.require(matches, 'Native diagnostic did not map to the DSL expression')
            else:
                mapping.require(any(item['status'] == 'unmapped' and item['compiler_file'].replace('\\', '/').endswith('probe.cpp')
                                    for item in diagnostics), 'Infrastructure failure was incorrectly blamed on DSL')
        results[kind] = dict(exit_code=record['exit_code'], diagnostics=diagnostics,
                             expected_failure_observed=kind != 'healthy', receipt_sha256=runner.sha256(output / f'compile-{kind}.json'))
    for name, path in (('probe_view.gui', source), ('generated_probe.hpp', header), ('generated_probe.map.json', map_path),
                       ('probe.cpp', workspace / 'probe.cpp'), ('probe-CMakeLists.txt', workspace / 'CMakeLists.txt')):
        (output / name).write_bytes(path.read_bytes())
    summary = dict(schema_version=1, artifact_kind='dsl-native-source-mapping-probe', status='passed', results=results,
                   generated_sha256=runner.sha256(header), source_map_sha256=runner.sha256(map_path),
                   limitations=['Controlled missing native API and infrastructure assertions, not naturally occurring DSL frontend errors.',
                                'Native compiler columns are retained separately; DSL columns come from verified source-map anchors.'])
    (output / 'summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    return summary


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--generator', type=Path, required=True)
    parser.add_argument('--workspace', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        workspace = args.workspace.resolve()
        mapping.require(workspace.is_relative_to((ROOT / 'out').resolve()), 'Probe workspace must stay in GraphicsUI/out')
        verify(args.generator.resolve(strict=True), workspace, args.output.resolve())
    except (ValueError, KeyError, TypeError, OSError) as error:
        print(f'DSL diagnostic probe failed: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
