"""Fresh native nested candidate verification. The shared oracle never runs in native hosts."""
import argparse
import datetime
import json
from pathlib import Path
import sys
import uuid
import authoring_nested_state as protocol
import authoring_prototypes as base
import run_experiment as runner
import verify_nested_state_builder as builder
from verify_authoring_candidate import validate_process

ROOT=base.ROOT
DSL_MODES=['ast-copy','ast-shared','aot-copy','aot-shared']
MODES=['builder',*DSL_MODES,'hybrid']


def validate_record(record,mode):
    base.require(mode in MODES, 'Nested mode is not implemented')
    if mode=='builder': return builder.validate_record(record)
    if mode=='hybrid': return validate_hybrid(record)
    header=dict(schema_version=1,case_id='p2-nested-state-lifecycle-v1',origin='native-candidate',mode=mode,
                protocol_sha256=runner.sha256(protocol.PROTOCOL),tokens_sha256=runner.sha256(ROOT/'fixtures/tokens.json'),
                dsl_source_sha256=runner.sha256(ROOT/'prototypes/declarative-dsl/nested_state.gui'))
    protocol.equal(set(record),set(header)|{'steps','execution'},'Native nested fields differ')
    for key,value in header.items():protocol.equal(record[key],value,'Native nested '+key+' differs')
    expected=protocol.reference_trace();protocol.equal(record['steps'],expected,'Native nested state/lifecycle/Frame differs')
    frames=sum(len(s['frames']) for s in expected)
    sent=sum(r['status']=='sent' for s in expected for r in s['results'])
    bindings=sum(r['status'] in ('sent','rejected-type','rejected-overflow') and r['op'] in ('send','send_saved') for s in expected for r in s['results'])
    e=record['execution'];integers=['prepare_calls','checkpoint_frames','binding_sends','action_callbacks','successful_callbacks','frontend_calls','interpreted_evaluations','compiled_evaluations',
                                   'scope_forks','deep_environment_copies','collection_records_copied','expired_owner_witnesses']
    protocol.equal(set(e),set(integers)|{'shared_scopes','retained_frame_unchanged'},'Native nested execution fields differ')
    for key in integers:base.require(type(e[key]) is int and e[key]>=0,'Invalid native nested counter: '+key)
    prepares=frames+bindings;compiled=mode.startswith('aot-');shared=mode.endswith('-shared')
    # Bound buttons reject external bool in the real Session handle before the Action callback.
    for key,value in dict(prepare_calls=prepares,checkpoint_frames=frames,binding_sends=bindings,action_callbacks=bindings-1,successful_callbacks=sent,
                          frontend_calls=0 if compiled else 3,interpreted_evaluations=0 if compiled else prepares,compiled_evaluations=prepares if compiled else 0,
                          shared_scopes=shared,expired_owner_witnesses=3,retained_frame_unchanged=True).items():
        protocol.equal(e[key],value,'Native nested execution '+key+' differs')
    base.require(e['scope_forks']>0,'Native nested evaluation scopes were not observed')
    if shared:
        protocol.equal(e['deep_environment_copies'],0,'Shared nested evaluation copied environment')
        protocol.equal(e['collection_records_copied'],0,'Shared nested evaluation copied rows')
    else:
        base.require(e['deep_environment_copies']==e['scope_forks'] and e['collection_records_copied']>0,'Copy nested evaluation path was not observed')
    final=expected[-1]['owners']
    return dict(status='passed',mode=mode,native_verified=True,verified_checkpoints=len(expected),verified_actions=76,verified_frames=frames,
                logical_owners=3,logical_created=sum(o['created'] for o in final),logical_released=sum(o['released'] for o in final),final_live=0,
                execution=e,gpu_verified=False,ranking_allowed=False,architecture_selected=False,
                limitations=['Explicit host-owned private Environment rows, not automatic language state hooks.',
                             'Whole Environment transaction staging is separate from copy/shared evaluation scope counts.',
                             'No heap-byte, timing, GPU or architecture-selection claim; source review remains required.'])


def validate_hybrid(record):
    header=dict(schema_version=1,case_id='p2-nested-state-lifecycle-v1',origin='native-candidate',mode='hybrid',protocol_sha256=runner.sha256(protocol.PROTOCOL),
                tokens_sha256=runner.sha256(ROOT/'fixtures/tokens.json'),style_sha256=runner.sha256(ROOT/'prototypes/hybrid-cpp-style/nested_state.gstyle'))
    protocol.equal(set(record),set(header)|{'steps','execution'},'Hybrid nested fields differ')
    for key,value in header.items():protocol.equal(record[key],value,'Hybrid nested '+key+' differs')
    expected=protocol.reference_trace();protocol.equal(record['steps'],expected,'Hybrid nested state/lifecycle/Frame differs')
    e=record['execution'];wanted=dict(prepare_calls=98,checkpoint_frames=76,callback_calls=22,successful_callbacks=20,native_evaluations=98,
                                    style_load_attempts=3,style_load_successes=3,style_revisions=3,expired_owner_witnesses=3,expired_style_witnesses=3,retained_frame_unchanged=True)
    protocol.equal(e,wanted,'Hybrid nested execution differs')
    return dict(status='passed',mode='hybrid',native_verified=True,verified_checkpoints=40,verified_actions=76,verified_frames=76,logical_owners=3,logical_created=47,logical_released=47,final_live=0,
                execution=e,gpu_verified=False,ranking_allowed=False,architecture_selected=False,
                limitations=['Explicit recursive typed host state, not a selected product component API.',
                             'Snapshot-binding prepare/evaluation is separate from checkpoint Frame recording.',
                             'No heap-byte, timing, GPU or architecture-selection claim; source review remains required.'])


def collect(executable,mode,output,configuration='Release'):
    source=runner.source_manifest(ROOT);receipt=output/'process.json'
    code=runner.main(['--id','p2-nested-'+mode,'--framework','graphics-ui','--workload','p2-nested-state-lifecycle-v1','--configuration',configuration,
                      '--timeout','30','--output',str(receipt),'--',str(executable)])
    base.require(code==0,'Native nested process failed; see receipt')
    p=json.loads(receipt.read_text(encoding='utf-8'));validate_process(p,executable,source);v=validate_record(json.loads(p['stdout']),mode)
    base.require(runner.source_manifest(ROOT)==source,'Source changed during native nested verification')
    with (output/'recording.json').open('x',encoding='utf-8',newline='\n') as stream:stream.write(p['stdout'])
    base.write_json(output/'validation.json',v)
    return dict(schema_version=1,artifact_kind='native-nested-state-validation',source_commit=p['source_commit'],source_sha256=source,executable_sha256=p['executable']['sha256'],
                native_processes=1,**v,receipt_sha256=runner.sha256(receipt),recording_sha256=runner.sha256(output/'recording.json'),validation_sha256=runner.sha256(output/'validation.json'))


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--executable',type=Path,required=True)
    parser.add_argument('--mode',choices=MODES,required=True);parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--configuration',default='Release');parser.add_argument('--unique-run',action='store_true');args=parser.parse_args(argv)
    output=args.output.resolve();created=False
    if args.unique_run:output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False);created=True;summary=collect(args.executable.resolve(strict=True),args.mode,output,args.configuration)
    except (OSError,ValueError,TypeError,KeyError) as error:
        if not created:print(f'Native nested output unavailable: {error}',file=sys.stderr);return 1
        summary=dict(status='failed',failure=str(error),native_verified=False,ranking_allowed=False)
    base.write_json(output/'summary.json',summary);print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))))
    return 0 if summary['status']=='passed' else 1


if __name__=='__main__':raise SystemExit(main())
