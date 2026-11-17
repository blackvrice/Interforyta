"""Collect counter-free whole/shared model costs with explicit phase and cleanup boundaries."""
import argparse
import csv
import datetime
import functools
import json
import math
from pathlib import Path
import statistics
import sys
import uuid

import authoring_prototypes as contract
import authoring_scale as scale
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT=scale.ROOT
PROTOCOL=ROOT/'fixtures/hybrid-row-cost.json'
POLICIES=['whole-model','shared-rows']
SIZES=[8,32,128]
SCENARIOS={'value':['initial','updated','idle'],'structure':['initial','inserted','reversed','erased','cleared','reinserted','idle']}


def load_protocol():
    data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-hybrid-row-cost-v1',policies=POLICIES,sizes=SIZES,scenarios=SCENARIOS,process_rounds=3,warmup_cycles=3,sample_cycles=10,
                  check_warmup_cycles=1,check_sample_cycles=1,order='reverse-size-scenario-policy-pairs-each-round',input_policy='preflight-type',counter_mode='disabled',
                  external_history_roots=0,clock='steady-clock-wall-ms',independent_layout_ms=None,allocation_bytes=None,retained_root_cost_ms=None,ranking_allowed=False)
    contract.require(contract.same_typed(data,expected),'Row cost protocol differs'); return data


def metrics(scenario):
    contract.require(scenario in SCENARIOS,'Row cost scenario differs')
    return ['style_ms','model_ms','teardown_ms','handle_release_ms']+[phase+'_'+part+'_ms' for phase in SCENARIOS[scenario] for part in ('prepare','record','serialize','release')]+[
        phase+'_mutate_ms' for phase in SCENARIOS[scenario] if phase not in ('initial','idle')]


def derived_metrics(scenario): return ['construct_ms',*[phase+'_prepare_record_ms' for phase in SCENARIOS[scenario]],'recorded_work_ms']


def expected_frames(size,scenario):
    contract.require(type(size) is int and size in SIZES and scenario in SCENARIOS,'Row cost frame identity differs')
    cards=[dict(id=f'item-{i}',title=f'Item {i}',value=i) for i in range(size)]
    tokens=json.loads((ROOT/'fixtures/tokens.json').read_text(encoding='utf-8')); frames=[]
    for sequence,phase in enumerate(SCENARIOS[scenario]):
        if phase=='updated': cards[-1]['value']+=1
        elif phase=='inserted': cards.insert(1,dict(id='added',title='Added',value=24))
        elif phase=='reversed': cards.reverse()
        elif phase=='erased': cards.remove(next(c for c in cards if c['id']=='added'))
        elif phase=='cleared': cards.clear()
        elif phase=='reinserted': cards.insert(0,dict(id='item-0',title='Item new',value=2))
        nodes=[contract.node('dynamic.root','canvas',[0,0,1440,900]),contract.node('dynamic.title','label',[24,24,1000,32],'Dynamic cards')]
        for index,card in enumerate(cards):
            nodes.extend([contract.node('dynamic.card.'+card['id'],'metric',[24,100+100*index,600,56],card['title']+': '+str(card['value']),card['value']),
                          contract.node('dynamic.increment.'+card['id'],'button',[660,100+100*index,140,32],'Increment')])
        frames.append(contract.frame('dashboard',sequence,phase,1440,900,True,nodes,tokens))
    return frames


@functools.lru_cache(maxsize=6)
def expected_wire(size,scenario):
    frames=expected_frames(size,scenario); wires=[json.dumps(frame,ensure_ascii=False,separators=(',',':')).encode('utf-8') for frame in frames]
    return [scale.fingerprint(wire) for wire in wires],[len(wire) for wire in wires],[(len(frame['nodes'])-2)//2 for frame in frames]


def validate_profile(data,size,scenario,policy,check=False):
    spec=load_protocol(); contract.require(policy in POLICIES,'Row cost policy differs'); expected=expected_frames(size,scenario)
    header=dict(schema_version=1,case_id=spec['case_id'],protocol_sha256=runner.sha256(PROTOCOL),policy=policy,size=size,scenario=scenario,run_kind='check' if check else 'pilot',
                counter_mode='disabled',external_history_roots=0,input_policy='preflight-type',independent_layout_ms=None,allocation_bytes=None,retained_root_cost_ms=None)
    contract.require(type(data) is dict and set(data)==set(header)|{'samples','witness_frames'},'Row cost profile fields differ')
    for key,value in header.items(): contract.require(contract.same_typed(data[key],value),f'Row cost {key} differs')
    contract.require(contract.same_typed(data['witness_frames'],expected),'Row cost witness differs')
    warmup=spec['check_warmup_cycles'] if check else spec['warmup_cycles']; measured=spec['check_sample_cycles'] if check else spec['sample_cycles']
    rows=data['samples']; contract.require(type(rows) is list and len(rows)==warmup+measured,'Row cost cycles differ'); hashes,bytes_,counts=expected_wire(size,scenario)
    for index,row in enumerate(rows):
        fields=dict(cycle=index,warmup=index<warmup,frame_fnv1a64=hashes,serialized_bytes=bytes_,row_counts=counts,native_frames=len(expected),final_rows=counts[-1],
                    style_revision=1,style_load_attempts=1,style_load_successes=1,teardown_rejected=True)
        contract.require(type(row) is dict and set(row)==set(fields)|{'timings'},'Row cost row fields differ')
        for key,value in fields.items(): contract.require(contract.same_typed(row[key],value),f'Row cost cycle {index} {key} differs')
        times=row['timings']; contract.require(type(times) is dict and set(times)==set(metrics(scenario)),'Row cost intervals differ')
        for key,value in times.items(): contract.require(type(value) in (int,float) and math.isfinite(value) and 0<=value<20000,f'Row cost invalid {key}')
    return rows


def summarize(rows,scenario):
    measured=[row for row in rows if row['warmup'] is False]; contract.require(measured,'Row cost no measured samples')
    values={metric:[row['timings'][metric] for row in measured] for metric in metrics(scenario)}
    values['construct_ms']=[row['timings']['style_ms']+row['timings']['model_ms'] for row in measured]
    for phase in SCENARIOS[scenario]: values[phase+'_prepare_record_ms']=[row['timings'][phase+'_prepare_ms']+row['timings'][phase+'_record_ms'] for row in measured]
    values['recorded_work_ms']=[sum(row['timings'].values()) for row in measured]
    return {key:dict(n=len(items),min=min(items),median=statistics.median(items),max=max(items)) for key,items in values.items()}


def process_order(check=False):
    pairs=[(size,scenario,policy) for size in SIZES for scenario in SCENARIOS for policy in POLICIES]
    return [(round_,*pair) for round_ in range(1,2 if check else 4) for pair in (pairs if round_%2 else list(reversed(pairs)))]


def aggregate(jobs,check=False):
    identity=[[j['round'],j['size'],j['scenario'],j['policy']] for j in jobs]
    contract.require(contract.same_typed(identity,[list(pair) for pair in process_order(check)]),'Row cost process order/count differs'); result=[]
    for policy in POLICIES:
        selected=[j for j in jobs if j['policy']==policy]; contract.require(len({j['executable_sha256'] for j in selected})==1,'Row cost binary changed between runs/scenarios')
        for size in SIZES:
            for scenario in SCENARIOS:
                group=[j for j in selected if j['size']==size and j['scenario']==scenario]
                for metric in metrics(scenario)+derived_metrics(scenario):
                    medians=[]
                    for job in group:
                        item=job['statistics'][metric]
                        contract.require(type(item['n']) is int and item['n']==(1 if check else 10),'Row cost statistic sample count differs')
                        contract.require(all(type(item[k]) in (int,float) and math.isfinite(item[k]) for k in ('min','median','max')) and 0<=item['min']<=item['median']<=item['max']<1000000,'Row cost statistics differ')
                        medians.append(item['median'])
                    result.append(dict(policy=policy,size=size,scenario=scenario,metric=metric,n=len(group),process_medians=medians,min=min(medians),median=statistics.median(medians),max=max(medians)))
    return result


def collect(build,output,configuration='Release',check=False):
    spec=load_protocol(); source=runner.source_manifest(ROOT); commit=runner.git(ROOT,'rev-parse','HEAD'); jobs=[]; table=[]; frame_count=0
    for round_,size,scenario,policy in process_order(check):
        short='shared' if policy=='shared-rows' else 'whole'; directory=output/f'round-{round_}'/f'{size}-{scenario}-{short}'; directory.mkdir(parents=True)
        executable=(build/configuration/f'gui_row_cost_{short}.exe').resolve(strict=True)
        command=[str(executable),'--size',str(size),'--scenario',scenario]+(['--check'] if check else []); receipt=directory/'process.json'
        code=runner.main(['--id',f'p2-row-cost-{round_}-{size}-{scenario}-{short}','--framework','graphics-ui','--workload',spec['case_id'],
                          '--configuration',configuration,'--timeout','60','--output',str(receipt),'--',*command])
        contract.require(code==0,'Row cost native process failed; see receipt')
        process=json.loads(receipt.read_text(encoding='utf-8')); validate_process(process,executable,source,command)
        contract.require(process['source_commit']==commit,'Row cost source commit changed')
        data=json.loads(process['stdout']); rows=validate_profile(data,size,scenario,policy,check)
        contract.write_json(directory/'profile.json',data)
        jobs.append(dict(round=round_,size=size,scenario=scenario,policy=policy,executable_sha256=runner.sha256(executable),receipt=receipt.relative_to(output).as_posix(),
                         receipt_sha256=runner.sha256(receipt),profile_sha256=runner.sha256(directory/'profile.json'),statistics=summarize(rows,scenario)))
        for row in rows:
            table.extend(dict(round=round_,size=size,scenario=scenario,policy=policy,cycle=row['cycle'],warmup=row['warmup'],metric=metric,value_ms=value) for metric,value in row['timings'].items())
        frame_count+=len(rows)*len(SCENARIOS[scenario])
    contract.require(runner.source_manifest(ROOT)==source,'Row cost source changed during collection'); stats=aggregate(jobs,check)
    for filename,fields,records in [('samples.csv',['round','size','scenario','policy','cycle','warmup','metric','value_ms'],table),
                                   ('process-medians.csv',['policy','size','scenario','metric','n','process_medians','min','median','max'],stats)]:
        with (output/filename).open('x',encoding='utf-8',newline='') as stream:
            writer=csv.DictWriter(stream,fieldnames=fields); writer.writeheader(); writer.writerows(records)
    cycles=len(jobs)*(2 if check else 13); measured=len(jobs)*(1 if check else 10)
    return dict(schema_version=1,artifact_kind='hybrid-row-cost-pilot',status='passed',run_kind='check' if check else 'pilot',protocol_sha256=runner.sha256(PROTOCOL),source_commit=commit,
                jobs=jobs,statistics=stats,process_count=len(jobs),cycles=cycles,measured_cycles=measured,verified_frames=frame_count,
                measured_frames=sum(len(SCENARIOS[j['scenario']])*(1 if check else 10) for j in jobs),
                counter_mode='disabled',external_history_roots=0,independent_layout_ms=None,allocation_bytes=None,retained_root_cost_ms=None,
                ranking_allowed=False,architecture_selected=False,gpu_verified=False,
                limitations=['Both policies use the same counter-free host; history/identity/retained-model probes are excluded from timing runs.',
                             'Fresh style file read/parse/preflight and model/input construction are separate; no OS cold-cache control.',
                             'Prepare includes composition/validation/paint/snapshot replacement; pure layout time is unavailable.',
                             'Output release covers caller Frame and JSON wire; teardown excludes the held weak handle, whose final release is separately timed.',
                             'Value ends with N rows and structure with one row; clear includes prior model release, and teardown sizes must not be conflated.',
                             'Recorded work sums only explicit intervals; fingerprints/witness/profile/file I/O and clock/map overhead are excluded.',
                             'Local sequential wall-time pilot without affinity/cache/other-PC-work control; no memory/GPU/productivity or architecture ranking.'])


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__); parser.add_argument('--build',required=True,type=Path); parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--configuration',default='Release'); parser.add_argument('--check',action='store_true'); parser.add_argument('--unique-run',action='store_true'); args=parser.parse_args(argv)
    output=args.output.resolve(); created=False
    if args.unique_run: output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False); created=True; summary=collect(args.build.resolve(),output,args.configuration,args.check)
    except (ValueError,KeyError,TypeError,OSError) as error:
        if not created: print(f'Row cost output unavailable: {error}',file=sys.stderr); return 1
        summary=dict(status='failed',failure=str(error),ranking_allowed=False,architecture_selected=False)
    contract.write_json(output/'summary.json',summary); print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))))
    return 0 if summary['status']=='passed' else 1


if __name__=='__main__': raise SystemExit(main())
