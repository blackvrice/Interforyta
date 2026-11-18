"""Pure bounded layout reference, input generation and native profile validation."""
import argparse
import copy
import json
from pathlib import Path
import sys
import functools
import authoring_prototypes as base
from fixture_codegen import cpp_string
import run_experiment as runner

ROOT=base.ROOT
PROTOCOL=ROOT/'fixtures/pure-layout.json'
MODES=['full','cached'];SIZES=[8,32,128]
EVENTS='initial idle change_title hide show reverse narrow narrow_idle change_gap change_padding wide reject_gap append erase'.split()


def load_protocol():
    data=json.loads(PROTOCOL.read_text(encoding='utf-8'))
    expected=dict(schema_version=1,case_id='p2-pure-layout-v1',modes=MODES,sizes=SIZES,process_rounds=3,warmup_cycles=3,sample_cycles=10,check_warmup_cycles=0,check_sample_cycles=1,
                  wide_width=900,narrow_width=400,breakpoint=600,wide_columns=3,narrow_columns=1,glyph_width=8,line_height=18,root_padding=12,root_gap=10,card_padding=8,card_gap=6,
                  leaf_padding=4,row_gap=5,min_width=20,max_width=4096,long_title='Changed title 한글 repeated content to exercise wrapping and independent width invalidation',events=EVENTS,
                  order='reverse-size-mode-pairs-each-round',cache_key='immutable-node-id-version-and-available-width',remainder='earlier-visible-slots-first',hidden='exclude-subtree-from-measure-and-place',
                  placement='full-visible-tree-for-both-modes',affinity='one-lowest-allowed-windows-process-cpu',memory_bytes=None,gpu_verified=False,ranking_allowed=False,architecture_selected=False)
    base.require(base.same_typed(data,expected),'Pure layout protocol differs');return data


def card(index):
    p=load_protocol();name='item-'+str(index)
    def node(identity,kind,text='',children=(),padding=4,gap=0,wrap=True):
        return dict(id=identity,version=0,kind=kind,text=text,visible=True,padding=padding,gap=gap,min_width=p['min_width'],max_width=p['max_width'],wrap=wrap,children=list(children))
    return node(name,'column',padding=p['card_padding'],gap=p['card_gap'],children=[node(name+'.title','leaf','Card '+str(index)+' 한글'),
        node(name+'.row','row',padding=0,gap=p['row_gap'],children=[node(name+'.value','leaf','Value '+str(index)),node(name+'.button','leaf','Open',wrap=False)])])


def initial_tree(size):
    base.require(type(size) is int and size in SIZES,'Unregistered pure layout size');p=load_protocol()
    return dict(id='root',version=0,kind='grid',text='',visible=True,padding=p['root_padding'],gap=p['root_gap'],min_width=p['min_width'],max_width=p['max_width'],wrap=False,
                children=[card(i) for i in range(size)])


def validate_tree(root):
    ids=set();count=0
    def visit(node,depth):
        nonlocal count
        fields={'id','version','kind','text','visible','padding','gap','min_width','max_width','wrap','children'}
        base.require(type(node) is dict and set(node)==fields and depth<=8,'Invalid pure layout node/fields/depth')
        base.require(type(node['id']) is str and bool(node['id']) and len(node['id'].encode('utf-8'))<=64 and node['id'] not in ids,'Invalid pure layout ID')
        ids.add(node['id']);count+=1;base.require(count<=1024,'Pure layout node limit exceeded')
        base.require(node['kind'] in ('leaf','row','column','grid') and type(node['text']) is str and len(node['text'].encode('utf-8'))<=4096,'Invalid pure layout kind/text')
        base.require(type(node['version']) is int and 0<=node['version']<=2**63-1,'Invalid pure layout version')
        for key in ('visible','wrap'):base.require(type(node[key]) is bool,'Invalid pure layout flag')
        for key in ('padding','gap'):base.require(type(node[key]) is int and 0<=node[key]<=64,'Invalid pure layout spacing')
        base.require(type(node['min_width']) is int and type(node['max_width']) is int and 1<=node['min_width']<=node['max_width']<=65536,'Invalid pure layout width constraints')
        base.require(type(node['children']) is list and (node['kind']!='leaf' or not node['children']),'Invalid pure layout children')
        for child in node['children']:visit(child,depth+1)
    visit(root,1)


def mutate(root,event,size):
    next_root=copy.deepcopy(root);p=load_protocol()
    def edit(node,target,fn):
        if node['id']==target:fn(node);node['version']+=1;return True
        for child in node['children']:
            if edit(child,target,fn):node['version']+=1;return True
        return False
    status='committed'
    if event=='change_title':base.require(edit(next_root,f'item-{size-1}.title',lambda n:n.update(text=p['long_title'])),'Missing layout title')
    elif event in ('hide','show'):base.require(edit(next_root,'item-2',lambda n:n.update(visible=event=='show')),'Missing hidden layout branch')
    elif event=='reverse':edit(next_root,'root',lambda n:n['children'].reverse())
    elif event=='change_gap':edit(next_root,'root',lambda n:n.update(gap=14))
    elif event=='change_padding':edit(next_root,'item-0',lambda n:n.update(padding=12))
    elif event=='reject_gap':
        edit(next_root,'root',lambda n:n.update(gap=-1))
        try:validate_tree(next_root)
        except ValueError:return root,'rejected-update'
        raise ValueError('Invalid layout mutation was accepted')
    elif event=='append':edit(next_root,'root',lambda n:n['children'].append(card('added')))
    elif event=='erase':edit(next_root,'root',lambda n:n.update(children=[c for c in n['children'] if c['id']!='item-added']))
    elif event not in ('initial','idle','narrow','narrow_idle','wide'):raise ValueError('Unknown pure layout event')
    validate_tree(next_root);return next_root,status


def measure(root,available,p=None):
    """Independent recursive reference: relative child slots, then full placement."""
    p=p or load_protocol();width=max(root['min_width'],min(available,root['max_width']));inner=max(1,width-2*root['padding'])
    if root['kind']=='leaf':
        lines=max(1,(len(root['text'])*p['glyph_width']+inner-1)//inner) if root['wrap'] else 1
        return dict(width=width,height=2*root['padding']+p['line_height']*lines,children=[])
    children=[c for c in root['children'] if c['visible']]
    if not children:return dict(width=width,height=2*root['padding'],children=[])
    columns=1 if root['kind']=='column' else len(children) if root['kind']=='row' else p['wide_columns'] if width>=p['breakpoint'] else p['narrow_columns']
    usable=max(columns,inner-root['gap']*(columns-1));base_width,remainder=divmod(usable,columns)
    measures=[measure(child,base_width+int(index%columns<remainder),p) for index,child in enumerate(children)]
    placed=[];y=root['padding']
    for start in range(0,len(children),columns):
        x=root['padding'];row=measures[start:start+columns]
        for offset,m in enumerate(row):
            index=start+offset;placed.append(dict(id=children[index]['id'],x=x,y=y,measure=m));x+=base_width+int(offset<remainder)+root['gap']
        y+=max(m['height'] for m in row)
        if start+columns<len(children):y+=root['gap']
    return dict(width=width,height=y+root['padding'],children=placed)


def place(root,m,x=0,y=0):
    boxes=[dict(id=root['id'],bounds=[x,y,m['width'],m['height']])]
    by_id={child['id']:child for child in root['children']}
    for child in m['children']:boxes.extend(place(by_id[child['id']],child['measure'],x+child['x'],y+child['y']))
    return boxes


def fingerprint(value):
    raw=json.dumps(value,ensure_ascii=False,separators=(',',':')).encode('utf-8');result=14695981039346656037
    for byte in raw:result=((result^byte)*1099511628211)&(2**64-1)
    return f'{result:016x}'


@functools.lru_cache(maxsize=3)
def _reference(size):
    root=initial_tree(size);width=load_protocol()['wide_width'];frames=[]
    for event in EVENTS:
        root,status=mutate(root,event,size)
        if event=='narrow':width=load_protocol()['narrow_width']
        elif event=='wide':width=load_protocol()['wide_width']
        m=measure(root,width);boxes=place(root,m)
        frames.append(dict(event=event,status=status,available_width=width,tree=copy.deepcopy(root),boxes=boxes,box_fnv1a64=fingerprint(boxes)))
    return frames


def reference(size):return copy.deepcopy(_reference(size))


@functools.lru_cache(maxsize=6)
def _expected_counts(size,mode):
    base.require(mode in MODES,'Unknown pure layout counter policy');cache=set();result=[];p=load_protocol()
    for frame in reference(size):
        root=frame['tree'];current=set()
        def all_nodes(n):
            current.add((n['id'],n['version']))
            for child in n['children']:all_nodes(child)
        all_nodes(root);old=len(cache);cache={key for key in cache if key[:2] in current}
        counts=dict(requests=0,measured=0,hits=0,pruned=old-len(cache),placed=len(frame['boxes']))
        def visit(n,available):
            counts['requests']+=1;key=(n['id'],n['version'],available)
            if mode=='cached' and key in cache:counts['hits']+=1;return
            counts['measured']+=1
            if n['kind']!='leaf':
                children=[c for c in n['children'] if c['visible']];width=max(n['min_width'],min(available,n['max_width']));inner=max(1,width-2*n['padding'])
                columns=1 if n['kind']=='column' else max(1,len(children)) if n['kind']=='row' else p['wide_columns'] if width>=p['breakpoint'] else p['narrow_columns']
                quotient,remainder=divmod(max(columns,inner-n['gap']*(columns-1)),columns)
                for i,child in enumerate(children):visit(child,quotient+int(i%columns<remainder))
            if mode=='cached':cache.add(key)
        visit(root,frame['available_width']);result.append(dict(counts=counts,cache_entries=len(cache)))
    return result


def expected_counts(size,mode):return copy.deepcopy(_expected_counts(size,mode))


def generate():
    p=load_protocol();lines=['// Domain inputs only. No expected boxes, measurements, cache hits or timings.','#pragma once','#include <string>','#include <vector>','namespace pure_layout_input {']
    for key in ('wide_width','narrow_width','breakpoint','wide_columns','narrow_columns','glyph_width','line_height','root_padding','root_gap','card_padding','card_gap','leaf_padding','row_gap','min_width','max_width','warmup_cycles','sample_cycles'):
        lines.append(f'inline constexpr int {key}={p[key]};')
    lines.extend(['inline const std::string long_title='+cpp_string(p['long_title'])+';',
                  'inline const std::vector<std::string> events={'+','.join(cpp_string(e) for e in EVENTS)+'};',
                  'inline const std::string protocol_sha256='+cpp_string(runner.sha256(PROTOCOL))+';','}'])
    return '\n'.join(lines)+'\n'


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--generate',action='store_true');parser.add_argument('--output',type=Path,required=True);args=parser.parse_args(argv)
    if args.generate:
        data=generate().encode('utf-8');args.output.parent.mkdir(parents=True,exist_ok=True)
        if not args.output.exists() or args.output.read_bytes()!=data:args.output.write_bytes(data)
        return 0
    with args.output.open('x',encoding='utf-8',newline='\n') as stream:json.dump(dict(status='reference-only',native_verified=False,frames={str(s):reference(s) for s in SIZES}),stream,ensure_ascii=False,indent=2);stream.write('\n')
    return 0


if __name__=='__main__':raise SystemExit(main())
