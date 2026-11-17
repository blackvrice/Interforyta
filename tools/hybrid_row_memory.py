"""Prespecify model memory probes and verify allocation-ledger arithmetic with synthetic data.

This module does not intercept native allocations or measure application memory.
"""
import argparse
import copy
import itertools
import json
from pathlib import Path
import sys

import authoring_prototypes as contract
import hybrid_row_history as history
import run_experiment as runner

ROOT=history.ROOT
PROTOCOL=ROOT/'fixtures/hybrid-row-memory.json'
KINDS=['scalar','array','aligned-scalar','aligned-array']
UINT64_MAX=2**64-1


def load_protocol():
    data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-hybrid-row-memory-v1',stage='protocol-only',native_probe_status='not-implemented',
                  policies=history.POLICIES,sizes=history.SIZES,scenarios=list(history.SCENARIOS),history_limits=history.LIMITS,text_profiles=['short-ascii','long-utf8'],
                  planned_process_rounds=3,planned_cycles_per_process=1,order='reverse-size-scenario-history-text-policy-pairs-each-round',
                  metric='intercepted-cpp-requested-bytes',scope='isolated-model-input-validation-history',observer='dedicated-executable-global-new-delete-fixed-ledger',
                  allocation_kinds=KINDS,allocation_identity='monotonic-id-not-pointer-address',allocation_origin='operation-at-successful-allocation',
                  deallocation_attribution='original-allocation-id-and-current-operation',zero_size_requests='count-block-with-zero-requested-bytes',
                  phase_peak='maximum-live-requested-bytes-including-entry-baseline',session_peak='maximum-live-requested-bytes-over-all-events',
                  final_balance='zero-live-blocks-and-zero-live-requested-bytes',history_policy='initial-and-each-successful-mutation-fifo-limit-plus-one',
                  transaction='copy-edit-validate-nothrow-move-publish-and-stage-destruction',native_coverage_gates=[
                      'scalar-array-sized-aligned-nothrow-pairing','zero-size-alignment-allocation-failure-and-new-handler',
                      'pointer-reuse-double-free-and-ledger-capacity','reentrancy-thread-and-out-of-scope-tracked-free',
                      'short-long-string-and-shared-control-block-reachability','current-retained-data-and-frame-equivalence',
                      'observer-free-timing-targets-and-final-zero-balance'],
                  invalid_on=['dropped-event','ledger-overflow','reentrant-observer-allocation','thread-violation','out-of-scope-tracked-free',
                              'unknown-or-double-free','allocation-family-mismatch','failed-measured-allocation','counter-overflow','unbalanced-final-state'],
                  excluded=['stack-inline-object-storage','observer-ledger-and-event-buffer','profile-serialization','styles-view-owner-frame-handler-renderer',
                            'unintercepted-malloc-and-os-allocations','crt-allocator-metadata-rounding-fragmentation','process-private-bytes-working-set-and-gpu'],
                  measured_memory_bytes=None,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False)
    contract.require(contract.same_typed(data,expected),'Memory protocol differs');return data


def validate_case(case):
    expected={'size','scenario','history_limit','text_profile','policy'}
    contract.require(type(case) is dict and set(case)==expected,'Memory case fields differ')
    for field,values in [('size',history.SIZES),('scenario',list(history.SCENARIOS)),('history_limit',history.LIMITS),
                         ('text_profile',['short-ascii','long-utf8']),('policy',history.POLICIES)]:
        contract.require(any(contract.same_typed(case[field],v) for v in values),f'Memory {field} differs')


def cases():
    return [dict(size=n,scenario=s,history_limit=h,text_profile=t,policy=p) for n,s,h,t,p in
            itertools.product(history.SIZES,history.SCENARIOS,history.LIMITS,['short-ascii','long-utf8'],history.POLICIES)]


def planned_process_order():
    pairs=cases();return [dict(round=r,**case) for r in range(1,4) for case in (pairs if r%2 else list(reversed(pairs)))]


def operation_plan(case):
    validate_case(case);limit=case['history_limit'];captures=0
    result=['input_build','owner_construct','initial_validate','input_release','history_reserve']
    for phase in history.SCENARIOS[case['scenario']]:
        if phase not in ('initial','idle'):result.append(phase+'_mutate')
        if limit and phase!='idle':
            captures+=1;result.append(phase+'_capture')
            if captures>limit:result.append(phase+'_evict')
        result.append(phase+'_observe')
    return [*result,'owner_release','history_release']


def expected_cards(case):
    """Independent data oracle; no native memory or string-capacity estimate."""
    validate_case(case);long=case['text_profile']=='long-utf8';size=case['size'];snapshots=[]
    cards=[dict(id=f'item-{i}',title=('가'*64+' '+str(i)) if long else f'Item {i}',value=i) for i in range(size)]
    for phase in history.SCENARIOS[case['scenario']]:
        if phase=='updated':cards[-1]['value']+=1
        elif phase=='inserted':cards.insert(1,dict(id='added',title='나'*64+' added' if long else 'Added',value=24))
        elif phase=='reversed':cards.reverse()
        elif phase=='erased':cards.remove(next(c for c in cards if c['id']=='added'))
        elif phase=='cleared':cards.clear()
        elif phase=='reinserted':cards.insert(0,dict(id='item-0',title='다'*64+' new' if long else 'Item new',value=2))
        snapshots.append(copy.deepcopy(cards))
    return snapshots


def unsigned(value,label):
    contract.require(type(value) is int and 0<=value<=UINT64_MAX,f'Memory invalid {label}');return value


def replay(records,operations):
    """Recompute requested-byte accounting. Event arithmetic alone proves no native provenance."""
    contract.require(type(operations) is list and operations and all(type(x) is str and x for x in operations) and len(set(operations))==len(operations),
                     'Memory operation plan differs')
    contract.require(type(records) is list and len(records)==len(operations),'Memory operation count differs')
    live={};next_id=1;allocated=freed=allocations=frees=peak=max_blocks=0;points=[]
    for record,operation in zip(records,operations):
        contract.require(type(record) is dict and set(record)=={'operation','events'} and record['operation']==operation and type(record['events']) is list,
                         'Memory operation fields/order differs')
        entry=sum(item['bytes'] for item in live.values());interval_peak=entry;delta_allocated=delta_freed=0;phase_allocations=phase_frees=0
        for event in record['events']:
            contract.require(type(event) is dict,'Memory event type differs')
            if event.get('event')=='allocate':
                contract.require(set(event)=={'event','id','bytes','kind','alignment'},'Memory allocation fields differ')
                identity=unsigned(event['id'],'allocation ID');size=unsigned(event['bytes'],'requested bytes');kind=event['kind']
                contract.require(identity==next_id and kind in KINDS,'Memory allocation ID/kind differs')
                alignment=event['alignment']
                if kind.startswith('aligned-'):
                    unsigned(alignment,'alignment');contract.require(alignment>0 and alignment&(alignment-1)==0,'Memory aligned request differs')
                else:contract.require(alignment is None,'Memory unaligned request has explicit alignment')
                live[identity]=dict(bytes=size,kind=kind,origin=operation);next_id+=1
                allocated+=size;delta_allocated+=size;allocations+=1;phase_allocations+=1
            elif event.get('event')=='free':
                contract.require(set(event)=={'event','id','kind','supplied_size'},'Memory deallocation fields differ')
                identity=unsigned(event['id'],'free ID');contract.require(identity in live,'Memory unknown/double free')
                original=live.pop(identity);contract.require(event['kind']==original['kind'],'Memory allocation family differs')
                # Deallocation bytes come from the ledger, never the optional sized-delete hint.
                if event['supplied_size'] is not None:unsigned(event['supplied_size'],'sized delete hint')
                freed+=original['bytes'];delta_freed+=original['bytes'];frees+=1;phase_frees+=1
            else:raise ValueError('Memory invalid/failed/dropped event')
            current=allocated-freed;unsigned(allocated,'allocated-byte total');unsigned(freed,'freed-byte total');unsigned(current,'live-byte total')
            contract.require(current==sum(item['bytes'] for item in live.values()),'Memory accounting imbalance')
            peak=max(peak,current);interval_peak=max(interval_peak,current);max_blocks=max(max_blocks,len(live))
        points.append(dict(operation=operation,entry_live_requested_bytes=entry,allocated_bytes=delta_allocated,freed_bytes=delta_freed,
                           allocations=phase_allocations,frees=phase_frees,live_blocks=len(live),live_requested_bytes=allocated-freed,peak_live_requested_bytes=interval_peak))
    contract.require(not live and allocated==freed,'Memory final state is not balanced')
    return dict(total_allocations=allocations,total_frees=frees,allocated_bytes=allocated,freed_bytes=freed,live_blocks=0,live_requested_bytes=0,
                peak_live_requested_bytes=peak,max_live_blocks=max_blocks,operations=points)


def validate_ledger(data,operations):
    contract.require(type(data) is dict and set(data)=={'origin','records','statistics'},'Memory ledger fields differ')
    contract.require(data['origin']=='synthetic-contract','Memory native measurements are not implemented by this contract tool')
    actual=replay(data['records'],operations)
    contract.require(contract.same_typed(data['statistics'],actual),'Memory ledger claimed statistics differ');return actual


def canaries():
    records=[dict(operation='construct',events=[dict(event='allocate',id=1,bytes=64,kind='scalar',alignment=None)]),
             dict(operation='mutate',events=[dict(event='allocate',id=2,bytes=32,kind='aligned-array',alignment=64),
                                           dict(event='free',id=1,kind='scalar',supplied_size=None)]),
             dict(operation='owner_release',events=[]),
             dict(operation='history_release',events=[dict(event='free',id=2,kind='aligned-array',supplied_size=32)])]
    operations=[row['operation'] for row in records];statistics=replay(records,operations)
    contract.require(statistics['peak_live_requested_bytes']==96 and statistics['allocated_bytes']==96,'Memory canary peak differs')
    ledger=dict(origin='synthetic-contract',records=records,statistics=statistics);validate_ledger(ledger,operations)
    rejected=[]
    for kind in ('double-free','missing-free','false-peak','bool-statistic'):
        bad=copy.deepcopy(ledger)
        if kind=='double-free':bad['records'][-1]['events'].append(dict(event='free',id=2,kind='aligned-array',supplied_size=None))
        elif kind=='missing-free':bad['records'][-1]['events'].clear()
        elif kind=='false-peak':bad['statistics']['peak_live_requested_bytes']=64
        else:bad['statistics']['live_blocks']=False
        try:validate_ledger(bad,operations)
        except ValueError:rejected.append(kind)
    contract.require(len(rejected)==4,'Memory invalid canary accepted')
    return dict(origin='synthetic-contract',ledger=ledger,rejected_canaries=rejected)


def validate_protocol():
    spec=load_protocol();plans=cases()
    for case in plans:
        plan=operation_plan(case);contract.require(len(plan)==len(set(plan)),'Memory duplicate operation')
        snapshots=expected_cards(case);contract.require(len(snapshots)==len(history.SCENARIOS[case['scenario']]),'Memory oracle count differs')
    return dict(schema_version=1,artifact_kind='hybrid-row-memory-protocol-validation',status='passed',case_id=spec['case_id'],
                protocol_sha256=runner.sha256(PROTOCOL),case_count=len(plans),planned_processes=len(planned_process_order()),
                cases=[dict(case=case,operations=operation_plan(case)) for case in plans],canaries=canaries(),
                native_probe_status='not-implemented',actual_memory_observed=False,measured_memory_bytes=None,process_memory_bytes=None,timing_ms=None,
                ranking_allowed=False,architecture_selected=False)


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--output',required=True,type=Path);args=parser.parse_args(argv)
    try:
        # Output is immutable, including when it already contains a failed/partial run.
        with args.output.open('x',encoding='utf-8',newline='\n') as stream:
            result=validate_protocol();json.dump(result,stream,ensure_ascii=False,indent=2);stream.write('\n')
    except (OSError,ValueError,KeyError,TypeError) as error:print(f'Memory protocol validation failed: {error}',file=sys.stderr);return 1
    print(json.dumps({key:result[key] for key in ('status','case_count','planned_processes','actual_memory_observed')}));return 0


if __name__=='__main__':raise SystemExit(main())
