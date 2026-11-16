"""Validate and collect a bounded headless list scaling pilot with explicit fused phase boundaries."""
import argparse
import csv
import datetime
import functools
import json
import math
from pathlib import Path
import statistics
import sys
import uuid

import authoring_prototypes as contract
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = Path(__file__).resolve().parents[1]
PROTOCOL = ROOT / 'fixtures/authoring-scale.json'
MODES = ['cpp-builder', 'ast-interpreter', 'cpp-aot']
COMPARISON_MODES = [*MODES, 'hybrid-cpp-style']
COMPARISON_PROTOCOL = ROOT / 'fixtures/authoring-hybrid-scale.json'
SIZES = [8, 32, 128]
PHASES = ['initial', 'updated', 'idle']
TIMINGS = ['construct_ms', 'dispatch_ms'] + [phase + '_' + part + '_ms' for phase in PHASES for part in ('prepare', 'record', 'serialize')]
DERIVED = [phase + '_prepare_record_ms' for phase in PHASES]


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-authoring-scale-v1', modes=MODES, sizes=SIZES, process_rounds=3,
                    warmup_cycles=3, sample_cycles=10, check_warmup_cycles=1, check_sample_cycles=1, phases=PHASES,
                    order='reverse-size-mode-pairs-each-round', clock='steady-clock-wall-ms', independent_layout_ms=None, ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'Scale protocol differs')
    return data


def load_comparison_protocol():
    data = json.loads(COMPARISON_PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-hybrid-scale-comparison-v1', base_protocol=PROTOCOL.name,
                    modes=COMPARISON_MODES, sizes=SIZES, dsl_policy='shared-environment', hybrid_policy='snapshot-style',
                    hybrid_style_loads_per_cycle=1, allocation_bytes=None, independent_layout_ms=None, ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'Scale comparison protocol differs')
    return data


def expected_frames(size):
    contract.require(type(size) is int and size in SIZES, 'Unregistered scale size')
    tokens = json.loads((ROOT / 'fixtures/tokens.json').read_text(encoding='utf-8')); frames = []
    for sequence, phase in enumerate(PHASES):
        nodes = [contract.node('dynamic.root', 'canvas', [0, 0, 1440, 900]),
                 contract.node('dynamic.title', 'label', [24, 24, 1000, 32], 'Dynamic cards')]
        for index in range(size):
            value = index + int(index == size - 1 and sequence > 0)
            nodes += [contract.node(f'dynamic.card.item-{index}', 'metric', [24, 100 + index * 100, 600, 56], f'Item {index}: {value}', value),
                      contract.node(f'dynamic.increment.item-{index}', 'button', [660, 100 + index * 100, 140, 32], 'Increment')]
        frames.append(contract.frame('dashboard', sequence, phase, 1440, 900, True, nodes, tokens))
    return frames


def fingerprint(wire):
    value = 14695981039346656037
    for byte in wire: value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return f'{value:016x}'


@functools.lru_cache(maxsize=3)
def expected_wire(size):
    wires = [json.dumps(frame, ensure_ascii=False, separators=(',', ':')).encode('utf-8') for frame in expected_frames(size)]
    return [fingerprint(wire) for wire in wires], [len(wire) for wire in wires]


def validate_profile(data, mode, size, check=False, comparison=False):
    spec = load_protocol()
    contract.require(mode in (COMPARISON_MODES if comparison else MODES) and type(size) is int and size in SIZES, 'Scale identity differs')
    header = dict(schema_version=1, case_id=spec['case_id'], protocol_sha256=runner.sha256(PROTOCOL), mode=mode,
                  size=size, run_kind='check' if check else 'pilot')
    if comparison:
        extension = load_comparison_protocol()
        header.update(comparison_protocol_sha256=runner.sha256(COMPARISON_PROTOCOL), allocation_bytes=None,
                      execution_policy='retained' if mode == 'cpp-builder' else extension['hybrid_policy'] if mode == 'hybrid-cpp-style' else extension['dsl_policy'])
    contract.require(type(data) is dict and set(data) == set(header) | {'samples', 'witness_frames'}, 'Scale profile fields differ')
    for key, value in header.items(): contract.require(contract.same_typed(data[key], value), f'Scale {key} differs')
    contract.require(contract.same_typed(data['witness_frames'], expected_frames(size)), 'Scale full witness differs')
    warmup = spec['check_warmup_cycles'] if check else spec['warmup_cycles']
    measured = spec['check_sample_cycles'] if check else spec['sample_cycles']
    rows = data['samples']; contract.require(type(rows) is list and len(rows) == warmup + measured, 'Scale cycle count differs')
    hashes, byte_counts = expected_wire(size)
    for index, row in enumerate(rows):
        expected = dict(cycle=index, warmup=index < warmup, independent_layout_ms=None, frame_fnv1a64=hashes,
            serialized_bytes=byte_counts, nodes_per_frame=size * 2 + 2, paint_per_frame=size * 4 + 3,
            frontend_calls=1 if mode == 'ast-interpreter' else 0, interpreted_frames=3 if mode == 'ast-interpreter' else 0,
            compiled_frames=3 if mode == 'cpp-aot' else 0, rebuilds=2 if mode == 'cpp-builder' else None,
            created=size * 2 + 2 if mode == 'cpp-builder' else None, destroyed=size * 2 + 2 if mode == 'cpp-builder' else None,
            live=0 if mode == 'cpp-builder' else None)
        if mode == 'hybrid-cpp-style':
            expected.update(native_frames=3, style_revision=1, style_load_attempts=1, style_load_successes=1)
        contract.require(type(row) is dict and set(row) == set(expected) | {'timings'}, 'Scale row fields differ')
        for key, value in expected.items(): contract.require(contract.same_typed(row[key], value), f'Scale row {index} {key} differs')
        times = row['timings']; contract.require(type(times) is dict and set(times) == set(TIMINGS), 'Scale timing intervals differ')
        for key, value in times.items():
            contract.require(type(value) in (int, float) and math.isfinite(value) and 0 <= value < 20000, f'Scale invalid {key}')
    return rows


def summarize(rows):
    measured = [row for row in rows if row['warmup'] is False]
    contract.require(measured, 'Scale no measured samples')
    values = {key: [row['timings'][key] for row in measured] for key in TIMINGS}
    for phase in PHASES:
        values[phase + '_prepare_record_ms'] = [row['timings'][phase + '_prepare_ms'] + row['timings'][phase + '_record_ms'] for row in measured]
    return {key: dict(n=len(items), min=min(items), median=statistics.median(items), max=max(items)) for key, items in values.items()}


def process_order(check=False, include_hybrid=False):
    pairs = [(size, mode) for size in SIZES for mode in (COMPARISON_MODES if include_hybrid else MODES)]
    return [(round_id, size, mode) for round_id in range(1, 2 if check else 4) for size, mode in (pairs if round_id % 2 else list(reversed(pairs)))]


def aggregate(jobs, check=False, include_hybrid=False):
    contract.require([(job['round'], job['size'], job['mode']) for job in jobs] == process_order(check, include_hybrid), 'Scale missing/duplicate/reordered process')
    stats = []
    for mode in (COMPARISON_MODES if include_hybrid else MODES):
        selected = [job for job in jobs if job['mode'] == mode]
        contract.require(len({job['executable_sha256'] for job in selected}) == 1, 'Scale binary changed between runs')
        for size in SIZES:
            group = [job for job in selected if job['size'] == size]
            for metric in TIMINGS + DERIVED:
                for job in group:
                    item = job['statistics'][metric]
                    contract.require(type(item['n']) is int and item['n'] == (1 if check else 10), 'Scale sample count differs')
                    contract.require(all(type(item[key]) in (int, float) and math.isfinite(item[key]) for key in ('min', 'median', 'max'))
                                     and 0 <= item['min'] <= item['median'] <= item['max'] < 40000, 'Scale process statistics differ')
                medians = [job['statistics'][metric]['median'] for job in group]
                stats.append(dict(mode=mode, size=size, metric=metric, n=len(group), process_medians=medians,
                                  min=min(medians), median=statistics.median(medians), max=max(medians)))
    return stats


def collect(build, output, configuration='Release', check=False, include_hybrid=False):
    spec = load_protocol(); source = runner.source_manifest(ROOT); jobs = []; table = []
    if include_hybrid: load_comparison_protocol()
    for round_id, size, mode in process_order(check, include_hybrid):
        short = dict(zip(COMPARISON_MODES, ('builder', 'ast', 'aot', 'hybrid')))[mode]
        directory = output / f'round-{round_id}' / f'{size}-{short}'; directory.mkdir(parents=True)
        executable = (build / configuration / f'gui_authoring_scale_{short}.exe').resolve(strict=True)
        command = [str(executable), '--size', str(size)] + (['--check'] if check else []) + (['--comparison'] if include_hybrid else [])
        receipt = directory / 'process.json'
        code = runner.main(['--id', f'p2-scale-{round_id}-{size}-{short}', '--framework', 'graphics-ui', '--workload', spec['case_id'],
                            '--configuration', configuration, '--timeout', '60', '--output', str(receipt), '--', *command])
        contract.require(code == 0, 'Scale native process failed; see receipt')
        record = json.loads(receipt.read_text(encoding='utf-8')); validate_process(record, executable, source, command=command)
        data = json.loads(record['stdout']); rows = validate_profile(data, mode, size, check, include_hybrid)
        profile = directory / 'profile.json'; contract.write_json(profile, data)
        jobs.append(dict(round=round_id, size=size, mode=mode, executable_sha256=record['executable']['sha256'],
                         receipt=receipt.relative_to(output).as_posix(), receipt_sha256=runner.sha256(receipt),
                         profile_sha256=runner.sha256(profile), statistics=summarize(rows)))
        table.extend(dict(round=round_id, mode=mode, size=size, cycle=row['cycle'], warmup=row['warmup'], **row['timings']) for row in rows)
    contract.require(runner.source_manifest(ROOT) == source, 'Scale source changed during collection')
    statistics_by_metric = aggregate(jobs, check, include_hybrid)
    with (output / 'samples.csv').open('x', encoding='utf-8', newline='') as stream:
        writer = csv.DictWriter(stream, fieldnames=['round', 'mode', 'size', 'cycle', 'warmup', *TIMINGS]); writer.writeheader(); writer.writerows(table)
    with (output / 'process-medians.csv').open('x', encoding='utf-8', newline='') as stream:
        fields = ['mode', 'size', 'metric', 'n', 'process_medians', 'min', 'median', 'max']; writer = csv.DictWriter(stream, fieldnames=fields); writer.writeheader(); writer.writerows(statistics_by_metric)
    return dict(schema_version=1, artifact_kind='authoring-scale-pilot', status='passed', run_kind='check' if check else 'pilot',
                protocol_sha256=runner.sha256(PROTOCOL), source_commit=runner.git(ROOT, 'rev-parse', 'HEAD'), jobs=jobs, statistics=statistics_by_metric,
                **(dict(comparison_protocol_sha256=runner.sha256(COMPARISON_PROTOCOL), execution_policies=dict(zip(COMPARISON_MODES,
                        ('retained', 'shared-environment', 'shared-environment', 'snapshot-style'))), allocation_bytes=None) if include_hybrid else {}),
                process_count=len(jobs), cycles=len(table), measured_cycles=sum(not row['warmup'] for row in table),
                verified_frames=len(table) * 3, independent_layout_ms=None, gpu_verified=False, ranking_allowed=False, architecture_selected=False,
                limitations=['All rows are recorded, including off-viewport rows; no virtualization or pixel/GPU rendering.',
                             'Prepare boundaries differ: Builder builds/layouts/reconciles; DSL and Hybrid also record paint and install snapshots.',
                             'Hybrid construct includes a fresh external style file read/parse/preflight per cycle; no shared style cache.',
                             'Retained counters are logical nodes; allocation bytes, peak memory and model transaction copies are not measured.',
                             'Compare prepare+record sums for complete frame production; pure layout time is unavailable.',
                             'Steady-clock wall intervals include allocations/copies and scheduling; not isolated CPU time.',
                             'Small local pilot without affinity/cache/other-work control; not an architecture or productivity ranking.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path); parser.add_argument('--configuration', default='Release')
    parser.add_argument('--check', action='store_true'); parser.add_argument('--unique-run', action='store_true')
    parser.add_argument('--include-hybrid', action='store_true', help='Require all four paths with shared DSL scopes and recorded execution policies')
    args = parser.parse_args(argv)
    output = args.output.resolve()
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-') + uuid.uuid4().hex[:12]
    created = False
    try:
        output.mkdir(parents=True, exist_ok=False); created = True
        summary = collect(args.build.resolve(), output, args.configuration, args.check, args.include_hybrid)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not created: print(f'Scale output unavailable: {error}', file=sys.stderr); return 1
        summary = dict(schema_version=1, artifact_kind='authoring-scale-pilot', status='failed', failure=str(error), ranking_allowed=False, architecture_selected=False)
    contract.write_json(output / 'summary.json', summary); print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())
