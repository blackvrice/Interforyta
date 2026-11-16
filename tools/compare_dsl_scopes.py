"""Compare copied and shared evaluation scopes, separating counting from uninstrumented timing."""
import argparse
import csv
import datetime
import json
import math
from pathlib import Path
import statistics
import sys
import uuid

import authoring_scale as scale
import authoring_prototypes as contract
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = scale.ROOT
PROTOCOL = ROOT / 'fixtures/dsl-scope-study.json'
MODES = ['ast-interpreter', 'cpp-aot']
POLICIES = ['copy-environment', 'shared-environment']
COUNTERS = ['forks', 'deep_environment_copies', 'collection_records_copied', 'scalar_bindings_copied',
            'bindings_written', 'lookups', 'local_hits', 'global_hits', 'missing_lookups']


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=2, case_id='p2-dsl-scope-study-v2', modes=MODES, policies=POLICIES,
                    sizes=scale.SIZES, process_rounds=3, counter_process_rounds=1,
                    order='reverse-size-mode-policy-pairs-each-round', timing_counters_enabled=False,
                    default_policy='shared-environment', ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'Scope study protocol differs')
    return data


def expected_counts(size, policy):
    shared = policy == 'shared-environment'
    # Three frames, each repeat N + Row N + MetricValue N. Initial global scalar schema has 22 bindings.
    return dict(forks=9 * size, deep_environment_copies=0 if shared else 9 * size,
                collection_records_copied=0 if shared else 9 * size * size,
                scalar_bindings_copied=0 if shared else 9 * size * 22,
                bindings_written=36 * size, lookups=48 * size, local_hits=48 * size if shared else 0,
                global_hits=0 if shared else 48 * size, missing_lookups=0)


def validate_profile(data, mode, size, policy, probe, check=False):
    load_protocol()
    contract.require(mode in MODES and policy in POLICIES and probe in ('counts', 'timing'), 'Scope profile identity differs')
    extension = dict(scope_protocol_sha256=runner.sha256(PROTOCOL), scope_policy=policy, scope_probe='counters' if probe == 'counts' else 'timing')
    for key, value in extension.items(): contract.require(contract.same_typed(data.get(key), value), f'Scope {key} differs')
    clean = {key: value for key, value in data.items() if key not in extension}
    clean['samples'] = []
    for row in data['samples']:
        contract.require('scope_counters' in row, 'Scope row counters missing')
        contract.require(contract.same_typed(row['scope_counters'], expected_counts(size, policy) if probe == 'counts' else None), 'Scope counters differ or contaminate timing')
        clean['samples'].append({key: value for key, value in row.items() if key != 'scope_counters'})
    scale.validate_profile(clean, mode, size, check=check or probe == 'counts')
    return data['samples']


def process_order(check=False):
    pairs = [(size, mode, policy) for size in scale.SIZES for mode in MODES for policy in POLICIES]
    return [('counts', 1, *pair) for pair in pairs] + [('timing', round_id, *pair)
        for round_id in range(1, 2 if check else 4) for pair in (pairs if round_id % 2 else list(reversed(pairs)))]


def aggregate(jobs, check=False):
    contract.require([(job['probe'], job['round'], job['size'], job['mode'], job['policy']) for job in jobs] == process_order(check), 'Scope process order/count differs')
    result = []
    for mode in MODES:
        for policy in POLICIES:
            for probe in ('counts', 'timing'):
                selected = [job for job in jobs if job['mode'] == mode and job['policy'] == policy and job['probe'] == probe]
                contract.require(len({job['executable_sha256'] for job in selected}) == 1, 'Scope executable changed between runs')
            for size in scale.SIZES:
                group = [job for job in jobs if job['probe'] == 'timing' and job['mode'] == mode and job['policy'] == policy and job['size'] == size]
                for metric in scale.TIMINGS + scale.DERIVED:
                    medians = []
                    for job in group:
                        item = job['statistics'][metric]
                        contract.require(type(item['n']) is int and item['n'] == (1 if check else 10), 'Scope sample count differs')
                        contract.require(all(type(item[key]) in (int, float) and math.isfinite(item[key]) for key in ('min', 'median', 'max'))
                                         and 0 <= item['min'] <= item['median'] <= item['max'] < 40000, 'Scope statistics invalid')
                        medians.append(item['median'])
                    result.append(dict(mode=mode, policy=policy, size=size, metric=metric, n=len(medians), process_medians=medians,
                                       min=min(medians), median=statistics.median(medians), max=max(medians)))
    return result


def collect(build, output, configuration='Release', check=False):
    spec = load_protocol(); source = runner.source_manifest(ROOT); jobs = []; rows_csv = []; counts_csv = []
    for probe, round_id, size, mode, policy in process_order(check):
        short_mode = 'ast' if mode == 'ast-interpreter' else 'aot'; short_policy = 'copy' if policy == 'copy-environment' else 'shared'
        directory = output / probe / f'round-{round_id}' / f'{size}-{short_mode}-{short_policy}'; directory.mkdir(parents=True)
        executable = (build / configuration / f'gui_scope_{short_mode}_{short_policy}_{probe}.exe').resolve(strict=True)
        command = [str(executable), '--size', str(size)] + (['--check'] if check or probe == 'counts' else [])
        receipt = directory / 'process.json'
        code = runner.main(['--id', f'p2-scope-{probe}-{round_id}-{size}-{short_mode}-{short_policy}', '--framework', 'graphics-ui',
                            '--workload', spec['case_id'], '--configuration', configuration, '--timeout', '60', '--output', str(receipt), '--', *command])
        contract.require(code == 0, 'Scope native process failed; see receipt')
        record = json.loads(receipt.read_text(encoding='utf-8')); validate_process(record, executable, source, command=command)
        data = json.loads(record['stdout']); rows = validate_profile(data, mode, size, policy, probe, check)
        profile = directory / 'profile.json'; contract.write_json(profile, data)
        jobs.append(dict(probe=probe, round=round_id, size=size, mode=mode, policy=policy, executable_sha256=record['executable']['sha256'],
                         receipt=receipt.relative_to(output).as_posix(), receipt_sha256=runner.sha256(receipt), profile_sha256=runner.sha256(profile),
                         statistics=scale.summarize(rows) if probe == 'timing' else None,
                         scope_counters=rows[0]['scope_counters'] if probe == 'counts' else None))
        for row in rows:
            identity = dict(round=round_id, mode=mode, policy=policy, size=size, cycle=row['cycle'], warmup=row['warmup'])
            if probe == 'counts': counts_csv.append(dict(**identity, **row['scope_counters']))
            else: rows_csv.append(dict(**identity, **row['timings']))
    contract.require(runner.source_manifest(ROOT) == source, 'Scope source changed while collecting')
    stats = aggregate(jobs, check)
    for name, rows, fields in (('samples.csv', rows_csv, scale.TIMINGS), ('counts.csv', counts_csv, COUNTERS)):
        with (output / name).open('x', encoding='utf-8', newline='') as stream:
            writer = csv.DictWriter(stream, fieldnames=['round', 'mode', 'policy', 'size', 'cycle', 'warmup', *fields]); writer.writeheader(); writer.writerows(rows)
    with (output / 'process-medians.csv').open('x', encoding='utf-8', newline='') as stream:
        writer = csv.DictWriter(stream, fieldnames=['mode', 'policy', 'size', 'metric', 'n', 'process_medians', 'min', 'median', 'max']); writer.writeheader(); writer.writerows(stats)
    return dict(schema_version=1, artifact_kind='dsl-scope-study', status='passed', run_kind='check' if check else 'pilot',
                protocol_sha256=runner.sha256(PROTOCOL), source_commit=runner.git(ROOT, 'rev-parse', 'HEAD'), jobs=jobs, statistics=stats,
                timing_processes=sum(job['probe'] == 'timing' for job in jobs), counter_processes=sum(job['probe'] == 'counts' for job in jobs),
                timing_cycles=len(rows_csv), timing_measured_cycles=sum(not row['warmup'] for row in rows_csv), counter_cycles=len(counts_csv),
                verified_frames=(len(rows_csv) + len(counts_csv)) * 3, independent_layout_ms=None,
                default_policy=spec['default_policy'], ranking_allowed=False, architecture_selected=False, gpu_verified=False,
                limitations=['Counts cover evaluation scope forks, not model transaction copies, allocation bytes or all Value/string copies.',
                             'Counter binaries are separate; their timings are excluded from performance summaries.',
                             'Current copy/shared implementations use the same scope wrapper; earlier archived timings are historical context only.',
                             'Shared root data is borrowed only during synchronous evaluation; snapshots and event arguments remain owned.',
                             'Local serial wall-time pilot without affinity/cache/other-work control; no GPU or pure layout timing.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path); parser.add_argument('--configuration', default='Release')
    parser.add_argument('--check', action='store_true'); parser.add_argument('--unique-run', action='store_true'); args = parser.parse_args(argv)
    output = args.output.resolve()
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-') + uuid.uuid4().hex[:12]
    created = False
    try:
        output.mkdir(parents=True, exist_ok=False); created = True
        summary = collect(args.build.resolve(), output, args.configuration, args.check)
    except (ValueError, KeyError, TypeError, OSError) as error:
        if not created: print(f'Scope output unavailable: {error}', file=sys.stderr); return 1
        summary = dict(schema_version=1, artifact_kind='dsl-scope-study', status='failed', failure=str(error), ranking_allowed=False, architecture_selected=False)
    contract.write_json(output / 'summary.json', summary); print(json.dumps(dict(status=summary['status'], summary=str(output / 'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())
