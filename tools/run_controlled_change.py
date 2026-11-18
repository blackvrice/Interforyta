"""Execute registered C2 edits/faults/recovery in isolated source/build snapshots."""
import argparse
import csv
import datetime
import hashlib
import io
import json
import math
from pathlib import Path
import statistics
import sys
import time
import uuid
import xml.etree.ElementTree as ET
import controlled_change as task
import authoring_prototypes as base
import run_experiment as runner

ROOT=base.ROOT


def write_json(path,value):base.write_json(path,value)
def artifact(path):return dict(path=str(path),sha256=runner.sha256(path),bytes=path.stat().st_size,mtime_ns=path.stat().st_mtime_ns) if path.is_file() else None


def state(build,mode):
    directory=build/'prototypes'/task.DIRECTORIES[mode];generated=directory/'generated';target=task.TARGETS[mode]
    return dict(executable=artifact(directory/'Release'/(target+'.exe')),object=artifact(directory/(target+'.dir')/'Release/main.obj'),
                generated_header=artifact(generated/'generated_renderers.hpp') if mode=='aot' else None,
                source_map=artifact(generated/'generated_renderers.hpp.map.json') if mode=='aot' else None,
                generation_stamp=artifact(generated/'renderers.stamp') if mode=='aot' else None)


def execute(command,receipt,snapshot,identity,expected=None):
    runner.main(['--id',identity,'--framework','graphics-ui','--workload',task.load_protocol()['case_id'],'--configuration','Release','--compiler','MSVC 19.44',
                 '--timeout','180','--output',str(receipt),'--',*map(str,command)],workspace=snapshot)
    data=json.loads(receipt.read_text(encoding='utf-8'))
    base.require(data['failure'] is None and data['source_changed_during_run'] is False and data['executable_changed_during_run'] is False,'C2 process timed out/failed to start or changed inputs')
    task.equal(data['source_sha256'],runner.source_manifest(snapshot),'C2 actual snapshot source differs')
    task.equal(data['command'],list(map(str,command)),'C2 actual command differs')
    if expected is not None:base.require(data['status']==expected and (data['exit_code']==0)==(expected=='passed'),'C2 unexpected process result')
    return data


def snapshot_source(path,manifest):
    path.mkdir(parents=True,exist_ok=False)
    for name,digest in manifest.items():
        target=(path/name).resolve();base.require(target.is_relative_to(path.resolve()),'C2 snapshot path escapes workspace')
        content=(ROOT/name).read_bytes();base.require(hashlib.sha256(content).hexdigest()==digest,'Parent source changed during C2 snapshot')
        target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(content)
    task.equal(runner.source_manifest(path),manifest,'C2 snapshot differs from parent')


def configure(snapshot,build,mode):
    return ['cmake','-S',snapshot,'-B',build,'-G','Visual Studio 17 2022','-A','x64','-DBUILD_TESTING=OFF','-DGUI_BUILD_COMPONENT_CHANGE=ON',
            '-DGUI_BUILD_CPP_BUILDER='+('ON' if mode=='builder' else 'OFF'),'-DGUI_BUILD_HYBRID='+('ON' if mode=='hybrid' else 'OFF'),
            '-DGUI_BUILD_DECLARATIVE_DSL='+('ON' if mode in ('ast','aot') else 'OFF'),'-DGUI_BUILD_DSL_AOT='+('ON' if mode=='aot' else 'OFF'),
            '-DGUI_DSL_USE_SHARED_SCOPES=ON','-DGUI_BUILD_DYNAMIC_LIST=OFF','-DGUI_BUILD_LOCAL_STATE=OFF','-DGUI_BUILD_PURE_LAYOUT_STUDY=OFF',
            '-DGUI_BUILD_IMGUI=OFF','-DGUI_BUILD_RMLUI=OFF','-DGUI_BUILD_SLINT=OFF','-DGUI_BUILD_QT=OFF','-DGUI_BUILD_SDK_PROBE=OFF']


def configuration(build,mode):
    cache=(build/'CMakeCache.txt').read_text(encoding='utf-8');flags=['BUILD_TESTING','GUI_BUILD_SDK_PROBE','GUI_BUILD_IMGUI','GUI_BUILD_RMLUI','GUI_BUILD_SLINT','GUI_BUILD_QT']
    for flag in flags:base.require(flag+':BOOL=OFF' in cache,'C2 isolation configuration differs: '+flag)
    project=build/'prototypes'/task.DIRECTORIES[mode]/(task.TARGETS[mode]+'.vcxproj');ns={'m':'http://schemas.microsoft.com/developer/msbuild/2003'};tree=ET.parse(project)
    groups=[g for g in tree.findall('m:ItemDefinitionGroup',ns) if 'Release|x64' in g.attrib.get('Condition','')];base.require(len(groups)==1,'C2 Release target definitions missing')
    definitions=groups[0].find('m:ClCompile/m:PreprocessorDefinitions',ns).text.split(';');base.require('GUI_AUTHORING_COMPONENT_CHANGE' in definitions,'C2 target is not the registered C1 workload')
    if mode in ('ast','aot'):base.require('GUI_DSL_DEFAULT_SHARED_SCOPES' in definitions and 'GUI_DSL_COPY_SCOPES' not in definitions,'C2 DSL evaluation policy differs')
    base.require(('GUI_DSL_AOT' in definitions)==(mode=='aot'),'C2 AOT target policy differs')
    return dict(status='passed',mode=mode,release_definitions=definitions,isolation_flags={flag:'OFF' for flag in flags},project_sha256=runner.sha256(project))


def run_case(mode,round_index,output,workspace,parent):
    snapshot=workspace/'source';build=workspace/'build';snapshot_source(snapshot,parent)
    original={name:(snapshot/name).read_bytes() for name in task.PATHS[mode]};variants=task.patches(mode,original)
    configured=execute(configure(snapshot,build,mode),output/'configure.json',snapshot,f'c2-r{round_index}-{mode}-configure','passed')
    config=configuration(build,mode);write_json(output/'configuration.json',config)
    cases=[];previous=original
    for stage in task.STAGES:
        folder=output/stage;folder.mkdir();before=state(build,mode);start=time.perf_counter();started=datetime.datetime.now(datetime.timezone.utc).isoformat()
        contents=variants[stage];patch,metrics=task.source_diff(previous,contents);patch_start=time.perf_counter()
        for name,content in contents.items():
            if (snapshot/name).read_bytes()!=content:(snapshot/name).write_bytes(content)
            archived=folder/'sources'/name;archived.parent.mkdir(parents=True,exist_ok=True);archived.write_bytes(content)
        apply_ms=(time.perf_counter()-patch_start)*1000;(folder/'source.patch').write_bytes(patch)
        expected_manifest=dict(parent);expected_manifest.update({name:hashlib.sha256(content).hexdigest() for name,content in contents.items()});task.equal(runner.source_manifest(snapshot),expected_manifest,'C2 changed unexpected source')
        build_command=['cmake','--build',str(build),'--config','Release','--target',task.TARGETS[mode],'--parallel','2']
        expected_failure=stage=='known-fault' and mode!='ast'
        receipt=execute(build_command,folder/'build.json',snapshot,f'c2-r{round_index}-{mode}-{stage}-build','failed' if expected_failure else 'passed')
        after=state(build,mode);run=None;diagnostic=None;validation=None;native_executed=False
        if expected_failure:
            base.require(before['executable'] is not None and before['executable']==after['executable'],'C2 failed compile changed last valid executable')
            if mode=='aot':
                for key in ('generated_header','source_map','object'):task.equal(before[key],after[key],'C2 failed AOT generation replaced last valid '+key)
            diagnostic=task.diagnostic(mode,receipt);write_json(folder/'diagnostic.json',diagnostic)
        else:
            executable=Path(after['executable']['path']);base.require(after['executable']['sha256']==runner.sha256(executable),'C2 built executable changed')
            run=execute([str(executable)],folder/'execution.json',snapshot,f'c2-r{round_index}-{mode}-{stage}-native','failed' if stage=='known-fault' else 'passed');native_executed=True
            task.equal(run['executable'],dict(path=str(executable),sha256=after['executable']['sha256']),'C2 actual native executable differs')
            if stage=='known-fault':diagnostic=task.diagnostic(mode,receipt,run);write_json(folder/'diagnostic.json',diagnostic)
            else:
                validation=task.validate_recording(json.loads(run['stdout']),run['stderr'],mode,stage in ('change','recovery'))
                with (folder/'recording.json').open('x',encoding='utf-8',newline='\n') as stream:stream.write(run['stdout'])
                write_json(folder/'validation.json',validation)
        if mode=='aot' and after['generated_header'] is not None:
            for key in ('generated_header','source_map'):
                path=Path(after[key]['path']);(folder/path.name).write_bytes(path.read_bytes())
        evidence=dict(round=round_index,mode=mode,stage=stage,status='expected-rejection-observed' if stage=='known-fault' else 'passed',started_at=started,
                      finished_at=datetime.datetime.now(datetime.timezone.utc).isoformat(),apply_build_validate_ms=(time.perf_counter()-start)*1000,patch_apply_ms=apply_ms,
                      build_wall_ms=receipt['process_wall_ms'],native_wall_ms=run['process_wall_ms'] if run else None,verified_frames=18 if validation else 0,
                      source_manifest_sha256=hashlib.sha256(json.dumps(expected_manifest,sort_keys=True,separators=(',',':')).encode()).hexdigest(),source_sha256=expected_manifest,
                      source_diff=metrics,source_patch_sha256=runner.sha256(folder/'source.patch'),before=before,after=after,known_fault=stage=='known-fault',native_executed=native_executed,
                      failed_build_binary_executed=False,diagnostic=diagnostic,build_receipt_sha256=runner.sha256(folder/'build.json'),
                      execution_receipt_sha256=runner.sha256(folder/'execution.json') if run else None,recording_sha256=runner.sha256(folder/'recording.json') if validation else None,
                      validation_sha256=runner.sha256(folder/'validation.json') if validation else None,
                      ttfa_ms=None,ttfi_ms=None,tfc_ms=None,ttm_ms=None,blind_ttd_ms=None)
        write_json(folder/'evidence.json',evidence);cases.append(evidence);previous=contents
    task.equal(runner.source_manifest(snapshot),parent,'C2 snapshot did not restore all original bytes')
    return dict(round=round_index,mode=mode,source_snapshot=str(snapshot),build=str(build),configure_wall_ms=configured['process_wall_ms'],configure_sha256=runner.sha256(output/'configure.json'),configuration_sha256=runner.sha256(output/'configuration.json'),
                source_restored=True,changed_source_metrics=task.source_diff(original,variants['change'])[1],stages=cases)


def csv_bytes(rows,fields):
    out=io.StringIO(newline='');writer=csv.DictWriter(out,fieldnames=fields,lineterminator='\n');writer.writeheader();writer.writerows(rows);return out.getvalue().encode('utf-8')


def aggregate(jobs):
    groups=[]
    for mode in task.MODES:
        for stage in task.STAGES:
            rows=[row for job in jobs if job['mode']==mode for row in job['stages'] if row['stage']==stage];base.require(len(rows)==3,'C2 independent case group incomplete')
            metrics={}
            for key in ('build_wall_ms','apply_build_validate_ms','patch_apply_ms','native_wall_ms'):
                values=[r[key] for r in rows]
                if all(v is None for v in values):metrics[key]=None;continue
                base.require(all(type(v) in (int,float) and math.isfinite(v) and v>=0 for v in values),'C2 duration missing/invalid')
                metrics[key]=dict(round_values=values,min=min(values),median=statistics.median(values),max=max(values))
            groups.append(dict(mode=mode,stage=stage,independent_snapshots=3,metrics=metrics))
    return groups


def collect(output,workspace):
    p=task.load_protocol();source=runner.source_manifest(ROOT);commit=runner.git(ROOT,'rev-parse','HEAD');jobs=[]
    base.require(workspace.resolve().is_relative_to((ROOT/'out').resolve()),'Controlled trial workspace must stay under GraphicsUI/out')
    workspace.mkdir(parents=True,exist_ok=False)
    for round_index in range(1,p['process_rounds']+1):
        order=list(task.MODES)
        if round_index%2==0:order.reverse()
        for mode in order:
            name=f'r{round_index}-{mode}';folder=output/name;folder.mkdir();work=workspace/name;work.mkdir()
            jobs.append(run_case(mode,round_index,folder,work,source));task.equal(runner.source_manifest(ROOT),source,'Original GraphicsUI source changed during C2 trial')
            print(json.dumps(dict(case=name,status='passed')),flush=True)
    stages=[s for j in jobs for s in j['stages']];base.require(len(stages)==60 and sum(s['verified_frames'] for s in stages)==864,'C2 final case/frame count differs')
    rows=[{k:s[k] for k in ('round','mode','stage','status','build_wall_ms','apply_build_validate_ms','patch_apply_ms','native_wall_ms','verified_frames')} for s in stages]
    fields=['round','mode','stage','status','build_wall_ms','apply_build_validate_ms','patch_apply_ms','native_wall_ms','verified_frames'];(output/'stages.csv').write_bytes(csv_bytes(rows,fields))
    return dict(schema_version=1,artifact_kind='controlled-change-c2-comparison',status='passed',source_commit=commit,source_sha256=source,protocol_sha256=runner.sha256(task.PROTOCOL),
                cases=12,builds=60,configure_processes=12,successful_recordings=48,verified_frames=864,expected_compile_rejections=9,expected_startup_rejections=3,
                original_source_unchanged=True,snapshots_restored=True,failed_build_binary_executed=False,workspace=str(workspace),jobs=jobs,groups=aggregate(jobs),stages_csv_sha256=runner.sha256(output/'stages.csv'),
                ttfa_ms=None,ttfi_ms=None,tfc_ms=None,ttm_ms=None,blind_ttd_ms=None,gpu_verified=False,ranking_allowed=False,architecture_selected=False,
                limitations=['One AI-authored patch corpus replayed in fresh isolated snapshots; scripted patch time is not human or AI authoring TTM.',
                             'Known missing-field fault and repair; no blind diagnosis or independent human group.',
                             'AST/AOT share one DSL authoring surface; compiler/startup rejection stages differ.',
                             'Warm target rebuild after per-case bootstrap; OS cache/other PC activity/power/temperature remain uncontrolled.',
                             'Receipts hash actual mutation snapshots; repository commit anchors the parent, not commits of each mutation.',
                             'Historical native executable hashes are captured in before/after states and process receipts; binaries are rebuilt in place, not distributed.'])


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--output',type=Path,required=True);parser.add_argument('--workspace',type=Path,required=True);args=parser.parse_args(argv)
    output=args.output.resolve();created=False
    try:
        output.mkdir(parents=True,exist_ok=False);created=True;summary=collect(output,args.workspace.resolve())
    except (OSError,ValueError,KeyError,TypeError) as error:
        if not created:print(f'C2 output unavailable: {error}',file=sys.stderr);return 1
        summary=dict(status='failed',failure=str(error),ttm_ms=None,blind_ttd_ms=None,ranking_allowed=False)
    write_json(output/'summary.json',summary);print(json.dumps(dict(status=summary['status'],summary=str(output/'summary.json'))));return 0 if summary['status']=='passed' else 1


if __name__=='__main__':raise SystemExit(main())
