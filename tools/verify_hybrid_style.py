"""Run the independent C++/external-style reload fixture and verify last-valid behavior."""
import argparse
import copy
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as base
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = base.ROOT
SOURCE = ROOT / 'prototypes/hybrid-cpp-style/default.gstyle'
PROTOCOL = ROOT / 'fixtures/hybrid-style-reload.json'
REJECTIONS = ['syntax', 'unknown_metric', 'duplicate_metric', 'missing_metric', 'bad_color', 'unknown_reference', 'range', 'version', 'layout_bounds', 'missing_file']


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-hybrid-style-reload-v1', rejections=REJECTIONS, successes=['initial', 'changed', 'same', 'restored'],
                    frames=17, changed_margin=32, changed_gap=20, changed_dark_accent='#a778ed', last_valid_preserved=True,
                    reload_mode='explicit-file-read', ranking_allowed=False)
    base.require(base.same_typed(data, expected), 'Hybrid style protocol differs'); return data


def replace_once(text, before, after):
    base.require(text.count(before) == 1, 'Hybrid style mutation anchor differs: ' + before); return text.replace(before, after)


def input_files():
    load_protocol(); source = SOURCE.read_bytes().decode('utf-8')
    changed = replace_once(source, 'margin: 24;', 'margin: 32;')
    changed = replace_once(changed, 'dashboard_gap: 16;', 'dashboard_gap: 20;')
    changed = replace_once(changed, '#74b8ff', '#a778ed')
    return {name + '.gstyle': text.encode('utf-8') for name, text in dict(
        baseline=source, changed=changed, same=changed + '\n// same declarations 한글\n', restored=source,
        syntax=replace_once(source, 'margin: 24;', 'margin: 24'),
        unknown_metric=replace_once(source, 'margin: 24;', 'surprise: 24;'),
        duplicate_metric=replace_once(source, 'margin: 24;', 'margin: 24;\n  margin: 25;'),
        missing_metric=replace_once(source, '  line_height: 32;\n', ''),
        bad_color=replace_once(source, '#151922', '#xyzxyz'),
        unknown_reference=replace_once(source, 'fill: accent;', 'fill: absent;'),
        range=replace_once(source, 'dashboard_columns: 3;', 'dashboard_columns: 0;'),
        version=replace_once(source, 'style 1;', 'style 2;'), layout_bounds=replace_once(source, 'margin: 24;', 'margin: 600;')).items()}


def position(text, needle, skip=0):
    index = text.index(needle) + skip
    return dict(line=text[:index].count('\n') + 1, column=len(text[:index].rsplit('\n', 1)[-1].encode('utf-8')) + 1)


def diagnostic(name, directory, files):
    source = files.get(name + '.gstyle', b'').decode('utf-8')
    errors = dict(syntax=('E_STYLE_PARSE', "expected ';'", 'line_height', 0),
                  unknown_metric=('E_STYLE_NAME', 'unknown layout.surprise', 'surprise', 0),
                  duplicate_metric=('E_STYLE_DUP', 'duplicate layout.margin', 'margin: 25', 0),
                  missing_metric=('E_STYLE_REQUIRED', 'missing layout.line_height', '}', 0),
                  bad_color=('E_STYLE_COLOR', 'expected #rrggbb', '#xyzxyz', 0),
                  unknown_reference=('E_STYLE_NAME', 'unknown palette reference absent', 'fill: absent;', 6),
                  range=('E_STYLE_RANGE', 'invalid layout.dashboard_columns', 'dashboard_columns: 0;', len('dashboard_columns: ')),
                  version=('E_STYLE_VERSION', 'expected style version 1', 'style 2;', 6),
                  layout_bounds=('E_STYLE_LAYOUT', 'invalid Hybrid bounds', None, 0),
                  missing_file=('E_STYLE_IO', 'cannot read style file', None, 0))
    code, message, needle, skip = errors[name]
    return dict(code=code, message=message, file=str(directory / (name + '.gstyle')), **(position(source, needle, skip) if needle else dict(line=1, column=1)))


def expected_frame(workload, sequence, event, saves=0, changed=False):
    spec, cases, _ = base.load_inputs(); tokens = copy.deepcopy(cases['tokens'])
    if changed:
        tokens['dark']['accent'] = '#a778ed'; spec['settings']['margin'] = 32; spec['dashboard']['margin'] = 32; spec['dashboard']['gap'] = 20
    frame = copy.deepcopy(base.settings_frames(spec, cases)[0] if workload == 'settings' else base.dashboard_frames(spec, cases)[1])
    frame['sequence'] = sequence; frame['event'] = event
    for node in frame['nodes']:
        if node['id'] == 'settings.save': node['value'] = saves
    return base.frame(workload, sequence, event, *frame['viewport'], True, frame['nodes'], tokens)


def expected_record(directory, files=None):
    spec = load_protocol(); directory = Path(directory); files = files or input_files()
    steps = [dict(case='initial_settings', status='frame', revision=1, frame=expected_frame('settings', 0, 'initial')),
             dict(case='initial_dashboard', status='frame', revision=1, frame=expected_frame('dashboard', 0, 'initial'))]
    for sequence, name in enumerate(REJECTIONS, 1):
        steps.append(dict(case=name, status='rejected', **diagnostic(name, directory, files), revision=1, prepared_preserved=True, handle_accepted=True,
                          frame=expected_frame('settings', sequence, name, sequence)))
    for name, workload, sequence, event, saves, changed, revision in [
        ('changed_settings', 'settings', 11, 'changed', 10, True, 2), ('changed_dashboard', 'dashboard', 1, 'changed', 0, True, 2),
        ('same_settings', 'settings', 12, 'same', 11, True, 2), ('restored_settings', 'settings', 13, 'restored', 11, False, 3),
        ('restored_dashboard', 'dashboard', 2, 'restored', 0, False, 3)]:
        steps.append(dict(case=name, status='frame', revision=revision, frame=expected_frame(workload, sequence, event, saves, changed)))
    return dict(schema_version=1, case_id=spec['case_id'], protocol_sha256=runner.sha256(PROTOCOL), steps=steps, frames=17,
                style_revision=3, style_load_attempts=14, style_load_successes=4, stale_after_change_rejected=True, stale_after_restore_rejected=True,
                prepared_requires_refresh=True, same_style_preserved=True, retained_frame_preserved=True)


def validate_record(data, directory, files=None):
    base.require(base.same_typed(data, expected_record(directory, files)), 'Hybrid reload/diagnostic/model/frame differs')
    return dict(verified_frames=17, rejected_reloads=10, last_valid_verified=True, component_style_reuse_verified=True, ranking_allowed=False, architecture_selected=False, gpu_verified=False)


def collect(build, output, configuration):
    source = runner.source_manifest(ROOT); inputs = output / 'inputs'; inputs.mkdir(); files = input_files()
    for name, content in files.items(): (inputs / name).write_bytes(content)
    hashes = {name: runner.sha256(inputs / name) for name in files}
    executable = (build / 'prototypes/hybrid-cpp-style' / configuration / 'gui_hybrid_style_probe.exe').resolve(strict=True)
    command = [str(executable), '--styles', str(inputs)]
    receipt = output / 'process.json'; code = runner.main(['--id', 'hybrid-style-reload', '--framework', 'graphics-ui', '--workload', load_protocol()['case_id'],
        '--configuration', configuration, '--timeout', '20', '--output', str(receipt), '--', *command])
    base.require(code == 0, 'Hybrid style native process failed; see receipt')
    process = json.loads(receipt.read_text(encoding='utf-8')); validate_process(process, executable, source, command)
    base.require({name: runner.sha256(inputs / name) for name in files} == hashes and not (inputs / 'missing_file.gstyle').exists(), 'Hybrid external inputs changed')
    validation = validate_record(json.loads(process['stdout']), inputs, files)
    base.require(runner.source_manifest(ROOT) == source, 'Hybrid source changed during validation')
    with (output / 'recording.json').open('x', encoding='utf-8', newline='\n') as stream: stream.write(process['stdout'])
    base.write_json(output / 'validation.json', validation)
    return dict(schema_version=1, artifact_kind='hybrid-style-reload-validation', status='passed', **validation,
                source_commit=process['source_commit'], executable_sha256=process['executable']['sha256'], input_sha256=hashes,
                process_receipt_sha256=runner.sha256(receipt), recording_sha256=runner.sha256(output / 'recording.json'), validation_sha256=runner.sha256(output / 'validation.json'),
                limitations=['Bounded role/metric style language and fixed viewport preflight; no general CSS cascade or file watcher.',
                             'Single-threaded explicit reload; OS input/GPU and cross-candidate performance are not measured.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build', type=Path, required=True); parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--configuration', default='Release'); parser.add_argument('--unique-run', action='store_true'); args = parser.parse_args(argv)
    output = args.output.resolve(); created = False
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-') + uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True, exist_ok=False); created = True; summary = collect(args.build.resolve(), output, args.configuration)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not created: print(f'Hybrid output unavailable: {error}', file=sys.stderr); return 1
        summary = dict(schema_version=1, artifact_kind='hybrid-style-reload-validation', status='failed', failure=str(error), ranking_allowed=False, architecture_selected=False)
    base.write_json(output / 'summary.json', summary); print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())
