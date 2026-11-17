"""Validate structural whole/shared row updates, immutable history and explicit creation/reference-copy counts."""
import argparse
import copy
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as contract
import hybrid_row_staging as row_study
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT=row_study.ROOT
PROTOCOL=ROOT/'fixtures/hybrid-row-structure.json'
POLICIES=row_study.POLICIES
PROBES=row_study.PROBES
SIZES=row_study.SIZES
PHASES=['initial','insert_added','reverse','increment_added','erase_added','removed_handle_rejected','reinsert_added','remounted_handle_rejected',
        'duplicate_rejected','missing_erase_rejected','bad_index_rejected','partial_insert_rejected','increment_reinserted_added','clear','cleared_handle_rejected',
        'reinsert_item0','old_key_handle_rejected','increment_item0','reverse_single','clear_again','idle_empty']
COUNTERS=[*row_study.COUNTERS,'row_creations','structural_table_builds','retained_pointer_copies']
STAGED={1,2,3,4,6,8,9,10,11,12,13,15,17,18,19}
BUILT={1,2,4,6,11,13,15,18,19}
EDITED={3,12,17}


def load_protocol():
    data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-hybrid-row-structure-v1',policies=POLICIES,probes=PROBES,sizes=SIZES,phases=PHASES,
                  input_policy='preflight-type',order='size-policy-probe',timings=None,allocation_bytes=None,ranking_allowed=False)
    contract.require(contract.same_typed(data,expected),'Row structure protocol differs'); return data


def expected_counts(size,policy,index,before):
    shared=policy=='shared-rows'; staged=int(index in STAGED); edited=int(index in EDITED); built=int(index in BUILT)
    rows=edited if shared else before*staged
    retained=0 if index in (13,19) else before-1 if index==4 else before
    return dict(model_copies=staged,root_refs_copied=staged if shared else 0,table_copies=edited if shared else 0,
                pointer_slots_copied=before*edited if shared else 0,row_copies=rows,row_fields_copied=rows*3,
                row_creations=size if index==0 else int(index in (1,6,11,15)),structural_table_builds=built if shared else 0,
                retained_pointer_copies=retained if shared and built else 0)


def expected_record(size,policy,probe):
    spec=load_protocol(); contract.require(type(size) is int and size in SIZES and policy in POLICIES and probe in PROBES,'Row structure identity differs')
    cards=[dict(id=f'item-{i}',title=f'Item {i}',value=i) for i in range(size)]
    tokens=json.loads((ROOT/'fixtures/tokens.json').read_text(encoding='utf-8')); steps=[]
    for index,phase in enumerate(PHASES):
        before=len(cards)
        if index==1: cards.insert(1,dict(id='added',title='Added',value=24))
        elif index in (2,18): cards.reverse()
        elif index in EDITED: next(c for c in cards if c['id']==('item-0' if index==17 else 'added'))['value']+=1
        elif index==4: cards.remove(next(c for c in cards if c['id']=='added'))
        elif index==6: cards.insert(0,dict(id='added',title='Added restored',value=7))
        elif index in (13,19): cards.clear()
        elif index==15: cards.insert(0,dict(id='item-0',title='Item new',value=2))
        nodes=[contract.node('dynamic.root','canvas',[0,0,1440,900]),contract.node('dynamic.title','label',[24,24,1000,32],'Dynamic cards')]
        for position,card in enumerate(cards):
            nodes.extend([contract.node('dynamic.card.'+card['id'],'metric',[24,100+100*position,600,56],card['title']+': '+str(card['value']),card['value']),
                          contract.node('dynamic.increment.'+card['id'],'button',[660,100+100*position,140,32],'Increment')])
        frame=contract.frame('dashboard',index,phase,1440,900,True,nodes,tokens)
        steps.append(dict(phase=phase,counters=expected_counts(size,policy,index,before) if probe=='counts' else None,cards=copy.deepcopy(cards),frame=frame))
    return dict(schema_version=1,case_id=spec['case_id'],protocol_sha256=runner.sha256(PROTOCOL),policy=policy,probe=probe,size=size,
                input_policy=spec['input_policy'],timings=None,allocation_bytes=None,steps=steps,
                execution=dict(native_frames=21,registered_typed_inputs=0,style_revision=1,style_load_attempts=1,style_load_successes=1),
                shared_identity_verified=True if policy=='shared-rows' else None,history_roots_verified=21 if policy=='shared-rows' else None,
                teardown_counters=dict.fromkeys(COUNTERS,0) if probe=='counts' else None,teardown_probe_frames=1,teardown_rejected=True,
                retained_frame_preserved=True,rollback_checks=4,stale_rejections=4)


def validate_record(data,size,policy,probe):
    contract.require(contract.same_typed(data,expected_record(size,policy,probe)),'Row structure state/count/identity/lifetime differs')
    return dict(verified_frames=21,teardown_probe_frames=1,rollback_checks=4,stale_rejections=4,ranking_allowed=False,architecture_selected=False,gpu_verified=False)


def process_order(): return [(size,policy,probe) for size in SIZES for policy in POLICIES for probe in PROBES]


def collect(build,output,configuration='Release'):
    spec=load_protocol(); source=runner.source_manifest(ROOT); commit=runner.git(ROOT,'rev-parse','HEAD'); jobs=[]; traces={}; totals={p:dict.fromkeys(COUNTERS,0) for p in POLICIES}
    for size,policy,probe in process_order():
        short='shared' if policy=='shared-rows' else 'whole'; directory=output/f'{size}-{short}-{probe}'; directory.mkdir()
        executable=(build/configuration/f'gui_row_structure_{short}_{probe}.exe').resolve(strict=True); command=[str(executable),'--size',str(size)]; receipt=directory/'process.json'
        code=runner.main(['--id',f'p2-row-structure-{size}-{short}-{probe}','--framework','graphics-ui','--workload',spec['case_id'],
                          '--configuration',configuration,'--timeout','30','--output',str(receipt),'--',*command])
        contract.require(code==0,'Row structure native process failed; see receipt')
        process=json.loads(receipt.read_text(encoding='utf-8')); validate_process(process,executable,source,command)
        contract.require(process['source_commit']==commit,'Row structure source commit changed')
        data=json.loads(process['stdout']); validation=validate_record(data,size,policy,probe)
        with (directory/'recording.json').open('x',encoding='utf-8',newline='\n') as stream: stream.write(process['stdout'])
        contract.write_json(directory/'validation.json',validation)
        jobs.append(dict(size=size,policy=policy,probe=probe,**validation,executable_sha256=runner.sha256(executable),receipt=receipt.relative_to(output).as_posix(),
                         receipt_sha256=runner.sha256(receipt),recording_sha256=runner.sha256(directory/'recording.json'),validation_sha256=runner.sha256(directory/'validation.json')))
        traces[size,policy,probe]=[(s['cards'],s['frame']) for s in data['steps']]
        if probe=='counts':
            for step in data['steps']:
                for key in COUNTERS: totals[policy][key]+=step['counters'][key]
    for size,policy,probe in process_order(): contract.require(traces[size,policy,probe]==traces[size,'whole-model','control'],'Row structure policies/controls differ')
    for policy in POLICIES:
        for probe in PROBES: contract.require(len({j['executable_sha256'] for j in jobs if j['policy']==policy and j['probe']==probe})==1,'Row structure binary changed across sizes')
    contract.require(runner.source_manifest(ROOT)==source,'Row structure source changed during collection')
    return dict(schema_version=1,artifact_kind='hybrid-row-structure',status='passed',protocol_sha256=runner.sha256(PROTOCOL),source_commit=commit,jobs=jobs,
                process_count=len(jobs),verified_frames=len(jobs)*21,teardown_probe_frames=len(jobs),rollback_checks=len(jobs)*4,stale_rejections=len(jobs)*4,
                totals=totals,timings=None,allocation_bytes=None,ranking_allowed=False,architecture_selected=False,gpu_verified=False,
                limitations=['Counters count completed Model/Row constructors, explicit table clones and registered structural table builds/reference copies, not all memory operations.',
                             'Fresh rows exclude Row copy/move constructors; structural retained references exclude new-row pointer moves and allocator activity.',
                             'History retention and separate teardown-owner frames are correctness probes; their time/memory is not a production performance sample.',
                             'Controls use null counters and both probes omit timing/memory bytes; normal product policies remain unchanged.'])


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__); parser.add_argument('--build',required=True,type=Path); parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--configuration',default='Release'); parser.add_argument('--unique-run',action='store_true'); args=parser.parse_args(argv)
    output=args.output.resolve(); created=False
    if args.unique_run: output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False); created=True; summary=collect(args.build.resolve(),output,args.configuration)
    except (ValueError,KeyError,TypeError,OSError) as error:
        if not created: print(f'Row structure output unavailable: {error}',file=sys.stderr); return 1
        summary=dict(status='failed',failure=str(error),ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary); print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))))
    return 0 if summary['status']=='passed' else 1


if __name__=='__main__': raise SystemExit(main())
