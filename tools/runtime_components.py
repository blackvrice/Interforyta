"""R4 plans, domain oracle and supplied-trace contracts; never launches a GUI or claims native timing evidence."""
import argparse
import json
import math
from pathlib import Path
import statistics

ROOT=Path(__file__).resolve().parents[1]
CASE='r4-component-create-layout-state-v1'
FRAMEWORKS=['qt-quick','slint','dear-imgui','rmlui']
OPERATIONS=['create','narrow_layout','state_update','destroy']
SCOPES=dict(zip(FRAMEWORKS,['live-items','live-components','frame-submissions','live-elements']))


def require(condition,message):
    if not condition:raise ValueError(message)


def same_typed(actual,expected):
    if type(actual) is not type(expected):return False
    if isinstance(expected,dict):return actual.keys()==expected.keys() and all(same_typed(actual[k],v) for k,v in expected.items())
    if isinstance(expected,list):return len(actual)==len(expected) and all(same_typed(a,b) for a,b in zip(actual,expected))
    return actual==expected


def load_protocol(path=None):
    data=json.loads(Path(path or ROOT/'fixtures/runtime-components.json').read_text(encoding='utf-8'))
    require(type(data) is dict,'R4 protocol object required')
    expected=dict(schema_version=1,case_id=CASE,frameworks=FRAMEWORKS,counts=[100,1000,10000],
        process_rounds=3,warmup_cycles=20,sample_cycles=100,pilot=dict(process_rounds=1,warmup_cycles=1,sample_cycles=2),
        operations=OPERATIONS,grid=dict(wide_width=1440,narrow_width=800,breakpoint=1000,wide_columns=4,narrow_columns=2,
        padding=20,gap=20,cell_height=64,max_units=10000),geometry_tolerance_px=0.5,request_timeout_ms=5000,
        observed_unit_scopes=SCOPES,virtualized=False,ranking_allowed=False,layout_cpu_ms=None,gpu_ms=None,input_to_display_ms=None)
    for key,value in expected.items():
        require(key in data and same_typed(data[key],value),'R4 versioned protocol differs: '+key)
    return data


def integer(value,minimum=0):
    return type(value) is int and value>=minimum


def finite(value):
    return type(value) in (int,float) and math.isfinite(value)


def geometry(count,width,index,protocol):
    grid=protocol['grid']
    require(integer(count,1) and count<=grid['max_units'] and integer(index) and index<count,'R4 invalid count/index')
    require(integer(width,1),'R4 invalid width')
    columns=grid['wide_columns'] if width>=grid['breakpoint'] else grid['narrow_columns']
    cell=(width-2*grid['padding']-(columns-1)*grid['gap'])/columns
    require(cell>0,'R4 nonpositive cell width')
    rows=(count+columns-1)//columns
    return dict(x=grid['padding']+(index%columns)*(cell+grid['gap']),
        y=grid['padding']+(index//columns)*(grid['cell_height']+grid['gap']),width=cell,height=grid['cell_height']),columns,2*grid['padding']+rows*grid['cell_height']+(rows-1)*grid['gap']


def expected_observation(count,cycle,operation,protocol):
    require(count in protocol['counts'] and integer(count,1) and integer(cycle) and operation in OPERATIONS,'R4 unsupported task')
    width=protocol['grid']['wide_width'] if operation=='create' else protocol['grid']['narrow_width']
    if operation=='destroy':return dict(width=width,columns=0,content_height=0,observed_unit_count=0,probes=[])
    target=cycle*997%count
    ids={0,count//2,count-1}
    if operation=='state_update':ids.add(target)
    probes=[]
    for index in sorted(ids):
        bounds,columns,height=geometry(count,width,index,protocol)
        version=cycle+1 if operation=='state_update' and index==target else 0
        probes.append(dict(id=index,version=version,label=f'Updated Item {index} #{version}' if version else f'Item {index}',**bounds))
    return dict(width=width,columns=columns,content_height=height,observed_unit_count=count,probes=probes)


def validate_observation(actual,expected,protocol):
    require(type(actual) is dict,'R4 live observation required')
    for key in ('width','columns','observed_unit_count'):
        require(integer(actual.get(key)) and actual[key]==expected[key],'R4 live geometry/count differs: '+key)
    tolerance=protocol['geometry_tolerance_px']
    require(finite(actual.get('content_height')) and abs(actual['content_height']-expected['content_height'])<=tolerance,'R4 content height differs')
    probes=actual.get('probes')
    require(type(probes) is list and len(probes)==len(expected['probes']),'R4 missing or duplicate probes')
    for probe,wanted in zip(probes,expected['probes']):
        require(type(probe) is dict,'R4 live probe required')
        for key in ('id','version'):
            require(integer(probe.get(key)) and probe[key]==wanted[key],'R4 stale identity/version')
        require(probe.get('label')==wanted['label'],'R4 stale observed label')
        for key in ('x','y','width','height'):
            require(finite(probe.get(key)) and abs(probe[key]-wanted[key])<=tolerance,'R4 live probe geometry differs: '+key)


def validate_trace(data,framework,count,pilot=False,protocol=None,*,preview=False):
    protocol=protocol or load_protocol()
    require(type(data) is dict,'R4 trace object required')
    require(framework in FRAMEWORKS and type(pilot) is bool and integer(count,1) and count in protocol['counts'],'R4 task identity invalid')
    require(not (preview and pilot),'R4 preview and pilot are separate modes')
    task=dict(warmup_cycles=0,sample_cycles=1) if preview else protocol['pilot'] if pilot else protocol
    expected=dict(schema_version=1,case_id=CASE,framework=framework,count=count,pilot=pilot,complete=True,
        warmup_cycles=task['warmup_cycles'],sample_cycles=task['sample_cycles'],virtualized=False,
        observed_unit_scope=SCOPES[framework],layout_cpu_ms=None,gpu_ms=None,input_to_display_ms=None)
    for key,value in expected.items():
        require(key in data and type(data[key]) is type(value) and data[key]==value,'R4 trace metadata differs: '+key)
    samples=data.get('samples')
    cycles=task['warmup_cycles']+task['sample_cycles']
    require(type(samples) is list and len(samples)==cycles*len(OPERATIONS),'R4 incomplete sample sequence')
    for i,row in enumerate(samples):
        require(type(row) is dict,'R4 sample object required')
        cycle,op=divmod(i,len(OPERATIONS));operation=OPERATIONS[op]
        require(integer(row.get('cycle')) and row['cycle']==cycle and row.get('operation')==operation,'R4 order/cycle differs')
        require(type(row.get('warmup')) is bool and row['warmup']==(cycle<task['warmup_cycles']),'R4 warmup differs')
        dispatch,observed=row.get('dispatch_ms'),row.get('observed_ms')
        require(finite(dispatch) and finite(observed) and 0<=dispatch<=observed<=protocol['request_timeout_ms'] and observed>0,'R4 invalid timing interval')
        validate_observation(row.get('observation'),expected_observation(count,cycle,operation,protocol),protocol)
    return samples


def statistics_for(samples):
    result={}
    for operation in OPERATIONS:
        selected=[r for r in samples if r['operation']==operation and r['warmup'] is False]
        require(bool(selected),'R4 no measured samples')
        result[operation]={}
        for field in ('dispatch_ms','observed_ms'):
            values=sorted(r[field] for r in selected)
            require(all(finite(v) and v>=0 for v in values),'R4 nonfinite statistic input')
            result[operation][field]=dict(n=len(values),min=values[0],max=values[-1],mean=statistics.mean(values),
                sample_stdev=statistics.stdev(values) if len(values)>1 else None,
                **{f'p{p}':values[math.ceil(p*len(values)/100)-1] for p in (50,95,99)})
    return result


def plan(protocol,pilot=False):
    task=protocol['pilot'] if pilot else protocol;jobs=[]
    for round_index in range(task['process_rounds']):
        frameworks=FRAMEWORKS[round_index%4:]+FRAMEWORKS[:round_index%4]
        counts=protocol['counts'] if round_index%2==0 else list(reversed(protocol['counts']))
        for framework in frameworks:
            for count in counts:jobs.append(dict(round=round_index+1,framework=framework,count=count,warmup_cycles=task['warmup_cycles'],sample_cycles=task['sample_cycles']))
    return dict(schema_version=1,case_id=CASE,artifact_kind='execution-plan',status='not_run',pilot=pilot,jobs=jobs,
        planned_measured_requests=len(jobs)*task['sample_cycles']*len(OPERATIONS),
        planned_warmup_requests=len(jobs)*task['warmup_cycles']*len(OPERATIONS),
        native_execution_verified=False,ranking_allowed=False)


def header(protocol):
    g=protocol['grid']
    values=[g[k] for k in ('breakpoint','wide_columns','narrow_columns','padding','gap','cell_height','max_units')]
    return ('// Generated R4 domain contract; not a native UI measurement.\n#pragma once\n#include <array>\n'
        '#include <graphics-ui/research/runtime_components.hpp>\nnamespace component_fixture {\n'
        'inline constexpr graphics_ui::research::ComponentGridSpec grid{'+','.join(map(str,values))+'};\n'
        'inline constexpr std::array<int,3> counts{'+','.join(map(str,protocol['counts']))+'};\n'
        f"inline constexpr int wide_width={g['wide_width']}, narrow_width={g['narrow_width']};\n"
        f"inline constexpr int warmup_cycles={protocol['pilot']['warmup_cycles']}, sample_cycles={protocol['pilot']['sample_cycles']};\n"
        f"inline constexpr double geometry_tolerance={protocol['geometry_tolerance_px']}, timeout_ms={protocol['request_timeout_ms']};\n"
        '}\n')


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    mode=parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--plan',action='store_true');mode.add_argument('--emit-header',action='store_true');mode.add_argument('--validate',type=Path)
    parser.add_argument('--pilot',action='store_true');parser.add_argument('--framework',choices=FRAMEWORKS);parser.add_argument('--count',type=int)
    parser.add_argument('--protocol',type=Path);parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args(argv);protocol=load_protocol(args.protocol)
    if args.validate:
        if args.framework is None or args.count is None:parser.error('--validate requires --framework and --count')
        data=json.loads(args.validate.read_text(encoding='utf-8'))
        samples=validate_trace(data,args.framework,args.count,args.pilot,protocol)
        result=dict(schema_version=1,artifact_kind='supplied-trace-contract-check',status='contract_passed',
            input_path=str(args.validate.resolve()),native_execution_verified=False,ranking_allowed=False,
            statistics=statistics_for(samples),limitation='Structural validation of supplied JSON does not verify a native process, screenshots or provenance.')
    elif args.plan:result=plan(protocol,args.pilot)
    else:result=header(protocol)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    if args.emit_header:
        if not args.output.exists() or args.output.read_text(encoding='utf-8')!=result:
            args.output.write_text(result,encoding='utf-8',newline='\n')
        return 0
    with args.output.open('x',encoding='utf-8',newline='\n') as stream:
        stream.write(result if isinstance(result,str) else json.dumps(result,ensure_ascii=False,indent=2)+'\n')
    return 0


if __name__=='__main__':raise SystemExit(main())
