"""Validate native Model/History memory connection against observer-free Frame controls."""
import argparse
import datetime
import json
from pathlib import Path
import sys
import uuid

import allocation_observer as observer
import authoring_prototypes as contract
import hybrid_row_memory as memory
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT=memory.ROOT
PROTOCOL=ROOT/'fixtures/model-memory-gate.json'
MODES=['observed','control']


def equal(value,expected,message):contract.require(contract.same_typed(value,expected),message)


def load_protocol():
    memory.load_protocol();observer.load_protocol();data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-model-memory-gate-v1',stage='model-connection-correctness-gate',model_protocol_sha256=runner.sha256(memory.PROTOCOL),
                  observer_protocol_sha256=runner.sha256(observer.PROTOCOL),modes=MODES,rounds=1,case_count=72,process_count=144,
                  model_scope='isolated-model-input-validation-history',observer_scope='input-build-through-final-history-release',
                  history_policy='initial-and-successful-mutation-before-observe-fifo',frame_policy='control-only-current-reference-and-retained-replay',
                  observer_capacity=8192,event_capacity=32768,planned_pilot_processes=216,pilot_executed=False,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False)
    equal(data,expected,'Model memory gate protocol differs');return data


def frames(case):
    cards=memory.expected_cards(case);tokens=json.loads((ROOT/'fixtures/tokens.json').read_text(encoding='utf-8'));result=[]
    for step,(phase,items) in enumerate(zip(memory.history.SCENARIOS[case['scenario']],cards)):
        nodes=[contract.node('dynamic.root','canvas',[0,0,1440,900]),contract.node('dynamic.title','label',[24,24,1000,32],'Dynamic cards')]
        for index,item in enumerate(items):
            nodes.extend([contract.node('dynamic.card.'+item['id'],'metric',[24,100+100*index,600,56],item['title']+': '+str(item['value']),item['value']),
                          contract.node('dynamic.increment.'+item['id'],'button',[660,100+100*index,140,32],'Increment')])
        result.append(contract.frame('dashboard',step,phase,1440,900,True,nodes,tokens))
    return result


def expected_states(case,mode):
    memory.validate_case(case);contract.require(mode in MODES,'Model memory mode differs')
    cards=memory.expected_cards(case);retained=memory.history.retained_steps(case['scenario'],case['history_limit']);golden=frames(case) if mode=='control' else []
    result=[]
    for step,ids in enumerate([*retained,retained[-1]]):
        destroyed=step==len(cards)
        result.append(dict(step=step,owner_destroyed=destroyed,current=None if destroyed else cards[step],history=[dict(step=i,cards=cards[i]) for i in ids],
                           current_frame=golden[step] if mode=='control' and not destroyed else None,history_frames=[golden[i] for i in ids] if mode=='control' else []))
    return result


def validate_profile(data,case,mode):
    spec=load_protocol();memory.validate_case(case);contract.require(mode in MODES,'Model memory mode differs')
    header=dict(schema_version=1,case_id=spec['case_id'],protocol_sha256=runner.sha256(PROTOCOL),case=case,mode=mode,observer_linked=mode=='observed',process_memory_bytes=None,timing_ms=None)
    contract.require(type(data) is dict and set(data)==set(header)|{'states','observer','control'},'Model memory profile fields differ')
    for key,value in header.items():equal(data[key],value,f'Model memory {key} differs')
    states=expected_states(case,mode);equal(data['states'],states,'Model memory current/retained data or Frame differs')
    if mode=='control':
        equal(data['observer'],None,'Model memory control contains an observer')
        count=len(memory.history.SCENARIOS[case['scenario']]);replays=sum(len(s['history']) for s in states)
        equal(data['control'],dict(reference_frames=count,native_frames=count,history_frames=replays,style_revision=1,style_attempts=1,style_successes=1,
                                  expired_handle_rejected=True,initial_frame_preserved=True),'Model memory original reference/lifecycle execution differs')
        return None
    equal(data['control'],None,'Observed model memory contains correctness observers')
    native=data['observer'];contract.require(type(native) is dict and set(native)==set(observer.FIELDS)|{'records','out_of_scope_events'},'Model memory observer fields differ')
    for key in observer.FIELDS:memory.unsigned(native[key],key)
    for key,value in dict(fault_mask=0,ledger_capacity=8192,event_capacity=32768,physical_ledger_capacity=8192,physical_event_capacity=32768,
                          dropped_events=0,failed_attempts=0,reentrant_calls=0,thread_violations=0,out_of_scope_frees=0,null_deletes=0).items():equal(native[key],value,f'Model memory {key} differs')
    contract.require(native['observer_static_bytes']>0,'Model memory observer storage missing');equal(native['out_of_scope_events'],[],'Model memory escaped target free')
    stats=memory.replay(native['records'],memory.operation_plan(case))
    for key in observer.TOTALS:equal(native[key],stats[key],f'Model memory raw {key} differs')
    by_operation={p['operation']:p for p in stats['operations']}
    for name in ('input_build','owner_construct','initial_validate'):
        contract.require(by_operation[name]['allocations']>0,'Model memory path did not reach observer: '+name)
    for record in native['records']:
        if record['operation'].endswith('_observe'):equal(record['events'],[],'Model memory observe operation allocated/freed')
    if case['history_limit']:
        contract.require(by_operation['history_reserve']['allocations']>0,'Model memory FIFO reserve did not allocate')
        contract.require(by_operation['history_release']['frees']>0,'Model memory final history did not release')
    else:equal(by_operation['history_reserve']['allocations'],0,'Disabled model memory history allocated')
    return stats


def process_order():return [(case,mode) for case in memory.cases() for mode in MODES]


def command_for(executable,case):return [str(executable),'--size',str(case['size']),'--scenario',case['scenario'],'--history',str(case['history_limit']),'--text',case['text_profile']]


def executable_for(build,configuration,case,mode):return (build/configuration/f"gui_model_memory_{mode}_{'shared' if case['policy']=='shared-rows' else 'whole'}.exe").resolve(strict=True)


def collect(build,output,configuration='Release'):
    spec=load_protocol();source=runner.source_manifest(ROOT);commit=runner.git(ROOT,'rev-parse','HEAD');jobs=[];profiles=[]
    for index,(case,mode) in enumerate(process_order()):
        directory=output/f'{index+1:03d}-{mode}';directory.mkdir();receipt=directory/'process.json';executable=executable_for(build,configuration,case,mode);command=command_for(executable,case)
        code=runner.main(['--id',f'p2-model-memory-gate-{index+1}','--framework','graphics-ui','--workload',spec['case_id'],'--configuration',configuration,
                          '--timeout','60','--output',str(receipt),'--',*command]);contract.require(code==0,'Model memory native process failed')
        process=json.loads(receipt.read_text(encoding='utf-8'));validate_process(process,executable,source,command);equal(process['source_commit'],commit,'Model memory source commit changed')
        data=json.loads(process['stdout']);stats=validate_profile(data,case,mode)
        (directory/'profile.json').write_bytes(process['stdout'].encode('utf-8'))
        jobs.append(dict(case=case,mode=mode,receipt=receipt.relative_to(output).as_posix(),receipt_sha256=runner.sha256(receipt),profile_sha256=runner.sha256(directory/'profile.json'),
                         executable_sha256=runner.sha256(executable),statistics=stats))
        if mode=='observed':profiles.append(data)
        else:
            paired=profiles[-1];equal([{k:s[k] for k in ('step','owner_destroyed','current','history')} for s in paired['states']],
                                      [{k:s[k] for k in ('step','owner_destroyed','current','history')} for s in data['states']],'Model memory observed/control data differ')
    equal(runner.source_manifest(ROOT),source,'Model memory source changed during collection')
    return dict(schema_version=1,artifact_kind='model-memory-connection-gate',status='passed',protocol_sha256=runner.sha256(PROTOCOL),source_commit=commit,
                case_count=72,process_count=144,observed_processes=72,control_processes=72,current_frames=360,reference_frames=360,history_frames=540,jobs=jobs,
                requested_bytes_observed=True,pilot_executed=False,planned_pilot_processes=216,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False,
                limitations=['One observed and one observer-free correctness/control process per condition; not the planned three-repetition memory pilot.',
                             'Requested C++ bytes cover isolated model/input/validation/history, excluding View/style/Frame, stack inline storage, observer and profile output.',
                             'Current/retained data are read without extra model/root copies in observation runs; all Frame replay/reference/weak owner probes are control-only.',
                             'Global-new replacement uses malloc/aligned malloc backing; requested bytes are not heap footprint, process/peak RSS, GPU memory or timing.'])


def verify_results(output,build,configuration='Release'):
    summary=json.loads((output/'summary.json').read_text(encoding='utf-8'));source=runner.source_manifest(ROOT)
    expected=dict(schema_version=1,artifact_kind='model-memory-connection-gate',status='passed',protocol_sha256=runner.sha256(PROTOCOL),case_count=72,process_count=144,
                  observed_processes=72,control_processes=72,current_frames=360,reference_frames=360,history_frames=540,requested_bytes_observed=True,pilot_executed=False,
                  planned_pilot_processes=216,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False)
    for key,value in expected.items():equal(summary[key],value,f'Model memory summary {key} differs')
    equal([[j['case'],j['mode']] for j in summary['jobs']],[[c,m] for c,m in process_order()],'Model memory process order/count differs');hashes={}
    for job in summary['jobs']:
        receipt=output/job['receipt'];process=json.loads(receipt.read_text(encoding='utf-8'));executable=executable_for(build,configuration,job['case'],job['mode'])
        validate_process(process,executable,source,command_for(executable,job['case']));equal(process['source_commit'],summary['source_commit'],'Model memory receipt commit differs')
        data=json.loads(process['stdout']);equal(data,json.loads((receipt.parent/'profile.json').read_text(encoding='utf-8')),'Model memory stdout/profile differs')
        equal(validate_profile(data,job['case'],job['mode']),job['statistics'],'Model memory persisted statistics differ')
        equal((receipt.parent/'profile.json').read_bytes(),process['stdout'].encode('utf-8'),'Model memory raw profile bytes differ')
        for key,path in [('receipt_sha256',receipt),('profile_sha256',receipt.parent/'profile.json'),('executable_sha256',executable)]:equal(job[key],runner.sha256(path),'Model memory provenance hash differs')
        hashes.setdefault((job['case']['policy'],job['mode']),set()).add(job['executable_sha256'])
    contract.require(all(len(h)==1 for h in hashes.values()) and len(hashes)==4,'Model memory binary changed between conditions');return summary


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--build',required=True,type=Path);parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--configuration',default='Release');parser.add_argument('--unique-run',action='store_true');args=parser.parse_args(argv);output=args.output.resolve();created=False
    if args.unique_run:output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False);created=True;summary=collect(args.build.resolve(),output,args.configuration)
    except (ValueError,TypeError,KeyError,OSError) as error:
        if not created:print(f'Model memory output unavailable: {error}',file=sys.stderr);return 1
        summary=dict(status='failed',failure=str(error),pilot_executed=False,ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary);print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))));return 0 if summary['status']=='passed' else 1


if __name__=='__main__':raise SystemExit(main())
