"""Recompute C2 source patches, raw process/diagnostic/recording evidence, CSV and summaries."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import sys
import controlled_change as task
import run_controlled_change as controller
import authoring_prototypes as base
import run_experiment as runner


def process(path,command,source,status):
    p=json.loads(path.read_text(encoding='utf-8'))
    for key,value in dict(schema_version=2,status=status,source_sha256=source,command=list(map(str,command)),source_changed_during_run=False,executable_changed_during_run=False,failure=None).items():task.equal(p[key],value,'C2 receipt '+key+' differs')
    base.require(type(p['exit_code']) is int and (p['exit_code']==0)==(status=='passed'),'C2 raw exit code differs')
    task.equal(p['fixture_sha256'],{k:v for k,v in source.items() if k.startswith('fixtures/')},'C2 receipt fixture manifest differs')
    base.require(type(p['process_wall_ms']) in (int,float) and math.isfinite(p['process_wall_ms']) and p['process_wall_ms']>=0,'C2 raw process duration differs')
    return p


def verify(folder):
    s=json.loads((folder/'summary.json').read_text(encoding='utf-8'));spec=task.load_protocol()
    for key,value in dict(schema_version=1,artifact_kind='controlled-change-c2-comparison',status='passed',protocol_sha256=runner.sha256(task.PROTOCOL),cases=12,builds=60,configure_processes=12,successful_recordings=48,verified_frames=864,
                          expected_compile_rejections=9,expected_startup_rejections=3,original_source_unchanged=True,snapshots_restored=True,failed_build_binary_executed=False,ttfa_ms=None,ttfi_ms=None,tfc_ms=None,ttm_ms=None,blind_ttd_ms=None,gpu_verified=False,ranking_allowed=False,architecture_selected=False).items():task.equal(s[key],value,'C2 summary '+key+' differs')
    expected=[]
    for r in range(1,4):expected.extend((r,m) for m in (list(reversed(task.MODES)) if r==2 else task.MODES))
    base.require(all(type(j['round']) is int for j in s['jobs']),'C2 round type differs');task.equal([(j['round'],j['mode']) for j in s['jobs']],expected,'C2 order/case set differs')
    parent=s['source_sha256'];successes=compile_rejected=startup_rejected=0
    for job in s['jobs']:
        r,mode=job['round'],job['mode'];case=folder/f'r{r}-{mode}';snapshot=Path(job['source_snapshot']);build=Path(job['build'])
        original={name:(case/'baseline/sources'/name).read_bytes() for name in task.PATHS[mode]};variants=task.patches(mode,original)
        for name,data in original.items():task.equal(hashlib.sha256(data).hexdigest(),parent[name],'C2 original source differs')
        configured=process(case/'configure.json',controller.configure(snapshot,build,mode),parent,'passed');task.equal(runner.sha256(case/'configure.json'),job['configure_sha256'],'C2 configure hash differs')
        config=json.loads((case/'configuration.json').read_text(encoding='utf-8'));task.equal(runner.sha256(case/'configuration.json'),job['configuration_sha256'],'C2 configuration hash differs')
        task.equal(config['isolation_flags'],{flag:'OFF' for flag in ['BUILD_TESTING','GUI_BUILD_SDK_PROBE','GUI_BUILD_IMGUI','GUI_BUILD_RMLUI','GUI_BUILD_SLINT','GUI_BUILD_QT']},'C2 actual isolation flags differ')
        base.require('GUI_AUTHORING_COMPONENT_CHANGE' in config['release_definitions'] and ('GUI_DSL_AOT' in config['release_definitions'])==(mode=='aot'),'C2 actual target flags differ')
        if mode in ('ast','aot'):base.require('GUI_DSL_DEFAULT_SHARED_SCOPES' in config['release_definitions'] and 'GUI_DSL_COPY_SCOPES' not in config['release_definitions'],'C2 actual DSL policy differs')
        if build.exists():task.equal(controller.configuration(build,mode),config,'C2 saved Release definitions differ from local project')
        task.equal(configured['process_wall_ms'],job['configure_wall_ms'],'C2 configure duration differs');task.equal(job['changed_source_metrics'],task.source_diff(original,variants['change'])[1],'C2 changed source volume differs')
        task.equal([x['stage'] for x in job['stages']],task.STAGES,'C2 stage sequence differs');previous=original
        for evidence in job['stages']:
            stage=evidence['stage'];path=case/stage;task.equal(json.loads((path/'evidence.json').read_text(encoding='utf-8')),evidence,'C2 stage evidence differs')
            for name,data in variants[stage].items():task.equal((path/'sources'/name).read_bytes(),data,'C2 raw mutation differs')
            patch,metrics=task.source_diff(previous,variants[stage]);task.equal((path/'source.patch').read_bytes(),patch,'C2 source diff differs');task.equal(evidence['source_diff'],metrics,'C2 source diff metrics differ')
            task.equal(evidence['source_patch_sha256'],runner.sha256(path/'source.patch'),'C2 diff hash differs')
            expected_source=dict(parent);expected_source.update({k:hashlib.sha256(v).hexdigest() for k,v in variants[stage].items()})
            task.equal(evidence['source_sha256'],expected_source,'C2 stage source differs');task.equal(evidence['source_manifest_sha256'],hashlib.sha256(json.dumps(expected_source,sort_keys=True,separators=(',',':')).encode()).hexdigest(),'C2 source manifest digest differs')
            failed=stage=='known-fault' and mode!='ast';build_command=['cmake','--build',str(build),'--config','Release','--target',task.TARGETS[mode],'--parallel','2']
            built=process(path/'build.json',build_command,expected_source,'failed' if failed else 'passed');task.equal(runner.sha256(path/'build.json'),evidence['build_receipt_sha256'],'C2 build receipt hash differs');task.equal(built['process_wall_ms'],evidence['build_wall_ms'],'C2 build duration differs')
            for key in ('patch_apply_ms','apply_build_validate_ms'):base.require(type(evidence[key]) in (int,float) and math.isfinite(evidence[key]) and evidence[key]>=0,'C2 automatic duration invalid')
            base.require(evidence['apply_build_validate_ms']>=evidence['build_wall_ms'],'C2 enclosing automatic duration shorter than build')
            task.equal(evidence['failed_build_binary_executed'],False,'C2 failed binary was executed')
            run=None
            if failed:
                compile_rejected+=1;task.equal(evidence['native_executed'],False,'C2 stale native binary executed');task.equal(evidence['verified_frames'],0,'C2 failed build claimed Frames')
                task.equal(evidence['before']['executable'],evidence['after']['executable'],'C2 failed build replaced valid exe');base.require(not (path/'execution.json').exists(),'Unexpected failed-build executable run')
                if mode=='aot':
                    for key in ('generated_header','source_map','object'):task.equal(evidence['before'][key],evidence['after'][key],'C2 failed AOT replaced valid '+key)
            else:
                exe=build/'prototypes'/task.DIRECTORIES[mode]/'Release'/(task.TARGETS[mode]+'.exe')
                run=process(path/'execution.json',[str(exe)],expected_source,'failed' if stage=='known-fault' else 'passed')
                task.equal(run['executable'],dict(path=str(exe),sha256=evidence['after']['executable']['sha256']),'C2 recorded actual native exe differs')
                task.equal(evidence['execution_receipt_sha256'],runner.sha256(path/'execution.json'),'C2 native receipt hash differs');task.equal(evidence['native_wall_ms'],run['process_wall_ms'],'C2 native duration differs')
                if stage=='known-fault':startup_rejected+=1
                else:
                    v=task.validate_recording(json.loads(run['stdout']),run['stderr'],mode,stage in ('change','recovery'));task.equal(v,json.loads((path/'validation.json').read_text(encoding='utf-8')),'C2 validation differs')
                    task.equal((path/'recording.json').read_bytes(),run['stdout'].encode('utf-8'),'C2 recording differs from actual stdout')
                    for key,name in [('recording_sha256','recording.json'),('validation_sha256','validation.json')]:task.equal(evidence[key],runner.sha256(path/name),'C2 native artifact hash differs')
                    task.equal(evidence['verified_frames'],18,'C2 Frame count differs');successes+=1
            if stage=='known-fault':
                d=task.diagnostic(mode,built,run);task.equal(evidence['diagnostic'],d,'C2 diagnostic differs');task.equal(d,json.loads((path/'diagnostic.json').read_text(encoding='utf-8')),'C2 raw parsed diagnostic differs')
            if mode=='aot':
                for key,name in [('generated_header','generated_renderers.hpp'),('source_map','generated_renderers.hpp.map.json')]:task.equal(evidence['after'][key]['sha256'],runner.sha256(path/name),'C2 generated artifact differs')
            previous=variants[stage]
        task.equal(job['source_restored'],True,'C2 snapshot restore unverified')
        if snapshot.exists():task.equal(runner.source_manifest(snapshot),parent,'C2 local snapshot is no longer restored')
        final=job['stages'][-1]['after']['executable'];actual=Path(final['path'])
        if actual.exists():task.equal(runner.sha256(actual),final['sha256'],'C2 final local exe differs from restored recording')
    task.equal((successes,compile_rejected,startup_rejected),(48,9,3),'C2 actual success/rejection totals differ');task.equal(s['groups'],controller.aggregate(s['jobs']),'C2 group statistics differ')
    fields=['round','mode','stage','status','build_wall_ms','apply_build_validate_ms','patch_apply_ms','native_wall_ms','verified_frames'];rows=[{key:stage[key] for key in fields} for job in s['jobs'] for stage in job['stages']]
    task.equal((folder/'stages.csv').read_bytes(),controller.csv_bytes(rows,fields),'C2 raw stage CSV differs');task.equal(runner.sha256(folder/'stages.csv'),s['stages_csv_sha256'],'C2 CSV hash differs')
    return dict(status='passed',source_commit=s['source_commit'],cases=12,builds=60,verified_recordings=48,verified_frames=864,compile_rejections=9,startup_rejections=3,groups=20,ttm_ms=None,blind_ttd_ms=None,ranking_allowed=False)


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('folder',type=Path);args=parser.parse_args(argv)
    try:print(json.dumps(verify(args.folder.resolve())));return 0
    except (OSError,ValueError,KeyError,TypeError) as error:print(f'C2 verification failed: {error}',file=sys.stderr);return 1


if __name__=='__main__':raise SystemExit(main())
