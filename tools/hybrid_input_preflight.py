"""Compare Hybrid callback-time and explicit preflight event types without timing instrumentation."""
import argparse
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as contract
import model_transaction_copy as model_copy
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = model_copy.ROOT
PROTOCOL = ROOT/'fixtures/hybrid-input-preflight.json'
POLICIES = ['callback-type','preflight-type']
PROBES = model_copy.PROBES
SIZES = model_copy.SIZES


def load_protocol():
    data = json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected = dict(schema_version=1,case_id='p2-hybrid-input-preflight-v1',base_protocol=model_copy.PROTOCOL.name,
                    policies=POLICIES,probes=PROBES,sizes=SIZES,order='size-policy-probe',default_policy='callback-type',
                    metadata='explicit-event-variant-type',timings=None,allocation_bytes=None,ranking_allowed=False)
    contract.require(contract.same_typed(data,expected),'Hybrid input protocol differs')
    return data


def expected_record(size, policy, probe):
    load_protocol(); contract.require(policy in POLICIES,'Hybrid input policy differs')
    data = model_copy.expected_record('hybrid-cpp-style',size,probe)
    data.update(input_protocol_sha256=runner.sha256(PROTOCOL),input_policy=policy,registered_typed_inputs=size)
    if policy == 'preflight-type' and probe == 'counts':
        data['steps'][2]['counters'] = dict.fromkeys(model_copy.COUNTERS,0)
    return data


def validate_record(data, size, policy, probe):
    contract.require(contract.same_typed(data,expected_record(size,policy,probe)),'Hybrid preflight copy/metadata/rollback/frame differs')
    return dict(verified_frames=7,rollback_checks=3,copies=sum(step['counters']['copies'] for step in data['steps']) if probe == 'counts' else None,
                ranking_allowed=False,architecture_selected=False,gpu_verified=False)


def process_order():
    return [(size,policy,probe) for size in SIZES for policy in POLICIES for probe in PROBES]


def collect(build,output,configuration='Release'):
    spec = load_protocol(); source = runner.source_manifest(ROOT); commit = runner.git(ROOT,'rev-parse','HEAD'); jobs = []; frames = {}; totals = {policy:dict.fromkeys(model_copy.COUNTERS,0) for policy in POLICIES}
    for size,policy,probe in process_order():
        short = 'preflight' if policy == 'preflight-type' else 'callback'
        directory = output/f'{size}-{short}-{probe}'; directory.mkdir()
        executable = (build/configuration/f'gui_hybrid_input_{short}_{probe}.exe').resolve(strict=True)
        command = [str(executable),'--size',str(size)]; receipt = directory/'process.json'
        code = runner.main(['--id',f'p2-hybrid-input-{size}-{short}-{probe}','--framework','graphics-ui','--workload',spec['case_id'],
                            '--configuration',configuration,'--timeout','30','--output',str(receipt),'--',*command])
        contract.require(code == 0,'Hybrid input native process failed; see receipt')
        process = json.loads(receipt.read_text(encoding='utf-8')); validate_process(process,executable,source,command)
        contract.require(process['source_commit'] == commit,'Hybrid input source commit changed')
        data = json.loads(process['stdout']); validation = validate_record(data,size,policy,probe)
        with (directory/'recording.json').open('x',encoding='utf-8',newline='\n') as stream: stream.write(process['stdout'])
        contract.write_json(directory/'validation.json',validation)
        jobs.append(dict(size=size,policy=policy,probe=probe,**validation,executable_sha256=runner.sha256(executable),receipt=receipt.relative_to(output).as_posix(),
                         receipt_sha256=runner.sha256(receipt),recording_sha256=runner.sha256(directory/'recording.json'),validation_sha256=runner.sha256(directory/'validation.json')))
        frames[size,policy,probe] = [step['frame'] for step in data['steps']]
        if probe == 'counts':
            for step in data['steps']:
                for key in model_copy.COUNTERS: totals[policy][key] += step['counters'][key]
    for size,policy,probe in process_order():
        contract.require(frames[size,policy,probe] == frames[size,'callback-type','control'],'Hybrid input policies/probes frame differs')
    for policy in POLICIES:
        for probe in PROBES:
            contract.require(len({job['executable_sha256'] for job in jobs if job['policy'] == policy and job['probe'] == probe}) == 1,'Hybrid input binary changed across sizes')
    contract.require(runner.source_manifest(ROOT) == source,'Hybrid input source changed during collection')
    return dict(schema_version=1,artifact_kind='hybrid-input-preflight',status='passed',protocol_sha256=runner.sha256(PROTOCOL),
                source_commit=commit,jobs=jobs,process_count=len(jobs),verified_frames=len(jobs)*7,rollback_checks=len(jobs)*3,
                totals=totals,default_policy=spec['default_policy'],timings=None,allocation_bytes=None,ranking_allowed=False,architecture_selected=False,gpu_verified=False,
                limitations=['Explicit event-type metadata is opt-in; untyped callbacks retain callback-time validation.',
                             'Both policies use the same metadata-bearing source; this is not a timing comparison with archived binaries.',
                             'Only variant type is checked before staging; domain validation and model transaction rollback remain inside staging.',
                             'Staging-copy and logical payload counters do not measure all object copies, allocations or memory bytes.',
                             'The experimental policy is enabled only on private study targets; default Hybrid behavior remains callback-time.'])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__); parser.add_argument('--build',required=True,type=Path); parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--configuration',default='Release'); parser.add_argument('--unique-run',action='store_true'); args = parser.parse_args(argv)
    output = args.output.resolve(); created = False
    if args.unique_run: output /= datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False); created = True
        summary = collect(args.build.resolve(),output,args.configuration)
    except (ValueError,KeyError,TypeError,OSError) as error:
        if not created: print(f'Hybrid input output unavailable: {error}',file=sys.stderr); return 1
        summary = dict(status='failed',failure=str(error),ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary); print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))))
    return 0 if summary['status'] == 'passed' else 1


if __name__ == '__main__': raise SystemExit(main())
