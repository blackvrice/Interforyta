"""Collect a registered headless AST/AOT pilot; elapsed wall intervals are not pure UI CPU/GPU time."""
import argparse
import csv
import json
import math
from pathlib import Path
import statistics
import sys

import authoring_prototypes as contract
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = Path(__file__).resolve().parents[1]
PROTOCOL = ROOT / 'fixtures/dsl-execution.json'
TIMINGS = ['prepare_wall_ms', 'fixture_wall_ms']
MEMORY = ['private_bytes', 'working_set_bytes', 'peak_working_set_bytes']


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-dsl-execution-pilot-v1', modes=['ast-interpreter', 'cpp-aot'],
                    process_rounds=3, warmup_cycles=10, sample_cycles=30, frames_per_cycle=17,
                    timing_fields=TIMINGS, memory_fields=MEMORY, order='reverse-modes-each-round', ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'DSL pilot protocol differs')
    return data


def expected_fingerprint():
    trace = contract.reference()
    trace.update(artifact_kind='candidate-recording', candidate='declarative-dsl')
    trace['fixture_sha256'] = dict(sorted(trace['fixture_sha256'].items()))
    wire = (json.dumps(trace, ensure_ascii=False, separators=(',', ':')) + '\n').encode('utf-8')
    value = 14695981039346656037
    for byte in wire:
        value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return f'{value:016x}'


def validate_profile(data, mode, spec):
    for key, expected in dict(schema_version=1, case_id=spec['case_id'], protocol_sha256=runner.sha256(PROTOCOL), mode=mode).items():
        contract.require(contract.same_typed(data[key], expected), f'DSL profile {key} differs')
    rows = data['samples']
    contract.require(type(rows) is list and len(rows) == 40, 'DSL profile sample count differs')
    fingerprint = expected_fingerprint()
    for index, row in enumerate(rows):
        expected = dict(cycle=index, warmup=index < spec['warmup_cycles'], frontend_calls=0 if mode == 'cpp-aot' else 2,
                        interpreted_frames=0 if mode == 'cpp-aot' else 17, compiled_frames=17 if mode == 'cpp-aot' else 0,
                        frames=17, trace_fnv1a64=fingerprint)
        for key, value in expected.items():
            contract.require(contract.same_typed(row[key], value), f'DSL profile row {index} {key} differs')
        for key in TIMINGS:
            value = row[key]
            contract.require(type(value) in (int, float) and math.isfinite(value) and 0 <= value < 20000, f'DSL profile invalid {key}')
        status = row['memory_status']
        contract.require(status == rows[0]['memory_status'], 'DSL memory capability changed')
        if status == 'win32-process-snapshot':
            contract.require(all(type(row[key]) is int and row[key] > 0 for key in MEMORY), 'DSL memory counters invalid')
            contract.require(row['peak_working_set_bytes'] >= row['working_set_bytes'], 'DSL peak working set differs')
        else:
            contract.require(status == 'unavailable-platform' and all(row[key] is None for key in MEMORY), 'DSL unsupported memory values must stay null')
    return rows


def summarize(rows):
    measured = [row for row in rows if row['warmup'] is False]
    contract.require(len(measured) == 30, 'DSL measured sample count differs')
    return {key: None if measured[0][key] is None else dict(n=30, min=min(row[key] for row in measured),
            median=statistics.median(row[key] for row in measured), max=max(row[key] for row in measured)) for key in TIMINGS + MEMORY}


def aggregate(jobs, spec):
    identities = [(job['round'], job['mode']) for job in jobs]
    expected = [(round_id, mode) for round_id in range(1, 4) for mode in (spec['modes'] if round_id % 2 else list(reversed(spec['modes'])))]
    contract.require(identities == expected, 'DSL missing/duplicate/reordered process')
    result = []
    for mode in spec['modes']:
        selected = [job for job in jobs if job['mode'] == mode]
        contract.require(len({job['executable_sha256'] for job in selected}) == 1, 'DSL binary changed between processes')
        for metric in TIMINGS + MEMORY:
            stats = [job['statistics'][metric] for job in selected]
            contract.require(all((stat is None) == (stats[0] is None) for stat in stats), 'DSL metric availability changed')
            if stats[0] is None:
                continue
            contract.require(all(type(stat['n']) is int and stat['n'] == 30 for stat in stats), 'DSL process sample count differs')
            contract.require(all(type(stat['median']) in (int, float) and math.isfinite(stat['median']) and stat['median'] >= 0 for stat in stats),
                             'DSL invalid process median')
            values = [stat['median'] for stat in stats]
            result.append(dict(mode=mode, metric=metric, n=3, process_medians=values, min=min(values),
                               median=statistics.median(values), max=max(values)))
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--configuration', default='Release')
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args(argv)
    output = args.output.resolve()
    try:
        output.mkdir(parents=True, exist_ok=False)
    except OSError as error:
        print(f'DSL pilot output unavailable: {error}', file=sys.stderr)
        return 1
    source = runner.source_manifest(ROOT)
    jobs, table = [], []
    try:
        spec = load_protocol()
        for round_id in range(1, 4):
            for mode in (spec['modes'] if round_id % 2 else list(reversed(spec['modes']))):
                name = 'ast' if mode == 'ast-interpreter' else 'aot'
                directory = output / f'round-{round_id}' / name
                executable = (args.build / 'prototypes/declarative-dsl' / args.configuration / f'gui_dsl_{name}_bench.exe').resolve()
                receipt = directory / 'process.json'
                code = runner.main(['--id', f'p2-dsl-cost-{name}-{round_id}', '--framework', 'graphics-ui', '--workload', spec['case_id'],
                                    '--configuration', args.configuration, '--timeout', '30', '--output', str(receipt), '--', str(executable)])
                contract.require(code == 0, 'DSL profiler process failed; preserve receipt')
                record = json.loads(receipt.read_text(encoding='utf-8'))
                validate_process(record, executable, source)
                data = json.loads(record['stdout'])
                rows = validate_profile(data, mode, spec)
                statistics_by_metric = summarize(rows)
                contract.write_json(directory / 'profile.json', data)
                jobs.append(dict(round=round_id, mode=mode, executable_sha256=record['executable']['sha256'],
                                 receipt=receipt.relative_to(output).as_posix(), receipt_sha256=runner.sha256(receipt),
                                 profile_sha256=runner.sha256(directory / 'profile.json'), statistics=statistics_by_metric))
                table.extend(dict(round=round_id, mode=mode, **row) for row in rows)
        contract.require(runner.source_manifest(ROOT) == source, 'DSL source changed during pilot')
        stats = aggregate(jobs, spec)
        for metric in TIMINGS + MEMORY:
            availability = [any(row['mode'] == mode and row['metric'] == metric for row in stats) for mode in spec['modes']]
            contract.require(availability[0] == availability[1], 'DSL cross-mode metric availability differs')
        with (output / 'samples.csv').open('x', encoding='utf-8', newline='') as stream:
            writer = csv.DictWriter(stream, fieldnames=list(table[0])); writer.writeheader(); writer.writerows(table)
        summary = dict(schema_version=1, artifact_kind='dsl-execution-pilot', status='passed', protocol_sha256=runner.sha256(PROTOCOL),
                       source_commit=runner.git(ROOT, 'rev-parse', 'HEAD'), processes=6, measured_cycles=180, warmup_cycles=60,
                       verified_cycles=240, frames_per_cycle=17, expected_trace_fnv1a64=expected_fingerprint(), jobs=jobs,
                       statistics=stats, samples_sha256=runner.sha256(output / 'samples.csv'), ranking_allowed=False,
                       limitations=['Intervals include domain setup/checks and logical recording, not pure CPU/layout or GPU time.',
                                    'Memory is a whole-process snapshot; peak working set is process-lifetime, not a fixture delta.',
                                    'Three process medians of 30 measured cycles are exploratory; user PC activity and caches are uncontrolled.',
                                    'FNV checks fixture wire compatibility; receipt/source/binary provenance uses SHA-256.'])
    except (ValueError, KeyError, TypeError, OSError) as error:
        summary = dict(schema_version=1, artifact_kind='dsl-execution-pilot', status='failed', failure=str(error), jobs=jobs, ranking_allowed=False)
    contract.write_json(output / 'summary.json', summary)
    print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__':
    raise SystemExit(main())
