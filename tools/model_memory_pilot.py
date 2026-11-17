"""Collect three fresh-process repetitions of isolated model requested-byte accounting."""
import argparse
import csv
import datetime
import hashlib
import json
from pathlib import Path
import sys
import uuid

import authoring_prototypes as contract
import model_memory_gate as gate
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT=gate.ROOT
PROTOCOL=ROOT/'fixtures/model-memory-pilot.json'
AXES=['size','scenario','history_limit','text_profile','policy']
POINT_METRICS=['entry_live_requested_bytes','allocated_bytes','freed_bytes','allocations','frees','live_blocks','live_requested_bytes','peak_live_requested_bytes']
SESSION_METRICS=gate.observer.TOTALS


def equal(value,expected,message):contract.require(contract.same_typed(value,expected),message)


def load_protocol():
    gate.load_protocol();data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-model-memory-pilot-v1',model_protocol_sha256=runner.sha256(gate.memory.PROTOCOL),
                  gate_protocol_sha256=runner.sha256(gate.PROTOCOL),observer_protocol_sha256=runner.sha256(gate.observer.PROTOCOL),
                  native_profile_case_id='p2-model-memory-gate-v1',mode='observed',case_count=72,process_rounds=3,cycles_per_process=1,process_count=216,
                  order='reverse-size-scenario-history-text-policy-pairs-each-round',metric='intercepted-cpp-requested-bytes',
                  scope='isolated-model-input-validation-history',aggregation='per-condition-three-process-min-median-max-and-round-values',
                  preserve_differences=True,gate_required=True,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False)
    equal(data,expected,'Model memory pilot protocol differs');return data


def process_order():return gate.memory.planned_process_order()


def identity(case):return tuple(case[k] for k in AXES)


def metrics(stats,case):
    """Validate integer accounting and flatten session/operation checkpoints."""
    gate.memory.validate_case(case)
    contract.require(type(stats) is dict and set(stats)==set(SESSION_METRICS)|{'operations'},'Pilot session statistics differ')
    rows=[]
    for key in SESSION_METRICS:gate.memory.unsigned(stats[key],key);rows.append(dict(operation='session',metric=key,value=stats[key]))
    equal(stats['live_blocks'],0,'Pilot final live blocks differ');equal(stats['live_requested_bytes'],0,'Pilot final live bytes differ')
    equal(stats['allocated_bytes'],stats['freed_bytes'],'Pilot final allocated/free bytes differ')
    equal(stats['total_allocations'],stats['total_frees'],'Pilot final allocated/free counts differ')
    contract.require(stats['peak_live_requested_bytes']<=stats['allocated_bytes'] and stats['max_live_blocks']<=stats['total_allocations'],'Pilot peak bounds differ')
    operations=stats['operations'];contract.require(type(operations) is list,'Pilot operations type differs')
    equal([p['operation'] for p in operations],gate.memory.operation_plan(case),'Pilot statistics operation order differs')
    previous=0;previous_blocks=0
    for point in operations:
        contract.require(type(point) is dict and set(point)=={'operation',*POINT_METRICS},'Pilot checkpoint fields differ')
        for key in POINT_METRICS:gate.memory.unsigned(point[key],key);rows.append(dict(operation=point['operation'],metric=key,value=point[key]))
        equal(point['entry_live_requested_bytes'],previous,'Pilot checkpoint baseline differs')
        equal(point['live_requested_bytes'],previous+point['allocated_bytes']-point['freed_bytes'],'Pilot checkpoint balance differs')
        equal(point['live_blocks'],previous_blocks+point['allocations']-point['frees'],'Pilot checkpoint block balance differs')
        contract.require(max(previous,point['live_requested_bytes'])<=point['peak_live_requested_bytes']<=previous+point['allocated_bytes'],'Pilot checkpoint peak differs')
        contract.require(point['live_blocks']<=stats['max_live_blocks'],'Pilot checkpoint block high-water differs')
        previous=point['live_requested_bytes'];previous_blocks=point['live_blocks']
    for total,point in [('allocated_bytes','allocated_bytes'),('freed_bytes','freed_bytes'),('total_allocations','allocations'),('total_frees','frees')]:
        equal(stats[total],sum(p[point] for p in operations),'Pilot operation/session sum differs')
    equal(stats['peak_live_requested_bytes'],max(p['peak_live_requested_bytes'] for p in operations),'Pilot operation/session peak differs')
    equal(previous,0,'Pilot last checkpoint is not balanced');return rows


def event_digest(data):return hashlib.sha256(json.dumps(data['observer']['records'],sort_keys=True,separators=(',',':'),ensure_ascii=False).encode('utf-8')).hexdigest()


def aggregate(jobs):
    equal([dict(round=j['round'],**j['case']) for j in jobs],process_order(),'Pilot process count/order differs')
    flattened=[];hashes={}
    for job in jobs:
        rows=metrics(job['statistics'],job['case']);flattened.append(rows);hashes.setdefault(job['case']['policy'],set()).add(job['executable_sha256'])
        for key in ('executable_sha256','event_sha256','profile_sha256'):
            contract.require(type(job[key]) is str and len(job[key])==64 and all(c in '0123456789abcdef' for c in job[key]),'Pilot hash identity differs')
    contract.require(set(hashes)==set(gate.memory.history.POLICIES) and all(len(h)==1 for h in hashes.values()),'Pilot executable changed between rounds/conditions')
    samples=[];statistics=[];repro=[]
    for job,rows in zip(jobs,flattened):samples.extend(dict(round=job['round'],**job['case'],**row) for row in rows)
    for case in gate.memory.cases():
        selected=[i for i,j in enumerate(jobs) if identity(j['case'])==identity(case)];equal([jobs[i]['round'] for i in selected],[1,2,3],'Pilot condition rounds differ')
        sequences=[flattened[i] for i in selected]
        for position,row in enumerate(sequences[0]):
            values=[s[position]['value'] for s in sequences]
            statistics.append(dict(**case,operation=row['operation'],metric=row['metric'],n=3,round_values=values,
                                   min=min(values),median=sorted(values)[1],max=max(values),range=max(values)-min(values),identical=len(set(values))==1))
        repro.append(dict(case=case,statistics_identical=all(sequences[0]==s for s in sequences[1:]),
                          event_stream_identical=len({jobs[i]['event_sha256'] for i in selected})==1,
                          profile_bytes_identical=len({jobs[i]['profile_sha256'] for i in selected})==1))
    return samples,statistics,repro


def write_csv(path,records):
    with path.open('x',encoding='utf-8',newline='') as stream:
        writer=csv.DictWriter(stream,fieldnames=list(records[0]));writer.writeheader();writer.writerows(records)


def collect(build,output,configuration='Release',gate_output=None):
    spec=load_protocol();source=runner.source_manifest(ROOT);commit=runner.git(ROOT,'rev-parse','HEAD');jobs=[]
    contract.require(gate_output is not None,'Pilot prerequisite gate is required')
    prerequisite=gate.verify_results(gate_output,build,configuration);equal(prerequisite['source_commit'],commit,'Pilot gate/source commit differs')
    gate_summary=(gate_output/'summary.json').resolve()
    try:gate_reference=gate_summary.relative_to(ROOT).as_posix()
    except ValueError:gate_reference=str(gate_summary)
    for index,registered in enumerate(process_order()):
        case={k:registered[k] for k in AXES};round_=registered['round'];directory=output/f'round-{round_}'/f'{index%72+1:03d}';directory.mkdir(parents=True)
        receipt=directory/'process.json';executable=gate.executable_for(build,configuration,case,'observed');command=gate.command_for(executable,case)
        code=runner.main(['--id',f'p2-model-memory-pilot-{index+1}','--framework','graphics-ui','--workload',spec['case_id'],'--configuration',configuration,
                          '--timeout','60','--output',str(receipt),'--',*command]);contract.require(code==0,'Pilot native process failed')
        process=json.loads(receipt.read_text(encoding='utf-8'));validate_process(process,executable,source,command);equal(process['source_commit'],commit,'Pilot source commit changed')
        data=json.loads(process['stdout']);stats=gate.validate_profile(data,case,'observed');(directory/'profile.json').write_bytes(process['stdout'].encode('utf-8'))
        jobs.append(dict(round=round_,case=case,receipt=receipt.relative_to(output).as_posix(),receipt_sha256=runner.sha256(receipt),profile_sha256=runner.sha256(directory/'profile.json'),
                         executable_sha256=runner.sha256(executable),event_sha256=event_digest(data),statistics=stats))
    equal(runner.source_manifest(ROOT),source,'Pilot source changed during collection');samples,statistics,repro=aggregate(jobs)
    write_csv(output/'process-metrics.csv',samples);write_csv(output/'condition-statistics.csv',statistics)
    return dict(schema_version=1,artifact_kind='model-memory-repetition-pilot',status='passed',protocol_sha256=runner.sha256(PROTOCOL),source_commit=commit,
                case_count=72,process_count=216,process_rounds=3,cycles_per_process=1,observed_states=1296,jobs=jobs,statistics=statistics,reproducibility=repro,
                statistics_identical_cases=sum(r['statistics_identical'] for r in repro),event_identical_cases=sum(r['event_stream_identical'] for r in repro),profile_identical_cases=sum(r['profile_bytes_identical'] for r in repro),
                requested_bytes_observed=True,pilot_executed=True,prerequisite_gate=dict(summary=gate_reference,sha256=runner.sha256(gate_summary),source_commit=commit),
                process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False,
                limitations=['Three sequential fresh-process repetitions of 72 fixed model/input/validation/history cases; differences are preserved, not rejected or averaged away.',
                             'Native profiles reuse the validated gate schema/executables in observed mode. Frame replay and root/weak observers are excluded.',
                             'Requested C++ bytes include input/validation temporaries, staging and FIFO reserve; stack, View/style/Frame, observer/output and unintercepted malloc/OS are excluded.',
                             'Replacement allocator backing, short/long titles, fixed sizes and retention limits constrain conclusions; bytes are not heap footprint, RSS, GPU memory or timing.'])


def verify_results(output,build,configuration='Release'):
    summary=json.loads((output/'summary.json').read_text(encoding='utf-8'));source=runner.source_manifest(ROOT)
    for key,value in dict(schema_version=1,artifact_kind='model-memory-repetition-pilot',status='passed',protocol_sha256=runner.sha256(PROTOCOL),case_count=72,process_count=216,
                          process_rounds=3,cycles_per_process=1,observed_states=1296,requested_bytes_observed=True,pilot_executed=True,process_memory_bytes=None,timing_ms=None,ranking_allowed=False,architecture_selected=False).items():
        equal(summary[key],value,f'Pilot summary {key} differs')
    prerequisite=summary['prerequisite_gate'];contract.require(type(prerequisite) is dict and set(prerequisite)=={'summary','sha256','source_commit'},'Pilot gate reference fields differ')
    gate_summary=ROOT/prerequisite['summary'];equal(runner.sha256(gate_summary),prerequisite['sha256'],'Pilot prerequisite gate hash differs')
    verified_gate=gate.verify_results(gate_summary.parent,build,configuration)
    equal(verified_gate['source_commit'],summary['source_commit'],'Pilot prerequisite source commit differs');equal(prerequisite['source_commit'],summary['source_commit'],'Pilot gate reference commit differs')
    for job in summary['jobs']:
        receipt=output/job['receipt'];process=json.loads(receipt.read_text(encoding='utf-8'));executable=gate.executable_for(build,configuration,job['case'],'observed')
        validate_process(process,executable,source,gate.command_for(executable,job['case']));equal(process['source_commit'],summary['source_commit'],'Pilot receipt commit differs')
        data=json.loads(process['stdout']);equal(gate.validate_profile(data,job['case'],'observed'),job['statistics'],'Pilot persisted statistics differ')
        equal((receipt.parent/'profile.json').read_bytes(),process['stdout'].encode('utf-8'),'Pilot raw profile bytes differ');equal(event_digest(data),job['event_sha256'],'Pilot event digest differs')
        for key,path in [('receipt_sha256',receipt),('profile_sha256',receipt.parent/'profile.json'),('executable_sha256',executable)]:equal(job[key],runner.sha256(path),'Pilot provenance hash differs')
    samples,statistics,repro=aggregate(summary['jobs']);equal(summary['statistics'],statistics,'Pilot aggregate differs');equal(summary['reproducibility'],repro,'Pilot reproducibility differs')
    for key,field in [('statistics_identical_cases','statistics_identical'),('event_identical_cases','event_stream_identical'),('profile_identical_cases','profile_bytes_identical')]:
        equal(summary[key],sum(r[field] for r in repro),'Pilot reproducibility count differs')
    for filename,rows in [('process-metrics.csv',samples),('condition-statistics.csv',statistics)]:
        with (output/filename).open(encoding='utf-8',newline='') as stream:actual=list(csv.DictReader(stream))
        equal(actual,[{k:str(v) for k,v in row.items()} for row in rows],f'Pilot {filename} differs')
    return summary


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--build',required=True,type=Path);parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--gate',required=True,type=Path);parser.add_argument('--configuration',default='Release');parser.add_argument('--unique-run',action='store_true');args=parser.parse_args(argv);output=args.output.resolve();created=False
    if args.unique_run:output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False);created=True;summary=collect(args.build.resolve(),output,args.configuration,args.gate.resolve())
    except (ValueError,TypeError,KeyError,OSError) as error:
        if not created:print(f'Model memory pilot output unavailable: {error}',file=sys.stderr);return 1
        summary=dict(status='failed',failure=str(error),ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary);print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))));return 0 if summary['status']=='passed' else 1


if __name__=='__main__':raise SystemExit(main())
