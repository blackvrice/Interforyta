"""Compare whole-model and immutable shared-row staging with explicit pointer-table copy accounting."""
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
PROTOCOL = ROOT/'fixtures/hybrid-row-staging.json'
POLICIES = ['whole-model','shared-rows']
PROBES = ['counts','control']
SIZES = [8,32,128]
PHASES = ['initial','missing_handle','typed_rejected','missing_id_rejected','partial_write_rejected','incremented_last','incremented_first','idle']
COUNTERS = ['model_copies','root_refs_copied','table_copies','pointer_slots_copied','row_copies','row_fields_copied']


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1,case_id='p2-hybrid-row-staging-v1',policies=POLICIES,probes=PROBES,sizes=SIZES,phases=PHASES,
                    input_policy='preflight-type',order='size-policy-probe',scope='value-updates-only',timings=None,allocation_bytes=None,ranking_allowed=False)
    contract.require(contract.same_typed(data,expected),'Row staging protocol differs')
    return data


def expected_counts(size,policy,index):
    staged = int(index in (3,4,5,6)); edited = int(index in (4,5,6)); shared = policy == 'shared-rows'
    rows = edited if shared else size*staged
    return dict(model_copies=staged,root_refs_copied=staged if shared else 0,table_copies=edited if shared else 0,
                pointer_slots_copied=size*edited if shared else 0,row_copies=rows,row_fields_copied=rows*3)


def expected_record(size,policy,probe):
    spec = load_protocol(); contract.require(type(size) is int and size in SIZES and policy in POLICIES and probe in PROBES,'Row staging identity differs')
    reference = scale.expected_frames(size); tokens = json.loads((ROOT/'fixtures/tokens.json').read_text(encoding='utf-8')); steps = []
    for index,phase in enumerate(PHASES):
        nodes = copy.deepcopy(reference[int(index>=5)]['nodes'])
        if index >= 6: nodes[2].update(value=1,text='Item 0: 1')
        frame = contract.frame('dashboard',index,phase,1440,900,True,nodes,tokens)
        steps.append(dict(phase=phase,counters=expected_counts(size,policy,index) if probe == 'counts' else None,frame=frame))
    return dict(schema_version=1,case_id=spec['case_id'],protocol_sha256=runner.sha256(PROTOCOL),policy=policy,probe=probe,size=size,
                input_policy=spec['input_policy'],scope=spec['scope'],timings=None,allocation_bytes=None,steps=steps,
                execution=dict(native_frames=8,registered_typed_inputs=size,style_revision=1,style_load_attempts=1,style_load_successes=1),
                teardown_counters=dict.fromkeys(COUNTERS,0) if probe == 'counts' else None,teardown_rejected=True,retained_frame_preserved=True,rollback_checks=3)


def validate_record(data,size,policy,probe):
    contract.require(contract.same_typed(data,expected_record(size,policy,probe)),'Row staging copies/rollback/frame differs')
    return dict(verified_frames=8,rollback_checks=3,ranking_allowed=False,architecture_selected=False,gpu_verified=False)


def process_order():
    return [(size,policy,probe) for size in SIZES for policy in POLICIES for probe in PROBES]


def collect(build,output,configuration='Release'):
    spec = load_protocol(); source = runner.source_manifest(ROOT); commit = runner.git(ROOT,'rev-parse','HEAD'); jobs = []; frames = {}; totals = {policy:dict.fromkeys(COUNTERS,0) for policy in POLICIES}
    for size,policy,probe in process_order():
        short = 'shared' if policy == 'shared-rows' else 'whole'; directory = output/f'{size}-{short}-{probe}'; directory.mkdir()
        executable = (build/configuration/f'gui_row_staging_{short}_{probe}.exe').resolve(strict=True); command = [str(executable),'--size',str(size)]; receipt = directory/'process.json'
        code = runner.main(['--id',f'p2-row-staging-{size}-{short}-{probe}','--framework','graphics-ui','--workload',spec['case_id'],
                            '--configuration',configuration,'--timeout','30','--output',str(receipt),'--',*command])
        contract.require(code == 0,'Row staging native process failed; see receipt')
        process = json.loads(receipt.read_text(encoding='utf-8')); validate_process(process,executable,source,command)
        contract.require(process['source_commit'] == commit,'Row staging source commit changed')
        data = json.loads(process['stdout']); validation = validate_record(data,size,policy,probe)
        with (directory/'recording.json').open('x',encoding='utf-8',newline='\n') as stream: stream.write(process['stdout'])
        contract.write_json(directory/'validation.json',validation)
        jobs.append(dict(size=size,policy=policy,probe=probe,**validation,executable_sha256=runner.sha256(executable),receipt=receipt.relative_to(output).as_posix(),
                         receipt_sha256=runner.sha256(receipt),recording_sha256=runner.sha256(directory/'recording.json'),validation_sha256=runner.sha256(directory/'validation.json')))
        frames[size,policy,probe] = [row['frame'] for row in data['steps']]
        if probe == 'counts':
            for row in data['steps']:
                for key in COUNTERS: totals[policy][key] += row['counters'][key]
    for size,policy,probe in process_order(): contract.require(frames[size,policy,probe] == frames[size,'whole-model','control'],'Row staging policy/control output differs')
    for policy in POLICIES:
        for probe in PROBES:
            contract.require(len({j['executable_sha256'] for j in jobs if j['policy']==policy and j['probe']==probe}) == 1,'Row staging binary changed across sizes')
    contract.require(runner.source_manifest(ROOT)==source,'Row staging source changed during collection')
    return dict(schema_version=1,artifact_kind='hybrid-row-staging',status='passed',protocol_sha256=runner.sha256(PROTOCOL),source_commit=commit,
                jobs=jobs,process_count=len(jobs),verified_frames=len(jobs)*8,rollback_checks=len(jobs)*3,totals=totals,
                timings=None,allocation_bytes=None,ranking_allowed=False,architecture_selected=False,gpu_verified=False,
                limitations=['Counts observe completed Model/Row copy constructors and explicit pointer-table clones, not all Card/string copies or allocator activity.',
                             'Shared rows still clone N pointer slots for a successful edit and validate/render the whole model; this is not constant-time updating.',
                             'Old rows/tables are immutable and retained roots remain readable; insertion/deletion/reorder are outside this value-update pilot.',
                             'Control counters are null, and neither probe supplies timing or memory bytes.',
                             'Both policies use the same Hybrid View and preflight input policy; normal product targets and defaults are unchanged.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build',required=True,type=Path); parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--configuration',default='Release'); parser.add_argument('--unique-run',action='store_true'); args = parser.parse_args(argv)
    output = args.output.resolve(); created = False
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False); created = True; summary = collect(args.build.resolve(),output,args.configuration)
    except (ValueError,KeyError,TypeError,OSError) as error:
        if not created: print(f'Row staging output unavailable: {error}',file=sys.stderr); return 1
        summary = dict(status='failed',failure=str(error),ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary); print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))))
    return 0 if summary['status']=='passed' else 1


if __name__ == '__main__': raise SystemExit(main())
