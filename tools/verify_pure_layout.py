"""Collect independent pure layout correctness gates or sequential counter-free pilot processes."""
import argparse
import csv
import datetime
import io
import json
import math
from pathlib import Path
import statistics
import sys
import uuid
import authoring_prototypes as base
import pure_layout as model
import run_experiment as runner
from verify_authoring_candidate import validate_process

ROOT=base.ROOT
TIMINGS=['staging_ms','cache_prune_ms','measure_ms','place_ms']
COUNTS=['requests','measured','hits','pruned','placed']


def equal(actual,wanted,message):base.require(base.same_typed(actual,wanted),message)
def duration(value):base.require(type(value) in (int,float) and math.isfinite(value) and value>=0,'Invalid pure layout duration')


def validate_profile(data,mode,size,probe,check):
    p=model.load_protocol();base.require(mode in model.MODES and type(size) is int and size in model.SIZES and probe in ('counts','timing'),'Invalid pure layout profile identity')
    header=dict(schema_version=1,case_id=p['case_id'],protocol_sha256=runner.sha256(model.PROTOCOL),mode=mode,size=size,run_kind='check' if check else 'pilot',instrumented=probe=='counts')
    equal(set(data),set(header)|{'affinity','samples','witness_frames','expired_sources','final_cache_entries'},'Pure layout profile fields differ')
    for key,value in header.items():equal(data[key],value,'Pure layout '+key+' differs')
    base.require(probe!='counts' or check,'Instrumented pure layout timing pilot forbidden')
    affinity=data['affinity'];equal(set(affinity),{'supported','applied','mask','previous_mask'},'Pure layout affinity fields differ')
    if sys.platform=='win32':
        equal(affinity['supported'],True,'Windows affinity support missing');equal(affinity['applied'],True,'Pure layout process not pinned')
        for key in ('mask','previous_mask'):base.require(type(affinity[key]) is str and affinity[key].isdigit() and str(int(affinity[key]))==affinity[key] and int(affinity[key])>0,'Invalid affinity mask')
        previous=int(affinity['previous_mask']);equal(int(affinity['mask']),previous&-previous,'Pure layout affinity selector differs')
    else:equal(affinity,dict(supported=False,applied=False,mask='',previous_mask=''),'Unexpected non-Windows affinity claim')
    frames=model.reference(size);equal(data['witness_frames'],frames,'Pure layout full source tree/boxes differ')
    expected_counts=model.expected_counts(size,mode);warmup=0 if check else p['warmup_cycles'];cycles=1 if check else warmup+p['sample_cycles']
    equal(data['expired_sources'],cycles,'Pure layout source retained');equal(data['final_cache_entries'],0,'Pure layout final cache retained')
    base.require(type(data['samples']) is list and len(data['samples'])==cycles,'Pure layout cycle count differs')
    for cycle,row in enumerate(data['samples']):
        equal(set(row),{'cycle','warmup','construct_ms','teardown_ms','final_cache_entries','source_expired','events'},'Pure layout sample fields differ')
        for key,value in dict(cycle=cycle,warmup=cycle<warmup,final_cache_entries=0,source_expired=True).items():equal(row[key],value,'Pure layout sample '+key+' differs')
        duration(row['construct_ms']);duration(row['teardown_ms']);base.require(type(row['events']) is list and len(row['events'])==len(frames),'Pure layout sample event count differs')
        for event,expected,counts in zip(row['events'],frames,expected_counts,strict=True):
            equal(set(event),{'event','status','boxes','box_fnv1a64','cache_entries','counts',*TIMINGS},'Pure layout event fields differ')
            for key,value in dict(event=expected['event'],status=expected['status'],boxes=len(expected['boxes']),box_fnv1a64=expected['box_fnv1a64'],cache_entries=counts['cache_entries']).items():equal(event[key],value,'Pure layout event '+key+' differs')
            equal(event['counts'],counts['counts'] if probe=='counts' else None,'Pure layout observed counter differs')
            for key in TIMINGS:duration(event[key])
    return dict(status='passed',mode=mode,size=size,probe=probe,check=check,verified_frames=len(frames),verified_boxes=sum(len(f['boxes']) for f in frames),
                cycles=cycles,measured_cycles=cycles-warmup,instrumented=probe=='counts',affinity=affinity,source_and_cache_released=True,gpu_verified=False,ranking_allowed=False,architecture_selected=False)


def csv_bytes(rows,fields):
    stream=io.StringIO(newline='');writer=csv.DictWriter(stream,fieldnames=fields,lineterminator='\n');writer.writeheader();writer.writerows(rows);return stream.getvalue().encode('utf-8')


def aggregate(jobs,profiles):
    raw=[];process=[]
    for job,data in zip(jobs,profiles,strict=True):
        for row in data['samples']:
            if row['warmup']:continue
            for event in row['events']:
                raw.append(dict(round=job['round'],mode=job['mode'],size=job['size'],cycle=row['cycle'],event=event['event'],**{k:event[k] for k in TIMINGS},
                                layout_ms=event['cache_prune_ms']+event['measure_ms']+event['place_ms']))
        for event in model.EVENTS:
            rows=[r for r in raw if r['round']==job['round'] and r['mode']==job['mode'] and r['size']==job['size'] and r['event']==event]
            process.append(dict(round=job['round'],mode=job['mode'],size=job['size'],event=event,**{k:statistics.median(r[k] for r in rows) for k in [*TIMINGS,'layout_ms']}))
    groups=[]
    for size in model.SIZES:
        for mode in model.MODES:
            for event in model.EVENTS:
                rows=[r for r in process if r['size']==size and r['mode']==mode and r['event']==event];base.require(len(rows)==3,'Pure layout independent process group incomplete')
                metrics={}
                for key in [*TIMINGS,'layout_ms']:
                    values=[r[key] for r in rows];q=statistics.quantiles(values,n=4,method='inclusive')
                    metrics[key]=dict(round_values=values,min=min(values),median=statistics.median(values),max=max(values),iqr=q[2]-q[0])
                groups.append(dict(size=size,mode=mode,event=event,processes=3,metrics=metrics))
    return raw,process,groups


def validate_gate(gate,build,configuration,source):
    base.require(gate is not None,'A matching twelve-process correctness gate is required before timing pilot')
    folder=gate.resolve();summary=json.loads((folder/'summary.json').read_text(encoding='utf-8'))
    for key,value in dict(status='passed',check=True,processes=12,witness_frames=168).items():equal(summary[key],value,'Pure layout gate '+key+' differs')
    equal(summary['source_sha256'],source,'Pure layout gate source differs')
    expected=[(s,m,p) for s in model.SIZES for m in model.MODES for p in ('counts','timing')]
    equal([(j['size'],j['mode'],j['probe']) for j in summary['jobs']],expected,'Pure layout gate jobs differ')
    for job in summary['jobs']:
        receipt=folder/job['receipt'];case=receipt.parent;executable=(build/configuration/f"gui_pure_layout_{job['mode']}_{job['probe']}.exe").resolve(strict=True)
        command=[str(executable),str(job['size']),'--check'];record=json.loads(receipt.read_text(encoding='utf-8'));validate_process(record,executable,source,command)
        for field,name in [('process_sha256','process.json'),('profile_sha256','profile.json'),('validation_sha256','validation.json')]:equal(runner.sha256(case/name),job[field],'Pure layout gate archive hash differs')
        base.require((case/'profile.json').read_bytes()==record['stdout'].encode('utf-8'),'Pure layout gate profile differs from stdout')
        validation=validate_profile(json.loads(record['stdout']),job['mode'],job['size'],job['probe'],True)
        equal(json.loads((case/'validation.json').read_text(encoding='utf-8')),validation,'Pure layout gate validation differs')
        equal(job['executable_sha256'],runner.sha256(executable),'Pure layout gate binary differs')
    return dict(path=str(folder),summary_sha256=runner.sha256(folder/'summary.json'),processes=12,witness_frames=168)


def collect(build,output,configuration,check,gate=None):
    source=runner.source_manifest(ROOT);p=model.load_protocol();jobs=[];profiles=[]
    gate_provenance=None if check else validate_gate(gate,build,configuration,source)
    rounds=1 if check else p['process_rounds']
    for round_index in range(rounds):
        pairs=[(size,mode) for size in model.SIZES for mode in model.MODES]
        if round_index%2:pairs.reverse()
        for size,mode in pairs:
            for probe in (('counts','timing') if check else ('timing',)):
                name=f'r{round_index+1}-{size}-{mode}-{probe}';folder=output/name;folder.mkdir()
                executable=(build/configuration/f'gui_pure_layout_{mode}_{probe}.exe').resolve(strict=True);command=[str(executable),str(size)]+(['--check'] if check else [])
                receipt=folder/'process.json';code=runner.main(['--id','p2-pure-layout-'+name,'--framework','graphics-ui','--workload',p['case_id'],'--configuration',configuration,'--timeout','60','--output',str(receipt),'--',*command])
                base.require(code==0,'Pure layout native process failed; see receipt');r=json.loads(receipt.read_text(encoding='utf-8'));validate_process(r,executable,source,command)
                data=json.loads(r['stdout']);validation=validate_profile(data,mode,size,probe,check)
                with (folder/'profile.json').open('x',encoding='utf-8',newline='\n') as stream:stream.write(r['stdout'])
                base.write_json(folder/'validation.json',validation)
                jobs.append(dict(round=round_index+1,mode=mode,size=size,probe=probe,process_sha256=runner.sha256(receipt),profile_sha256=runner.sha256(folder/'profile.json'),validation_sha256=runner.sha256(folder/'validation.json'),
                                 executable_sha256=r['executable']['sha256'],receipt=name+'/process.json',**{k:v for k,v in validation.items() if k not in ('mode','size','probe')}));profiles.append(data)
    base.require(runner.source_manifest(ROOT)==source,'Source changed during pure layout collection')
    summary=dict(schema_version=1,artifact_kind='pure-layout-comparison',status='passed',source_commit=runner.git(ROOT,'rev-parse','HEAD'),source_sha256=source,check=check,processes=len(jobs),jobs=jobs,gate=gate_provenance,
                 witness_frames=len(jobs)*len(model.EVENTS),measured_cycles=sum(j['measured_cycles'] for j in jobs),memory_bytes=None,gpu_verified=False,ranking_allowed=False,architecture_selected=False,
                 limitations=['Bounded integer Column/Row/Grid and font-unit wrapping, not CSS/Flex conformance or actual font shaping.',
                              'Cache lookup/prune and immutable source staging are explicit costs; placement always traverses all visible boxes.',
                              'One process CPU is pinned on Windows; other PC activity, scheduler, temperature and caches remain uncontrolled.',
                              'Instrumentation is excluded from timing binaries; counter runs are correctness observations only.'])
    if not check:
        rows,process,groups=aggregate(jobs,profiles);summary['groups']=groups
        for name,data,fields in [('samples.csv',rows,['round','mode','size','cycle','event',*TIMINGS,'layout_ms']),('process-medians.csv',process,['round','mode','size','event',*TIMINGS,'layout_ms'])]:
            (output/name).write_bytes(csv_bytes(data,fields));summary[name+'_sha256']=runner.sha256(output/name)
    return summary


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--build',type=Path,required=True);parser.add_argument('--output',type=Path,required=True);parser.add_argument('--check',action='store_true');parser.add_argument('--gate',type=Path);parser.add_argument('--configuration',default='Release');parser.add_argument('--unique-run',action='store_true');args=parser.parse_args(argv)
    output=args.output.resolve();created=False
    if args.unique_run:output/=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S-')+uuid.uuid4().hex[:12]
    try:
        output.mkdir(parents=True,exist_ok=False);created=True;summary=collect(args.build.resolve(),output,args.configuration,args.check,args.gate)
    except (OSError,ValueError,KeyError,TypeError) as error:
        if not created:print(f'Pure layout output unavailable: {error}',file=sys.stderr);return 1
        summary=dict(status='failed',failure=str(error),ranking_allowed=False)
    base.write_json(output/'summary.json',summary);print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))));return 0 if summary['status']=='passed' else 1


if __name__=='__main__':raise SystemExit(main())
