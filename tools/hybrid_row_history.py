"""Compare bounded immutable model history capture, FIFO eviction and release costs."""
import argparse
import csv
import datetime
import json
import math
from pathlib import Path
import statistics
import sys
import uuid

import authoring_prototypes as contract
import hybrid_row_cost as base
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT=base.ROOT
PROTOCOL=ROOT/'fixtures/hybrid-row-history.json'
POLICIES=base.POLICIES
SIZES=base.SIZES
SCENARIOS=base.SCENARIOS
LIMITS=[0,1,4]


def load_protocol():
    data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-hybrid-row-history-v1',policies=POLICIES,sizes=SIZES,scenarios=SCENARIOS,process_rounds=3,warmup_cycles=3,sample_cycles=10,
                  check_warmup_cycles=1,check_sample_cycles=1,order='reverse-size-scenario-history-policy-pairs-each-round',input_policy='preflight-type',counter_mode='disabled',
                  clock='steady-clock-wall-ms',independent_layout_ms=None,allocation_bytes=None,memory_bytes=None,ranking_allowed=False,history_limits=LIMITS,
                  capture_policy='initial-and-each-successful-mutation-before-prepare',eviction_policy='fifo-after-capture',transient_extra_slots=1,
                  history_replay='check-only-after-each-phase-and-owner-destruction')
    contract.require(contract.same_typed(data,expected),'History protocol differs');return data


def retained_steps(scenario,limit):
    contract.require(scenario in SCENARIOS and type(limit) is int and limit in LIMITS,'History identity differs')
    result=[]; history=[]
    for step,phase in enumerate(SCENARIOS[scenario]):
        if limit and phase!='idle': history=([*history,step])[-limit:]
        result.append(history.copy())
    return result


def metrics(scenario,limit):
    retained_steps(scenario,limit); result=[*base.metrics(scenario),'history_release_ms']
    if limit:
        captures=0
        for phase in SCENARIOS[scenario]:
            if phase=='idle':continue
            captures+=1; result.append(phase+'_capture_ms')
            if captures>limit:result.append(phase+'_evict_ms')
    return result


def derived_metrics(scenario):return [*base.derived_metrics(scenario),'history_work_ms']


def validate_profile(data,size,scenario,policy,limit,check=False):
    spec=load_protocol();contract.require(type(size) is int and size in SIZES and policy in POLICIES,'History policy/size differs')
    steps=retained_steps(scenario,limit); expected=base.expected_frames(size,scenario);hashes,bytes_,counts=base.expected_wire(size,scenario)
    header=dict(schema_version=1,case_id=spec['case_id'],protocol_sha256=runner.sha256(PROTOCOL),policy=policy,size=size,scenario=scenario,history_limit=limit,
                run_kind='check' if check else 'pilot',counter_mode='disabled',input_policy='preflight-type',independent_layout_ms=None,allocation_bytes=None)
    contract.require(type(data) is dict and set(data)==set(header)|{'samples','witness_frames','history_witness_frames'},'History profile fields differ')
    for key,value in header.items():contract.require(contract.same_typed(data[key],value),f'History {key} differs')
    replay_steps=[*steps,steps[-1]]
    replay_frames=[[expected[step] for step in group] for group in replay_steps] if check else []
    replay_hashes=[[hashes[step] for step in group] for group in replay_steps] if check else []
    contract.require(contract.same_typed(data['witness_frames'],expected),'History current witness differs')
    contract.require(contract.same_typed(data['history_witness_frames'],replay_frames),'History retained replay witness differs')
    warmup=1 if check else 3;measured=1 if check else 10;rows=data['samples']
    contract.require(type(rows) is list and len(rows)==warmup+measured,'History cycles differ')
    for index,row in enumerate(rows):
        fields=dict(cycle=index,warmup=index<warmup,frame_fnv1a64=hashes,serialized_bytes=bytes_,row_counts=counts,native_frames=len(expected),final_rows=counts[-1],
                    style_revision=1,style_load_attempts=1,style_load_successes=1,teardown_rejected=True,history_counts=[len(group) for group in steps],
                    history_step_ids=steps,history_replay_hashes=replay_hashes,history_released=True)
        contract.require(type(row) is dict and set(row)==set(fields)|{'timings'},'History row fields differ')
        for key,value in fields.items():contract.require(contract.same_typed(row[key],value),f'History cycle {index} {key} differs')
        times=row['timings'];contract.require(type(times) is dict and set(times)==set(metrics(scenario,limit)),'History intervals differ')
        for key,value in times.items():contract.require(type(value) in (int,float) and math.isfinite(value) and 0<=value<20000,f'History invalid {key}')
    return rows


def summarize(rows,scenario,limit):
    measured=[row for row in rows if row['warmup'] is False];contract.require(measured,'History no measured samples')
    values={metric:[row['timings'][metric] for row in measured] for metric in metrics(scenario,limit)}
    values['construct_ms']=[row['timings']['style_ms']+row['timings']['model_ms'] for row in measured]
    for phase in SCENARIOS[scenario]:values[phase+'_prepare_record_ms']=[row['timings'][phase+'_prepare_ms']+row['timings'][phase+'_record_ms'] for row in measured]
    values['recorded_work_ms']=[sum(row['timings'].values()) for row in measured]
    values['history_work_ms']=[sum(value for key,value in row['timings'].items() if key=='history_release_ms' or key.endswith(('_capture_ms','_evict_ms'))) for row in measured]
    return {key:dict(n=len(items),min=min(items),median=statistics.median(items),max=max(items)) for key,items in values.items()}


def process_order(check=False):
    pairs=[(size,scenario,limit,policy) for size in SIZES for scenario in SCENARIOS for limit in LIMITS for policy in POLICIES]
    return [(round_,*pair) for round_ in range(1,2 if check else 4) for pair in (pairs if round_%2 else list(reversed(pairs)))]


def aggregate(jobs,check=False):
    identity=[[j['round'],j['size'],j['scenario'],j['history_limit'],j['policy']] for j in jobs]
    contract.require(contract.same_typed(identity,[list(pair) for pair in process_order(check)]),'History process order/count differs');result=[]
    for policy in POLICIES:
        selected=[j for j in jobs if j['policy']==policy];contract.require(len({j['executable_sha256'] for j in selected})==1,'History binary changed')
        for size in SIZES:
            for scenario in SCENARIOS:
                for limit in LIMITS:
                    group=[j for j in selected if j['size']==size and j['scenario']==scenario and j['history_limit']==limit]
                    expected_metrics=metrics(scenario,limit)+derived_metrics(scenario)
                    contract.require(all(set(j['statistics'])==set(expected_metrics) for j in group),'History statistic fields differ')
                    for metric in expected_metrics:
                        medians=[]
                        for job in group:
                            item=job['statistics'][metric]
                            contract.require(set(item)=={'n','min','median','max'} and type(item['n']) is int and item['n']==(1 if check else 10),'History sample count differs')
                            contract.require(all(type(item[k]) in (int,float) and math.isfinite(item[k]) for k in ('min','median','max')) and 0<=item['min']<=item['median']<=item['max']<1000000,'History statistics differ')
                            medians.append(item['median'])
                        result.append(dict(policy=policy,size=size,scenario=scenario,history_limit=limit,metric=metric,n=len(group),process_medians=medians,
                                           min=min(medians),median=statistics.median(medians),max=max(medians)))
    return result


def sample_table(job,rows):
    return [dict(round=job['round'],size=job['size'],scenario=job['scenario'],history_limit=job['history_limit'],policy=job['policy'],cycle=row['cycle'],warmup=row['warmup'],metric=k,value_ms=v)
            for row in rows for k,v in row['timings'].items()]


def collect(build,output,configuration='Release',check=False):
    spec=load_protocol();source=runner.source_manifest(ROOT);commit=runner.git(ROOT,'rev-parse','HEAD');jobs=[];table=[];replay_count=0
    for round_,size,scenario,limit,policy in process_order(check):
        short='shared' if policy=='shared-rows' else 'whole';directory=output/f'round-{round_}'/f'{size}-{scenario}-history{limit}-{short}';directory.mkdir(parents=True)
        executable=(build/configuration/f'gui_row_history_{short}.exe').resolve(strict=True)
        command=[str(executable),'--size',str(size),'--scenario',scenario,'--history',str(limit)]+(['--check'] if check else []);receipt=directory/'process.json'
        code=runner.main(['--id',f'p2-row-history-{round_}-{size}-{scenario}-{limit}-{short}','--framework','graphics-ui','--workload',spec['case_id'],
                          '--configuration',configuration,'--timeout','60','--output',str(receipt),'--',*command])
        contract.require(code==0,'History native process failed; see receipt')
        process=json.loads(receipt.read_text(encoding='utf-8'));validate_process(process,executable,source,command)
        contract.require(process['source_commit']==commit,'History source commit changed')
        data=json.loads(process['stdout']);rows=validate_profile(data,size,scenario,policy,limit,check);contract.write_json(directory/'profile.json',data)
        job=dict(round=round_,size=size,scenario=scenario,history_limit=limit,policy=policy,executable_sha256=runner.sha256(executable),receipt=receipt.relative_to(output).as_posix(),
                 receipt_sha256=runner.sha256(receipt),profile_sha256=runner.sha256(directory/'profile.json'),statistics=summarize(rows,scenario,limit))
        jobs.append(job);table.extend(sample_table(job,rows));replay_count+=sum(len(group) for row in rows for group in row['history_replay_hashes'])
    contract.require(runner.source_manifest(ROOT)==source,'History source changed during collection');stats=aggregate(jobs,check)
    for filename,records in [('samples.csv',table),('process-medians.csv',stats)]:
        with (output/filename).open('x',encoding='utf-8',newline='') as stream:
            writer=csv.DictWriter(stream,fieldnames=list(records[0]));writer.writeheader();writer.writerows(records)
    return dict(schema_version=1,artifact_kind='hybrid-row-history-pilot',status='passed',run_kind='check' if check else 'pilot',protocol_sha256=runner.sha256(PROTOCOL),source_commit=commit,
                jobs=jobs,statistics=stats,process_count=len(jobs),cycles=len(jobs)*(2 if check else 13),measured_cycles=len(jobs)*(1 if check else 10),
                verified_frames=sum(len(SCENARIOS[j['scenario']])*(2 if check else 13) for j in jobs),measured_frames=sum(len(SCENARIOS[j['scenario']])*(1 if check else 10) for j in jobs),
                replay_frames=replay_count,counter_mode='disabled',history_limits=LIMITS,independent_layout_ms=None,allocation_bytes=None,memory_bytes=None,
                ranking_allowed=False,architecture_selected=False,gpu_verified=False,
                limitations=['FIFO vector reserves limit+1 model slots in model_ms; capture may transiently exceed the limit before timed eviction/move/destruction.',
                             'Current models are captured at initial and each successful mutation; value has two versions and structure six. Idle is not a new version.',
                             'History contains Model copies: whole payload copies versus shared immutable table references. Both use the same reserved FIFO and version IDs.',
                             'History replay copies/renders retained models only in check runs; check timing must not be pooled with pilot.',
                             'Owner teardown happens before final history release; retained current/old rows may move destruction cost to history release/eviction.',
                             'Level zero still constructs/releases an empty History object; this new host is compared internally, not pooled with earlier no-history pilots.',
                             'All current output hashes/bytes checked; first-cycle full witnesses retained. No identity/weak row observers in pilot.',
                             'Sequential local wall-time pilot without affinity/cache/other-PC-work control. No heap/peak memory, pure layout, GPU or architecture ranking.'])


def verify_results(output,build,configuration='Release',check=False):
    """Recompute persisted profiles, receipts, statistics and CSVs without rerunning timing."""
    summary=json.loads((output/'summary.json').read_text(encoding='utf-8'));source=runner.source_manifest(ROOT);jobs=[];table=[];replays=0
    contract.require(summary['status']=='passed' and summary['protocol_sha256']==runner.sha256(PROTOCOL),'History summary differs')
    for job in summary['jobs']:
        receipt=output/job['receipt'];process=json.loads(receipt.read_text(encoding='utf-8'));short='shared' if job['policy']=='shared-rows' else 'whole'
        executable=(build/configuration/f'gui_row_history_{short}.exe').resolve(strict=True)
        command=[str(executable),'--size',str(job['size']),'--scenario',job['scenario'],'--history',str(job['history_limit'])]+(['--check'] if check else [])
        validate_process(process,executable,source,command)
        contract.require(process['source_commit']==summary['source_commit'],'History receipt commit differs')
        data=json.loads(process['stdout']);contract.require(data==json.loads((receipt.parent/'profile.json').read_text(encoding='utf-8')),'History profile differs from stdout')
        rows=validate_profile(data,job['size'],job['scenario'],job['policy'],job['history_limit'],check);stats=summarize(rows,job['scenario'],job['history_limit'])
        contract.require(stats==job['statistics'] and job['executable_sha256']==runner.sha256(executable) and job['receipt_sha256']==runner.sha256(receipt)
                         and job['profile_sha256']==runner.sha256(receipt.parent/'profile.json'),'History statistics/provenance differs')
        jobs.append({**job,'statistics':stats});table.extend(sample_table(job,rows));replays+=sum(len(group) for row in rows for group in row['history_replay_hashes'])
    stats=aggregate(jobs,check);contract.require(stats==summary['statistics'],'History aggregate differs')
    totals=dict(schema_version=1,artifact_kind='hybrid-row-history-pilot',process_count=len(jobs),cycles=len(jobs)*(2 if check else 13),measured_cycles=len(jobs)*(1 if check else 10),
                verified_frames=sum(len(SCENARIOS[j['scenario']])*(2 if check else 13) for j in jobs),measured_frames=sum(len(SCENARIOS[j['scenario']])*(1 if check else 10) for j in jobs),replay_frames=replays)
    totals.update(run_kind='check' if check else 'pilot',counter_mode='disabled',history_limits=LIMITS,independent_layout_ms=None,allocation_bytes=None,memory_bytes=None,
                  ranking_allowed=False,architecture_selected=False,gpu_verified=False)
    for key,value in totals.items():contract.require(contract.same_typed(summary[key],value),f'History summary {key} differs')
    for filename,expected in [('samples.csv',table),('process-medians.csv',stats)]:
        with (output/filename).open(encoding='utf-8',newline='') as stream:actual=list(csv.DictReader(stream))
        contract.require(actual==[{k:str(v) for k,v in row.items()} for row in expected],f'History {filename} differs')
    return summary


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--build',required=True,type=Path);parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--configuration',default='Release');parser.add_argument('--check',action='store_true');parser.add_argument('--unique-run',action='store_true');args=parser.parse_args(argv)
    output=args.output.resolve();created=False
    if args.unique_run:output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False);created=True;summary=collect(args.build.resolve(),output,args.configuration,args.check)
    except (ValueError,KeyError,TypeError,OSError) as error:
        if not created:print(f'History output unavailable: {error}',file=sys.stderr);return 1
        summary=dict(status='failed',failure=str(error),ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary);print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))))
    return 0 if summary['status']=='passed' else 1


if __name__=='__main__':raise SystemExit(main())
