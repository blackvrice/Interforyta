"""Registered C2 source patches, independent full recording oracle and bounded diagnostic validation."""
import copy
import difflib
import hashlib
import json
from pathlib import Path
import re
import authoring_component_change as c1
import authoring_prototypes as base
import run_experiment as runner

ROOT=base.ROOT;PROTOCOL=ROOT/'fixtures/controlled-change.json'
MODES=['builder','ast','aot','hybrid'];STAGES=['baseline','change','known-fault','recovery','restore']
PATHS=dict(builder=['prototypes/cpp-builder/app.hpp'],ast=['prototypes/declarative-dsl/dashboard_change.gui'],aot=['prototypes/declarative-dsl/dashboard_change.gui'],
           hybrid=['prototypes/hybrid-cpp-style/app.hpp','prototypes/hybrid-cpp-style/component_change.gstyle'])
CANDIDATES=dict(builder='cpp-builder',ast='declarative-dsl',aot='declarative-dsl',hybrid='hybrid-cpp-style')
TARGETS=dict(builder='gui_component_change_builder',ast='gui_component_change_ast',aot='gui_component_change_aot',hybrid='gui_component_change_hybrid')
DIRECTORIES=dict(builder='cpp-builder',ast='declarative-dsl',aot='declarative-dsl',hybrid='hybrid-cpp-style')


def equal(value,expected,message):base.require(base.same_typed(value,expected),message)
def load_protocol():
    data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-controlled-change-c2-v1',base_case='p2-component-change-v1',modes=MODES,process_rounds=3,stages=STAGES,order='reverse-modes-each-round',
                  label_prefix='Metric • ',button_text='Apply change',button_size=[192,36],fault_field='missing_metric',
                  expected_rejection=dict(builder='native-build',ast='startup-checker',aot='aot-checker-build',hybrid='native-build'),configuration='Release',parallel=2,dsl_policy='shared-environment',
                  snapshot='fresh-source-and-build-per-round-mode',frames_per_success=18,successful_recordings=48,successful_frames=864,expected_builds=60,expected_compile_rejections=9,expected_startup_rejections=3,
                  ttfa_ms=None,ttfi_ms=None,tfc_ms=None,ttm_ms=None,blind_ttd_ms=None,gpu_verified=False,ranking_allowed=False,architecture_selected=False)
    equal(data,expected,'Controlled C2 protocol differs');return data


def replace_once(text,old,new):
    base.require(text.count(old)==1,'C2 patch anchor differs: '+old);return text.replace(old,new)


def patches(mode,original):
    """Hand-authored source-change corpus. Reapplication time is never authoring TTM."""
    base.require(mode in MODES and set(original)==set(PATHS[mode]),'C2 patch source set differs');changed={k:v.decode('utf-8') for k,v in original.items()}
    primary=PATHS[mode][0];text=changed[primary]
    if mode=='builder':
        text=replace_once(text,'.label(card.title + separator + std::to_string(card.value))','.label(std::string("Metric • ") + card.title + separator + std::to_string(card.value))')
        text=replace_once(text,'.label(std::string(input::change_button_text))','.label("Apply change")')
        text=replace_once(text,'.at(input::change_button_x, input::change_button_y, input::change_button_width, input::change_button_height)',
                          '.at(input::change_button_x, input::change_button_y, 192, 36)')
    elif mode in ('ast','aot'):
        text=replace_once(text,'text: caption + " = " + string(amount);','text: "Metric • " + caption + " = " + string(amount);')
        text=replace_once(text,'fixed(24, 500, 180, 32)','fixed(24, 500, 192, 36)');text=replace_once(text,'text: "Update latency";','text: "Apply change";')
    else:
        text=replace_once(text,'card.title + (input::component_change ?','std::string("Metric • ") + card.title + (input::component_change ?')
        text=replace_once(text,'std::string(input::change_button_text), {}, true,','std::string("Apply change"), {}, true,')
        style=changed[PATHS[mode][1]];style=replace_once(style,'dashboard_update_width: 180;','dashboard_update_width: 192;');style=replace_once(style,'dashboard_update_height: 32;','dashboard_update_height: 36;');changed[PATHS[mode][1]]=style
    changed[primary]=text;fault=copy.deepcopy(changed)
    fault[primary]=replace_once(text,'card.value' if mode in ('ast','aot') else 'std::to_string(card.value)',
                               'card.missing_metric' if mode in ('ast','aot') else 'std::to_string(card.missing_metric)')
    encode=lambda values:{k:v.encode('utf-8') for k,v in values.items()}
    return { 'baseline':dict(original),'change':encode(changed),'known-fault':encode(fault),'recovery':encode(changed),'restore':dict(original)}


def source_diff(before,after):
    files=[];added=removed=0;patch=[]
    for name in sorted(before):
        if before[name]==after[name]:continue
        files.append(name);old=before[name].decode('utf-8').splitlines(True);new=after[name].decode('utf-8').splitlines(True)
        patch.extend(difflib.unified_diff(old,new,fromfile='a/'+name,tofile='b/'+name))
        for tag,i,j,k,l in difflib.SequenceMatcher(a=old,b=new).get_opcodes():
            if tag in ('delete','replace'):removed+=j-i
            if tag in ('insert','replace'):added+=l-k
    return ''.join(patch).encode('utf-8'),dict(changed_files=files,file_count=len(files),added_lines=added,removed_lines=removed,
        before_bytes=sum(len(v) for v in before.values()),after_bytes=sum(len(v) for v in after.values()),
        source_sha256={k:hashlib.sha256(v).hexdigest() for k,v in after.items()})


def reference(mode,changed):
    p=load_protocol();expected=c1.reference();expected.update(artifact_kind='candidate-recording',candidate=CANDIDATES[mode])
    if changed:
        for frame in expected['frames']:
            if frame['workload']!='dashboard':continue
            for node in frame['nodes']:
                if node['role']=='metric':node['text']=p['label_prefix']+node['text']
                elif node['id']=='dashboard.update-latency':node['text']=p['button_text'];node['bounds'][2:]=p['button_size']
            nodes={n['id']:n for n in frame['nodes']}
            for paint in frame['paint']:
                node=nodes[paint['node']]
                if node['id']=='dashboard.update-latency':paint['bounds']=list(node['bounds'])
                if paint['op']=='text':paint['text']=node['text']
    return expected


def validate_recording(data,stderr,mode,changed):
    equal(data,reference(mode,changed),'C2 full recording differs')
    if mode in ('ast','aot'):
        equal(json.loads(stderr),dict(dsl_execution=dict(mode='cpp-aot' if mode=='aot' else 'ast-interpreter',frontend_calls=0 if mode=='aot' else 2,
              interpreted_frames=0 if mode=='aot' else 18,compiled_frames=18 if mode=='aot' else 0)),'C2 actual DSL execution differs')
    elif mode=='hybrid':equal(json.loads(stderr),dict(hybrid_execution=dict(mode='hybrid-cpp-style',frames=18,style_revision=1,style_load_attempts=1,style_load_successes=1)),'C2 actual Hybrid execution differs')
    else:equal(stderr,'','Unexpected Builder diagnostic output')
    return dict(status='passed',mode=mode,changed=changed,verified_frames=18,settings_frames_unchanged=True,actual_callback_and_execution_verified=True,gpu_verified=False,ranking_allowed=False)


def diagnostic(mode,build,run=None):
    base.require(mode in MODES,'Unknown controlled diagnostic mode')
    if mode=='ast':
        base.require(build['status']=='passed' and build['exit_code']==0 and run is not None and run['status']=='failed' and type(run['exit_code']) is int and run['exit_code']!=0,'C2 AST rejection stage differs')
        text=run['stdout']+run['stderr'];match=re.search(r'(dashboard_change\.gui):(\d+):(\d+): (E_NAME):[^\r\n]*missing_metric',text)
    else:
        base.require(build['status']=='failed' and type(build['exit_code']) is int and build['exit_code']!=0 and run is None,'C2 compile rejection stage differs')
        text=build['stdout']+build['stderr']
        match=re.search(r'(dashboard_change\.gui):(\d+):(\d+): (E_NAME):[^\r\n]*missing_metric',text) if mode=='aot' else re.search(r'(app\.hpp)\((\d+),(\d+)\): error (C\d+):[^\r\n]*missing_metric',text)
    base.require(match is not None,'C2 expected source diagnostic missing')
    return dict(status='expected-rejection-observed',mode=mode,stage=load_protocol()['expected_rejection'][mode],source_file=match[1],line=int(match[2]),column=int(match[3]),category=match[4],
                known_fault=True,blind_ttd_ms=None,failed_build_binary_executed=False)
