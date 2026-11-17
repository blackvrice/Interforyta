"""Prespecified nested-state semantics, independent oracle and domain-only C++ inputs.

No native candidate implementation or native nested-state recording is provided here.
"""
import argparse
import copy
import json
from pathlib import Path
import sys

import authoring_prototypes as base
from fixture_codegen import cpp_string
import run_experiment as runner

ROOT=base.ROOT
PROTOCOL=ROOT/'fixtures/authoring-nested-state.json'
MODES=['builder','ast-copy','ast-shared','aot-copy','aot-shared','hybrid']
TYPES=['Panel','Group','Counter','CounterAlt']
SLOTS=['main','peer','moved']
LIMIT=2**63-1
EVENTS='initial capture_base increment_left reverse_roots reverse_children change_props reset_value bad_payload hide_retained hidden_send show_retained atomic_presence_cycle renderless_presence_cycle capture_fresh failed_batch missing_path insert_nested capture_nested reparent_nested capture_reparented replace_type capture_retyped remount_parent check_parent_remount structured_keys remove_collision_one hidden_child_edit show_hidden_child reject_self_move vacant_owner counter_boundary restore_counter capture_move move_owner moved_owner_events destroy_owner destroyed_owner_events recreate_owner final_unmount final_destroy'.split()


def require(value,message):base.require(value,message)
def equal(value,expected,message):require(base.same_typed(value,expected),message)
def text(value,limit,empty=False):
    require(type(value) is str and (empty or bool(value)) and len(value.encode('utf-8'))<=limit and all(ord(c)>=32 and ord(c)!=127 for c in value),'Invalid nested UTF-8 text')
def integer(value):require(type(value) is int and 0<=value<=LIMIT,'Invalid nested integer')
def path_key(path):return tuple((p['type'],p['key']) for p in path)
def path_data(path):return [dict(type=t,key=k) for t,k in path]
def prefix(path,parent):return path[:len(parent)]==parent
def node_id(path):return 'nested.'+'.'.join(t.encode('utf-8').hex()+':'+k.encode('utf-8').hex() for t,k in path)


def validate_path(path,empty=False):
    require(type(path) is list and (empty or bool(path)) and len(path)<=6,'Invalid nested path')
    for segment in path:
        require(type(segment) is dict and set(segment)=={'type','key'} and segment['type'] in TYPES,'Invalid nested path segment');text(segment['key'],32)


def validate_tree(tree):
    require(type(tree) is list,'Invalid nested forest');count=0
    def visit(nodes,depth):
        nonlocal count
        require(type(nodes) is list and depth<=6,'Invalid nested depth');keys=set()
        for node in nodes:
            require(type(node) is dict and set(node)=={'type','key','title','initial','present','visible','children'} and node['type'] in TYPES,'Invalid nested node')
            text(node['key'],32);text(node['title'],128,True);integer(node['initial'])
            require(type(node['present']) is bool and type(node['visible']) is bool and node['key'] not in keys,'Invalid nested sibling key/flags')
            keys.add(node['key']);count+=1;require(count<=64,'Nested node limit exceeded')
            if node['children']:visit(node['children'],depth+1)
            else:require(type(node['children']) is list,'Invalid nested children')
    visit(tree,1)


def validate_update(update):
    require(type(update) is dict and 'op' in update,'Invalid nested update');op=update['op']
    fields={'op'}|({'parent'} if op=='reverse' else {'parent','node','index'} if op=='insert' else {'path','parent','index'} if op=='move' else
                   {'path','value'} if op in ('set_title','set_initial','set_present','set_visible','set_type') else {'path'} if op in ('erase','reset_value','remount') else set())
    require(op in ('reverse','insert','move','set_title','set_initial','set_present','set_visible','set_type','erase','reset_value','remount') and set(update)==fields,'Invalid nested update fields')
    if 'path' in update:validate_path(update['path'])
    if 'parent' in update:validate_path(update['parent'],True)
    if 'index' in update:require(type(update['index']) is int and 0<=update['index']<=64,'Invalid nested insertion index')
    if op=='insert':validate_tree([update['node']])
    if op=='set_title':text(update['value'],128,True)
    if op=='set_initial':integer(update['value'])
    if op in ('set_present','set_visible'):require(type(update['value']) is bool,'Invalid nested bool update')
    if op=='set_type':require(update['value'] in TYPES,'Invalid nested component type')


def validate_action(action):
    require(type(action) is dict and 'op' in action,'Invalid nested action');op=action['op']
    fields={'op'}|({'owner'} if op in ('create','destroy') else {'owner','to'} if op=='move_owner' else {'owner','updates'} if op=='transaction' else
                   {'owner','path','lease'} if op=='capture' else {'owner','path','payload'} if op=='send' else {'lease','payload'} if op=='send_saved' else set())
    require(op in ('create','destroy','move_owner','transaction','capture','send','send_saved') and set(action)==fields,'Invalid nested action fields')
    for key in ('owner','to'):
        if key in action:require(action[key] in SLOTS,'Invalid nested owner slot')
    if 'path' in action:validate_path(action['path'])
    if 'lease' in action:text(action['lease'],64)
    if op=='transaction':
        require(type(action['updates']) is list and 0<len(action['updates'])<=16,'Invalid nested transaction')
        for update in action['updates']:validate_update(update)
    if 'payload' in action:
        payload=action['payload'];require(type(payload) is dict and payload.get('kind') in ('none','bool'),'Invalid nested payload tag')
        equal(set(payload),{'kind'} if payload['kind']=='none' else {'kind','value'},'Invalid nested payload fields')
        if payload['kind']=='bool':require(type(payload['value']) is bool,'Invalid nested bool payload')


def load_protocol():
    spec=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    header=dict(schema_version=1,case_id='p2-nested-state-lifecycle-v1',stage='protocol-and-reference-oracle',native_nested_status='not-implemented',modes=MODES,size=[1440,900],slots=SLOTS,types=TYPES,
                identity='owner-token-and-structured-type-key-path',lease='weak-owner-instance-generation-resolve-current-native-binding',binding_refresh='instance-check-then-current-binding-prepare-without-record',visibility='retain-state-reject-input',
                presence='discard-at-successful-transaction',reconcile='final-blueprint-once-per-transaction',mount_order='new-preorder',unmount_order='old-postorder',
                initializer='mount-only-prop-change-retains-value',reset_value='retain-generation-use-current-initial',remount='discard-and-reinitialize-subtree',reparent='fresh-subtree-at-new-path',
                owner_move='preserve-token-and-state',owner_recreate='fresh-token-even-if-generation-repeats',key_encoding='utf8-byte-exact-hex-type-colon-key-dot-segments',
                max_depth=6,max_nodes=64,max_key_bytes=32,max_title_bytes=128,counter_limit=LIMIT,memory_bytes=None,timing_ms=None,gpu_verified=False,ranking_allowed=False,architecture_selected=False)
    require(type(spec) is dict and set(spec)==set(header)|{'initial_tree','events'},'Nested protocol fields differ')
    for key,value in header.items():equal(spec[key],value,'Nested protocol '+key+' differs')
    validate_tree(spec['initial_tree']);events=spec['events'];require(type(events) is list and len(events)==40,'Nested checkpoint count differs')
    equal([event['event'] for event in events],EVENTS,'Nested event order differs')
    for event in events:
        require(set(event)=={'event','actions'} and type(event['actions']) is list and 0<len(event['actions'])<=16,'Nested event fields differ')
        for action in event['actions']:validate_action(action)
    return spec


def traversal(tree):
    preorder=[];postorder=[]
    def visit(nodes,parent,visible):
        for node in nodes:
            if not node['present']:continue
            path=(*parent,(node['type'],node['key']));shown=visible and node['visible'];preorder.append((path,node,shown))
            visit(node['children'],path,shown);postorder.append(path)
    visit(tree,(),True);return preorder,postorder


class Reference:
    def __init__(self,spec=None):
        self.spec=copy.deepcopy(spec or load_protocol());self.owners=[];self.leases={};self.slots={s:dict(status='vacant',token=None) for s in SLOTS}

    def owner(self,slot):
        value=self.slots[slot]
        if value['status']!='active':return None
        return next(o for o in self.owners if o['token']==value['token'] and o['alive'])

    @staticmethod
    def reconcile(owner,force=()):
        active,postorder=traversal(owner['tree']);paths={p for p,n,v in active};old=owner['cells'];removed={p for p in old if p not in paths or any(prefix(p,f) for f in force)};journal=[]
        for path in owner['postorder']:
            if path in removed:
                journal.append(dict(kind='unmount',path=path_data(path),generation=old[path]['generation']));owner['released']+=1
        cells={}
        for path,node,visible in active:
            if path in old and path not in removed:cell=copy.deepcopy(old[path])
            else:
                if owner['created']==LIMIT:raise OverflowError('Nested generation overflow')
                owner['created']+=1;cell=dict(count=node['initial'],generation=owner['created'])
                journal.append(dict(kind='mount',path=path_data(path),generation=cell['generation'],initial=node['initial']))
            cell['visible']=visible;cells[path]=cell
        owner['cells']=cells;owner['postorder']=postorder
        require(owner['created']-owner['released']==len(cells),'Nested logical balance differs');return journal

    @staticmethod
    def locate(tree,path):
        nodes=tree;parent=None
        for segment in path:
            found=next((node for node in nodes if (node['type'],node['key'])==segment),None)
            if found is None:raise ValueError('Missing nested blueprint path')
            parent=nodes;node=found;nodes=node['children']
        return (node,parent) if path else (None,tree)

    def transaction(self,owner,updates):
        staged=copy.deepcopy(owner);force=[]
        for update in updates:
            validate_update(update);op=update['op'];path=path_key(update.get('path',[]));parent=path_key(update.get('parent',[]))
            if op in ('insert','reverse'):
                parent_node,roots=self.locate(staged['tree'],parent);children=parent_node['children'] if parent else roots
                if op=='reverse':children.reverse()
                else:
                    require(update['index']<=len(children),'Nested insertion index out of range');children.insert(update['index'],copy.deepcopy(update['node']))
                continue
            node,siblings=self.locate(staged['tree'],path)
            if op=='move':
                require(not prefix(parent,path),'Nested move into itself')
                siblings.remove(node);parent_node,roots=self.locate(staged['tree'],parent);children=parent_node['children'] if parent else roots
                require(update['index']<=len(children),'Nested move index out of range');children.insert(update['index'],node)
            elif op=='erase':siblings.remove(node)
            elif op.startswith('set_'):node[{'set_title':'title','set_initial':'initial','set_visible':'visible','set_present':'present','set_type':'type'}[op]]=update['value']
            elif op=='reset_value':
                require(path in staged['cells'],'Missing mounted nested reset');staged['cells'][path]['count']=node['initial']
            elif op=='remount':require(path in staged['cells'],'Missing mounted nested remount');force.append(path)
        validate_tree(staged['tree']);journal=self.reconcile(staged,force)
        if staged['revision']==LIMIT:raise OverflowError('Nested revision overflow')
        staged['revision']+=1;owner.clear();owner.update(staged);return journal

    def dispatch(self,lease,payload):
        if lease is None:return 'rejected-stale'
        owner=next((o for o in self.owners if o['token']==lease['token'] and o['alive']),None)
        if owner is None:return 'rejected-owner'
        cell=owner['cells'].get(lease['path'])
        if cell is None or cell['generation']!=lease['generation']:return 'rejected-stale'
        if not cell['visible']:return 'rejected-hidden'
        if payload['kind']!='none':return 'rejected-type'
        if cell['count']==LIMIT or owner['revision']==LIMIT:return 'rejected-overflow'
        cell['count']+=1;owner['revision']+=1;return 'sent'

    def perform(self,action):
        validate_action(action);op=action['op'];journal=[];status='committed';owner=self.owner(action['owner']) if 'owner' in action else None
        if op=='create':
            if owner is not None:status='rejected-owner'
            else:
                owner=dict(token=len(self.owners)+1,slot=action['owner'],alive=True,revision=0,tree=copy.deepcopy(self.spec['initial_tree']),cells={},postorder=[],created=0,released=0)
                journal=self.reconcile(owner);self.owners.append(owner);self.slots[action['owner']]=dict(status='active',token=owner['token'])
        elif op=='send_saved':status=self.dispatch(self.leases.get(action['lease']),action['payload'])
        elif owner is None:status='rejected-owner'
        elif op=='transaction':
            try:journal=self.transaction(owner,action['updates'])
            except OverflowError:status='rejected-overflow'
            except ValueError:status='rejected-update'
        elif op in ('send','capture'):
            path=path_key(action['path']);cell=owner['cells'].get(path);lease=None if cell is None else dict(token=owner['token'],path=path,generation=cell['generation'])
            if op=='send':status=self.dispatch(lease,action['payload'])
            elif cell is None:status='rejected-stale'
            elif not cell['visible']:status='rejected-hidden'
            else:self.leases[action['lease']]=lease;status='saved'
        elif op=='move_owner':
            if self.slots[action['to']]['status']=='active':status='rejected-owner'
            else:
                self.slots[action['owner']]=dict(status='moved-from',token=owner['token']);self.slots[action['to']]=dict(status='active',token=owner['token']);owner['slot']=action['to']
        elif op=='destroy':
            owner['tree']=[];journal=self.reconcile(owner);owner['alive']=False;self.slots[action['owner']]=dict(status='destroyed',token=owner['token'])
        return dict(op=op,status=status,journal=journal)

    def snapshot(self,sequence,event):
        owners=[];frames=[];tokens=json.loads((ROOT/'fixtures/tokens.json').read_text(encoding='utf-8'))
        for owner in self.owners:
            active,_=traversal(owner['tree']);cells=[dict(path=path_data(p),**owner['cells'][p]) for p,n,v in active]
            owners.append(dict(token=owner['token'],slot=owner['slot'],alive=owner['alive'],revision=owner['revision'],tree=copy.deepcopy(owner['tree']),cells=cells,created=owner['created'],released=owner['released'],live=len(cells)))
            if owner['alive']:
                nodes=[base.node('nested.root','canvas',[0,0,1440,900]),base.node('nested.owner','label',[24,20,1000,32],'Owner: '+owner['slot'])];index=0
                for path,node,visible in active:
                    if not visible:continue
                    cell=owner['cells'][path];x=24+(len(path)-1)*48;y=80+index*64;name=node_id(path)
                    nodes.extend([base.node(name+'.counter','metric',[x,y,400,40],node['title']+': '+str(cell['count']),cell['count']),base.node(name+'.increment','button',[x+416,y,140,32],'Increment')]);index+=1
                frames.append(dict(token=owner['token'],slot=owner['slot'],frame=base.frame('nested_state',sequence,event,1440,900,True,nodes,tokens)))
        return dict(owners=owners,slots=[dict(slot=s,**self.slots[s]) for s in SLOTS],frames=frames)


def reference_trace():
    reference=Reference();steps=[]
    for sequence,event in enumerate(reference.spec['events']):
        results=[reference.perform(action) for action in event['actions']]
        steps.append(dict(event=event['event'],results=results,**reference.snapshot(sequence,event['event'])))
    return steps


def expected_record(mode):
    require(mode in MODES,'Nested mode differs')
    return dict(schema_version=1,case_id=load_protocol()['case_id'],protocol_sha256=runner.sha256(PROTOCOL),mode=mode,origin='reference-oracle',native_verified=False,steps=reference_trace())


def validate_reference_record(record,mode):equal(record,expected_record(mode),'Nested reference state/lifetime/frame differs')


def generate():
    spec=load_protocol()
    def node(n):return '{'+','.join([cpp_string(n['type']),cpp_string(n['key']),cpp_string(n['title']),str(n['initial']),str(n['present']).lower(),str(n['visible']).lower(),'{'+','.join(node(c) for c in n['children'])+'}'])+'}'
    def path(p):return '{'+','.join('{'+cpp_string(s['type'])+','+cpp_string(s['key'])+'}' for s in p)+'}'
    def update(u):
        v=u.get('value');return '{'+','.join([cpp_string(u['op']),path(u.get('path',[])),path(u.get('parent',[])),node(u['node']) if 'node' in u else 'Node{}',
            cpp_string(v if type(v) is str else ''),str(v if type(v) is int else 0),str(v if type(v) is bool else False).lower(),str(u.get('index',0))])+'}'
    def action(a):return '{'+','.join([cpp_string(a['op']),cpp_string(a.get('owner','')),cpp_string(a.get('to','')),cpp_string(a.get('lease','')),
        cpp_string(a.get('payload',{}).get('kind','')),str(a.get('payload',{}).get('value',False)).lower(),path(a.get('path',[])),'{'+','.join(update(u) for u in a.get('updates',[]))+'}'])+'}'
    lines=['// Domain trees/actions only. No expected cell values, generations, results or Frames.','#pragma once','#include <cstdint>','#include <string>','#include <vector>',
           'namespace nested_input {','struct Segment {std::string type,key;}; using Path=std::vector<Segment>;',
           'struct Node {std::string type,key,title; std::int64_t initial{}; bool present=true,visible=true; std::vector<Node> children;};',
           'struct Update {std::string op; Path path,parent; Node node; std::string text; std::int64_t number{}; bool flag{}; int index{};};',
           'struct Action {std::string op,owner,to,lease,payload; bool boolean{}; Path path; std::vector<Update> updates;};',
           'struct Event {std::string event; std::vector<Action> actions;};','inline std::vector<Node> initial_tree(){return {'+','.join(node(n) for n in spec['initial_tree'])+'};}',
           'inline std::vector<Event> events(){return {']
    lines.extend('{'+cpp_string(e['event'])+',{'+','.join(action(a) for a in e['actions'])+'}},' for e in spec['events'])
    lines.extend(['};}','inline const std::string protocol_sha256='+cpp_string(runner.sha256(PROTOCOL))+';','}']);return '\n'.join(lines)+'\n'


def validate_protocol():
    spec=load_protocol();trace=reference_trace();frames=sum(len(s['frames']) for s in trace);final=trace[-1]['owners']
    require(all(not o['alive'] and o['live']==0 and o['created']==o['released'] for o in final),'Nested reference final balance differs')
    return dict(schema_version=1,artifact_kind='nested-state-protocol-validation',status='passed',protocol_sha256=runner.sha256(PROTOCOL),origin='reference-oracle',
                checkpoints=len(trace),actions=sum(len(e['actions']) for e in spec['events']),reference_frames=frames,planned_modes=MODES,planned_recording_processes=6,planned_frame_witnesses=6*frames,
                native_nested_processes=0,native_verified=False,native_nested_status='not-implemented',reference_trace=trace,
                memory_bytes=None,timing_ms=None,gpu_verified=False,ranking_allowed=False,architecture_selected=False)


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--output',type=Path,required=True);parser.add_argument('--generate',action='store_true');args=parser.parse_args(argv)
    try:
        if args.generate:
            content=generate();args.output.parent.mkdir(parents=True,exist_ok=True)
            if not args.output.exists() or args.output.read_bytes()!=content.encode('utf-8'):args.output.write_bytes(content.encode('utf-8'))
            return 0
        with args.output.open('x',encoding='utf-8',newline='\n') as stream:json.dump(validate_protocol(),stream,ensure_ascii=False,indent=2);stream.write('\n')
    except (OSError,ValueError,KeyError,TypeError) as error:print(f'Nested protocol failed: {error}',file=sys.stderr);return 1
    print(json.dumps(dict(status='passed',origin='reference-oracle',native_verified=False)));return 0


if __name__=='__main__':raise SystemExit(main())
