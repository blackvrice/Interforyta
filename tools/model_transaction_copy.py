"""Count actual transaction staging-copy sites separately from uninstrumented control processes."""
import argparse
import copy
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as contract
import authoring_scale as scale
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = scale.ROOT
PROTOCOL = ROOT / 'fixtures/model-transaction-copy.json'
MODES = scale.COMPARISON_MODES
SIZES = scale.SIZES
PROBES = ['counts', 'control']
PHASES = ['initial', 'missing_handle', 'typed_rejected', 'missing_id_rejected', 'partial_write_rejected', 'incremented', 'idle']
COUNTERS = ['attempts', 'copies', 'records', 'fields', 'scalars', 'unclassified']


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1, case_id='p2-model-transaction-copy-v1', modes=MODES, sizes=SIZES, probes=PROBES,
                    order='size-mode-probe', phases=PHASES, dsl_policy='shared-environment', probe='staging-copy-sites',
                    timings=None, allocation_bytes=None, ranking_allowed=False)
    contract.require(contract.same_typed(data, expected), 'Transaction copy protocol differs')
    return data


def expected_counters(mode, size, phase):
    copies = int(phase in ('missing_id_rejected', 'partial_write_rejected', 'incremented') or
                 phase == 'typed_rejected' and mode == 'hybrid-cpp-style')
    return dict(attempts=copies, copies=copies, records=size*copies, fields=3*size*copies,
                scalars=22*copies if mode in ('ast-interpreter', 'cpp-aot') else 0, unclassified=0)


def expected_record(mode, size, probe):
    spec = load_protocol()
    contract.require(mode in MODES and type(size) is int and size in SIZES and probe in PROBES, 'Transaction copy identity differs')
    frames = scale.expected_frames(size); steps = []
    for index, phase in enumerate(PHASES):
        frame = copy.deepcopy(frames[int(index >= 5)]); frame['sequence'] = index; frame['event'] = phase
        steps.append(dict(phase=phase, counters=expected_counters(mode,size,phase) if probe == 'counts' else None, frame=frame))
    return dict(schema_version=1, case_id=spec['case_id'], protocol_sha256=runner.sha256(PROTOCOL), mode=mode, size=size,
                execution_policy='retained' if mode == 'cpp-builder' else 'snapshot-style' if mode == 'hybrid-cpp-style' else spec['dsl_policy'],
                probe=probe, timings=None, allocation_bytes=None, steps=steps,
                execution=dict(frontend_calls=int(mode == 'ast-interpreter'), interpreted_frames=7 if mode == 'ast-interpreter' else 0,
                               compiled_frames=7 if mode == 'cpp-aot' else 0,
                               **(dict(native_frames=7,style_revision=1,style_load_attempts=1,style_load_successes=1) if mode == 'hybrid-cpp-style' else {})),
                teardown_counters=dict.fromkeys(COUNTERS,0) if probe == 'counts' else None,
                teardown_rejected=True, retained_frame_preserved=True, rollback_checks=3)


def validate_record(data, mode, size, probe):
    contract.require(contract.same_typed(data,expected_record(mode,size,probe)), 'Transaction copy count/rollback/frame differs')
    return dict(verified_frames=7, rollback_checks=3, copies=sum(step['counters']['copies'] for step in data['steps']) if probe == 'counts' else None,
                ranking_allowed=False, architecture_selected=False, gpu_verified=False)


def process_order():
    return [(size,mode,probe) for size in SIZES for mode in MODES for probe in PROBES]


def collect(build, output, configuration='Release'):
    spec = load_protocol(); source = runner.source_manifest(ROOT); commit = runner.git(ROOT,'rev-parse','HEAD'); jobs = []; frames = {}; totals = dict.fromkeys(COUNTERS,0)
    for size,mode,probe in process_order():
        short = dict(zip(MODES,('builder','ast','aot','hybrid')))[mode]
        directory = output/f'{size}-{short}-{probe}'; directory.mkdir()
        executable = (build/configuration/f'gui_model_copy_{short}_{probe}.exe').resolve(strict=True)
        command = [str(executable),'--size',str(size)]; receipt = directory/'process.json'
        code = runner.main(['--id',f'p2-model-copy-{size}-{short}-{probe}','--framework','graphics-ui','--workload',spec['case_id'],
                            '--configuration',configuration,'--timeout','30','--output',str(receipt),'--',*command])
        contract.require(code == 0,'Transaction copy native process failed; see receipt')
        process = json.loads(receipt.read_text(encoding='utf-8')); validate_process(process,executable,source,command)
        contract.require(process['source_commit'] == commit,'Transaction copy source commit changed')
        data = json.loads(process['stdout']); validation = validate_record(data,mode,size,probe)
        recording = directory/'recording.json'
        with recording.open('x',encoding='utf-8',newline='\n') as stream: stream.write(process['stdout'])
        contract.write_json(directory/'validation.json',validation)
        jobs.append(dict(size=size,mode=mode,probe=probe,**validation,executable_sha256=runner.sha256(executable),receipt=receipt.relative_to(output).as_posix(),
                         receipt_sha256=runner.sha256(receipt),recording_sha256=runner.sha256(recording),validation_sha256=runner.sha256(directory/'validation.json')))
        frames[size,mode,probe] = [step['frame'] for step in data['steps']]
        if probe == 'counts':
            for step in data['steps']:
                for key in COUNTERS: totals[key] += step['counters'][key]
    for size,mode,probe in process_order():
        contract.require(frames[size,mode,probe] == frames[size,'cpp-builder','control'],'Transaction copy/control candidate frame differs')
    for mode in MODES:
        for probe in PROBES:
            contract.require(len({job['executable_sha256'] for job in jobs if job['mode'] == mode and job['probe'] == probe}) == 1,'Transaction copy binary changed across sizes')
    contract.require(runner.source_manifest(ROOT) == source,'Transaction copy source changed during collection')
    return dict(schema_version=1,artifact_kind='model-transaction-copy-counts',status='passed',protocol_sha256=runner.sha256(PROTOCOL),source_commit=commit,
                jobs=jobs,process_count=len(jobs),count_processes=12,control_processes=12,verified_frames=len(jobs)*7,rollback_checks=len(jobs)*3,
                totals=totals,timings=None,allocation_bytes=None,ranking_allowed=False,architecture_selected=False,gpu_verified=False,
                limitations=['Copies count completed transaction staging copies at instrumented engine sites, not all object or string copy constructors.',
                             'Payload records/fields/scalars describe the copied model shape; they are not heap allocation counts or bytes.',
                             'Counters reset before each registered phase; they are thread-local process observations, not owner lifetime totals.',
                             'Control binaries omit counter sites; neither probe emits timing and no speed or memory ranking is supported.',
                             'Successful staging copies that later abort are counted; allocation/copy-constructor failure injection is outside this pilot.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True); parser.add_argument('--configuration',default='Release'); parser.add_argument('--unique-run',action='store_true')
    args = parser.parse_args(argv); output = args.output.resolve(); created = False
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False); created = True
        summary = collect(args.build.resolve(),output,args.configuration)
    except (ValueError,KeyError,TypeError,OSError) as error:
        if not created: print(f'Transaction copy output unavailable: {error}',file=sys.stderr); return 1
        summary = dict(status='failed',failure=str(error),ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary); print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())
