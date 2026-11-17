"""Run isolated native allocation canaries; do not infer model or process memory."""
import argparse
import datetime
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as contract
import hybrid_row_memory as memory
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT=memory.ROOT
PROTOCOL=ROOT/'fixtures/allocation-observer.json'
CASES=[('families',0,['families']),('zero-null',0,['zero-null']),('transient',0,['construct','mutate','owner_release','history_release']),
       ('array-expressions',0,['array-expressions']),('constructor-cleanup',0,['constructor-cleanup']),('failure',256,['failure']),('handler-retry',256,['handler-retry']),('handler-throw',256,['handler-throw']),
       ('pointer-reuse',0,['pointer-reuse']),('unknown-free',32,['unknown-free']),('double-free',64,['double-free']),('family-mismatch',128,['family-mismatch']),
       ('out-of-scope',16,['construct']),('ledger-capacity',1,['ledger-capacity']),('event-capacity',2,['event-capacity']),('reentry',4,['reentry']),
       ('thread',8,['thread']),('counter-overflow',512,['counter-overflow']),('stl-buffers',0,['short_string','long_utf8','vector','release']),
       ('shared-control-block',0,['construct','strong_release','weak_release']),('exclusion',0,['measured']),('unbalanced',1024,['unbalanced'])]
TOTALS=['allocated_bytes','freed_bytes','live_requested_bytes','peak_live_requested_bytes','total_allocations','total_frees','live_blocks','max_live_blocks']
FIELDS=[*TOTALS,'fault_mask','ledger_capacity','event_capacity','physical_ledger_capacity','physical_event_capacity','observer_static_bytes','dropped_events',
        'failed_attempts','reentrant_calls','thread_violations','out_of_scope_frees','excluded_allocations','excluded_frees','null_deletes']


def load_protocol():
    memory.load_protocol();data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-native-allocation-observer-v1',model_protocol_sha256=runner.sha256(memory.PROTOCOL),scope='low-level-native-canaries',platform='windows-msvc',
                  physical_ledger_capacity=8192,physical_event_capacity=32768,process_rounds=3,
                  cases=[dict(name=n,expected_fault_mask=f,operations=ops,injection=bool(f or n=='pointer-reuse')) for n,f,ops in CASES],
                  model_memory_observed=False,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False)
    contract.require(contract.same_typed(data,expected),'Allocation observer protocol differs');return data


def equal(value,expected,message):contract.require(contract.same_typed(value,expected),message)


def validate_profile(data):
    spec=load_protocol();header=dict(schema_version=1,case_id=spec['case_id'],protocol_sha256=runner.sha256(PROTOCOL),scope=spec['scope'],origin='native',
                                   model_memory_observed=False,process_memory_bytes=None,timing_ms=None)
    contract.require(type(data) is dict and set(data)==set(header)|{'canaries'},'Allocation profile fields differ')
    for key,value in header.items():equal(data[key],value,f'Allocation {key} differs')
    rows=data['canaries'];contract.require(type(rows) is list and len(rows)==len(CASES),'Allocation canary count differs');verified=[]
    for row,case in zip(rows,spec['cases']):
        contract.require(type(row) is dict and set(row)=={'name','expected_fault_mask','injection','observer'},'Allocation canary fields differ')
        for key in ('name','expected_fault_mask','injection'):equal(row[key],case[key],f'Allocation {key} differs')
        name=row['name'];observed=row['observer'];contract.require(type(observed) is dict and set(observed)==set(FIELDS)|{'records','out_of_scope_events'},'Allocation observer fields differ')
        for key in FIELDS:memory.unsigned(observed[key],key)
        expected=dict(fault_mask=case['expected_fault_mask'],ledger_capacity=1 if name=='ledger-capacity' else 8192,event_capacity=1 if name=='event-capacity' else 32768,
                      physical_ledger_capacity=8192,physical_event_capacity=32768,dropped_events=1 if name=='event-capacity' else 0,
                      failed_attempts=8 if name=='failure' else (1 if name in ('handler-retry','handler-throw') else 0),
                      reentrant_calls=2 if name=='reentry' else 0,thread_violations=2 if name=='thread' else 0,out_of_scope_frees=1 if name=='out-of-scope' else 0,
                      excluded_allocations=1 if name=='exclusion' else 0,excluded_frees=1 if name=='exclusion' else 0,null_deletes=4 if name=='zero-null' else 0)
        for key,value in expected.items():equal(observed[key],value,f'Allocation {name} {key} differs')
        contract.require(observed['observer_static_bytes']>0,'Allocation observer storage is missing')
        records=observed['records'];contract.require(type(records) is list,'Allocation records type differs')
        equal([r['operation'] for r in records],case['operations'],'Allocation operation order differs')
        equal(observed['out_of_scope_events'],[dict(event='free',id=1)] if name=='out-of-scope' else [],'Allocation out-of-scope evidence differs')
        stats=None
        if name not in ('out-of-scope','event-capacity','unbalanced'):
            stats=memory.replay(records,case['operations'])
            for key in TOTALS:equal(observed[key],stats[key],f'Allocation {name} raw ledger {key} differs')
        else:
            # These negative canaries intentionally lack a replayable balanced
            # operation stream. Their known single request and fault remain explicit.
            equal(records,[dict(operation=case['operations'][0],events=[dict(event='allocate',id=1,bytes=8,kind='scalar',alignment=None)])],f'Allocation {name} negative stream differs')
            expected_totals=dict(allocated_bytes=8,freed_bytes=0 if name=='unbalanced' else 8,live_requested_bytes=8 if name=='unbalanced' else 0,
                                 peak_live_requested_bytes=8,total_allocations=1,total_frees=0 if name=='unbalanced' else 1,live_blocks=1 if name=='unbalanced' else 0,max_live_blocks=1)
            for key,value in expected_totals.items():equal(observed[key],value,f'Allocation {name} negative total differs')
        allocations=[e for r in records for e in r['events'] if e['event']=='allocate'];frees=[e for r in records for e in r['events'] if e['event']=='free']
        if name=='families':
            equal([e['kind'] for e in allocations],[k for k in memory.KINDS for _ in range(4)],'Allocation family coverage differs')
            equal([e['bytes'] for e in allocations],[24]*16,'Allocation family bytes differ')
            equal([e['supplied_size'] for e in frees],[None,24,None,24]*4,'Allocation sized/unsized coverage differs')
        if name=='zero-null':equal([e['bytes'] for e in allocations],[0]*4,'Allocation zero requests differ');equal([e['kind'] for e in allocations],memory.KINDS,'Allocation zero family differs')
        if name=='transient':equal(observed['peak_live_requested_bytes'],96,'Allocation transient peak differs')
        if name=='exclusion':equal(observed['allocated_bytes'],8,'Allocation excluded request leaked into measured bytes')
        if name=='constructor-cleanup':equal([e['kind'] for e in allocations],['scalar','scalar','aligned-scalar','aligned-scalar'],'Allocation constructor cleanup coverage differs')
        if name=='array-expressions':equal([e['kind'] for e in allocations],['array','array','aligned-array','aligned-array','array','aligned-array'],'Allocation language array/partial cleanup coverage differs')
        if name=='pointer-reuse':equal([e['id'] for e in allocations],[1,2],'Allocation reused-pointer identities differ');equal([e['bytes'] for e in allocations],[16,16],'Allocation forced reuse bytes differ')
        if name=='stl-buffers':
            for operation in ('long_utf8','vector'):contract.require(any(e['event']=='allocate' for r in records if r['operation']==operation for e in r['events']),'Allocation STL path did not allocate')
        if name=='shared-control-block':
            equal(len(allocations),1,'Allocation shared object/control block request differs');equal(records[1]['events'],[],'Allocation weak retention released early')
            equal([e['id'] for e in records[2]['events']],[1],'Allocation final weak control-block release differs')
        verified.append(dict(name=name,expected_fault_mask=case['expected_fault_mask'],valid_measurement=case['expected_fault_mask']==0,
                             allocated_bytes=observed['allocated_bytes'],peak_live_requested_bytes=observed['peak_live_requested_bytes'],ledger_statistics=stats))
    contract.require(len({r['observer']['observer_static_bytes'] for r in rows})==1,'Allocation observer storage changed between cases')
    return verified


def collect(build,output,configuration='Release'):
    spec=load_protocol();source=runner.source_manifest(ROOT);commit=runner.git(ROOT,'rev-parse','HEAD');executable=(build/configuration/'gui_allocation_observer.exe').resolve(strict=True);jobs=[]
    for round_ in range(1,4):
        directory=output/f'round-{round_}';directory.mkdir();receipt=directory/'process.json'
        code=runner.main(['--id',f'p2-allocation-observer-{round_}','--framework','graphics-ui','--workload',spec['case_id'],'--configuration',configuration,
                          '--timeout','30','--output',str(receipt),'--',str(executable)])
        contract.require(code==0,'Allocation native canary process failed')
        process=json.loads(receipt.read_text(encoding='utf-8'));validate_process(process,executable,source);equal(process['source_commit'],commit,'Allocation source commit changed')
        data=json.loads(process['stdout']);verified=validate_profile(data);contract.write_json(directory/'profile.json',data)
        jobs.append(dict(round=round_,receipt=receipt.relative_to(output).as_posix(),receipt_sha256=runner.sha256(receipt),profile_sha256=runner.sha256(directory/'profile.json'),
                         executable_sha256=runner.sha256(executable),verified=verified))
    equal(runner.source_manifest(ROOT),source,'Allocation source changed during collection')
    return dict(schema_version=1,artifact_kind='native-allocation-observer-validation',status='passed',protocol_sha256=runner.sha256(PROTOCOL),source_commit=commit,
                process_count=3,canary_count=66,positive_canaries=27,expected_fault_canaries=39,jobs=jobs,scope=spec['scope'],model_memory_observed=False,
                process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False,
                limitations=['Low-level native canaries and explicit fault/backing seams; model/history integration and the 216-process memory pilot remain unimplemented.',
                             'Injected failure/reuse/counter and invalid-release checks are labeled; no invalid delete expression or real counter overflow is required.',
                             'Requested C++ allocation bytes exclude observer static storage, CRT heap metadata, process memory and GPU memory.',
                             'Observed canary timings are not performance samples; only requested-byte arithmetic is validated.'])


def verify_results(output,build,configuration='Release'):
    summary=json.loads((output/'summary.json').read_text(encoding='utf-8'));source=runner.source_manifest(ROOT)
    header=dict(schema_version=1,artifact_kind='native-allocation-observer-validation',status='passed',protocol_sha256=runner.sha256(PROTOCOL),process_count=3,canary_count=66,
                positive_canaries=27,expected_fault_canaries=39,scope='low-level-native-canaries',model_memory_observed=False,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False)
    for key,value in header.items():equal(summary[key],value,f'Allocation summary {key} differs')
    equal([j['round'] for j in summary['jobs']],[1,2,3],'Allocation process rounds differ');hashes=set()
    for job in summary['jobs']:
        receipt=output/job['receipt'];process=json.loads(receipt.read_text(encoding='utf-8'));executable=(build/configuration/'gui_allocation_observer.exe').resolve(strict=True)
        validate_process(process,executable,source);equal(process['source_commit'],summary['source_commit'],'Allocation receipt commit differs')
        data=json.loads(process['stdout']);equal(data,json.loads((receipt.parent/'profile.json').read_text(encoding='utf-8')),'Allocation native stdout/profile differs')
        equal(validate_profile(data),job['verified'],'Allocation derived validation differs')
        for key,path in [('receipt_sha256',receipt),('profile_sha256',receipt.parent/'profile.json'),('executable_sha256',executable)]:equal(job[key],runner.sha256(path),'Allocation receipt/profile/binary hash differs')
        hashes.add(job['executable_sha256'])
    contract.require(len(hashes)==1,'Allocation executable changed between processes');return summary


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--build',required=True,type=Path);parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--configuration',default='Release');parser.add_argument('--unique-run',action='store_true');args=parser.parse_args(argv);output=args.output.resolve();created=False
    if args.unique_run:output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False);created=True;summary=collect(args.build.resolve(),output,args.configuration)
    except (ValueError,TypeError,KeyError,OSError) as error:
        if not created:print(f'Allocation output unavailable: {error}',file=sys.stderr);return 1
        summary=dict(status='failed',failure=str(error),model_memory_observed=False,ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary);print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))));return 0 if summary['status']=='passed' else 1


if __name__=='__main__':raise SystemExit(main())
