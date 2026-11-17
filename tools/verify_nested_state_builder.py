"""Validate actual Builder nested state/Frames against the independent shared oracle."""
import argparse
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_nested_state as protocol
import authoring_prototypes as base
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT = base.ROOT


def validate_record(record):
    header = dict(schema_version=1, case_id='p2-nested-state-lifecycle-v1', mode='builder', origin='native-candidate',
                  protocol_sha256=runner.sha256(protocol.PROTOCOL), tokens_sha256=runner.sha256(ROOT/'fixtures/tokens.json'))
    protocol.equal(set(record), set(header)|{'steps', 'execution'}, 'Nested Builder record fields differ')
    for key, value in header.items():
        protocol.equal(record[key], value, 'Nested Builder '+key+' differs')
    expected = protocol.reference_trace()
    protocol.equal(record['steps'], expected, 'Nested Builder state/lifecycle/Frame differs')
    execution = record['execution']
    counts = ('prepare_calls', 'checkpoint_frames', 'callback_calls', 'successful_callbacks', 'native_created', 'native_destroyed',
              'native_live', 'native_rebuilds', 'expired_owner_witnesses')
    protocol.equal(set(execution), set(counts)|{'retained_frame_unchanged'}, 'Nested Builder execution fields differ')
    for name in counts:
        base.require(type(execution[name]) is int and execution[name] >= 0, 'Nested Builder counter differs: '+name)
    sent = sum(r['status']=='sent' for step in expected for r in step['results'])
    callbacks = sum(r['status'] in ('sent', 'rejected-type', 'rejected-overflow') and r['op'] in ('send', 'send_saved') for step in expected for r in step['results'])
    frames = sum(len(step['frames']) for step in expected)
    for key, value in dict(checkpoint_frames=frames, callback_calls=callbacks, successful_callbacks=sent,
                           prepare_calls=frames+callbacks, native_live=0, expired_owner_witnesses=3, retained_frame_unchanged=True).items():
        protocol.equal(execution[key], value, 'Nested Builder execution '+key+' differs')
    base.require(execution['native_created']==execution['native_destroyed']>0, 'Nested Builder native instances leaked')
    base.require(0<execution['native_rebuilds']<=execution['prepare_calls'], 'Nested Builder rebuild count differs')
    final = expected[-1]['owners']
    return dict(status='passed', mode='builder', native_verified=True, verified_checkpoints=len(expected), verified_actions=76,
                verified_frames=frames, owners=3, logical_created=sum(o['created'] for o in final), logical_released=sum(o['released'] for o in final),
                final_live=0, execution=execution, gpu_verified=False, ranking_allowed=False, architecture_selected=False,
                limitations=['Explicit native-host research state; no selected product API or automatic component-state syntax.',
                             'Only Builder verified; AST/AOT copy/shared and Hybrid remain pending.',
                             'Logical and retained View instance counts are not heap bytes; no timing or GPU measurement.',
                             'JSON alone does not establish independence; process provenance and candidate source review are required.'])


def collect(executable, output, configuration='Release'):
    source = runner.source_manifest(ROOT)
    receipt = output/'process.json'
    code = runner.main(['--id', 'p2-nested-builder', '--framework', 'graphics-ui', '--workload', 'p2-nested-state-lifecycle-v1',
                        '--configuration', configuration, '--timeout', '30', '--output', str(receipt), '--', str(executable)])
    base.require(code==0, 'Nested Builder process failed; see receipt')
    process = json.loads(receipt.read_text(encoding='utf-8'))
    validate_process(process, executable, source)
    validation = validate_record(json.loads(process['stdout']))
    base.require(runner.source_manifest(ROOT)==source, 'Nested Builder source changed during verification')
    with (output/'recording.json').open('x', encoding='utf-8', newline='\n') as stream:
        stream.write(process['stdout'])
    base.write_json(output/'validation.json', validation)
    return dict(schema_version=1, artifact_kind='nested-builder-validation', status='passed', source_commit=process['source_commit'],
                source_sha256=source, executable_sha256=process['executable']['sha256'], native_processes=1, **{k:v for k,v in validation.items() if k!='status'},
                receipt_sha256=runner.sha256(receipt), recording_sha256=runner.sha256(output/'recording.json'), validation_sha256=runner.sha256(output/'validation.json'))


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--executable', type=Path, required=True); parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--configuration', default='Release'); parser.add_argument('--unique-run', action='store_true'); args=parser.parse_args(argv)
    output=args.output.resolve(); created=False
    if args.unique_run:
        output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True, exist_ok=False); created=True
        summary=collect(args.executable.resolve(strict=True), output, args.configuration)
    except (OSError, ValueError, TypeError, KeyError) as error:
        if not created:
            print(f'Nested Builder output unavailable: {error}', file=sys.stderr); return 1
        summary=dict(status='failed', failure=str(error), native_verified=False, ranking_allowed=False)
    base.write_json(output/'summary.json', summary)
    print(json.dumps(dict(status=summary['status'], summary=str(output/'summary.json'))))
    return 0 if summary['status']=='passed' else 1


if __name__=='__main__': raise SystemExit(main())
