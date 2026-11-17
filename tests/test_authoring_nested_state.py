import contextlib
import copy
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import authoring_nested_state as nested

def path(*segments):return [dict(type=t,key=k) for t,k in segments]
L=path(('Panel','left'));LG=L+path(('Group','bucket'));LA=LG+path(('Counter','alpha'));ALT=LG+path(('CounterAlt','alpha'))
R=path(('Panel','right'));RG=R+path(('Group','bucket'));OLD=LG+path(('Group','extra'),('Counter','alpha'));NEW=RG+path(('Group','extra'),('Counter','alpha'))
def owner(step,token=1):return next(o for o in step['owners'] if o['token']==token)
def cell(step,p,token=1):return next(c for c in owner(step,token)['cells'] if c['path']==p)


class NestedStateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.trace=nested.reference_trace();cls.steps={s['event']:s for s in cls.trace}

    def test_protocol_is_reference_only_with_40_checkpoints_and_six_planned_modes(self):
        data=nested.validate_protocol();self.assertEqual((data['checkpoints'],data['actions'],data['reference_frames'],data['planned_frame_witnesses']),(40,76,76,456))
        self.assertEqual(data['native_nested_processes'],0);self.assertIs(data['native_verified'],False);self.assertEqual(len(data['planned_modes']),6)
        final=self.trace[-1]['owners'];self.assertEqual(sum(o['created'] for o in final),47);self.assertTrue(all(o['created']==o['released'] and o['live']==0 and not o['alive'] for o in final))

    def test_structured_paths_are_injective_for_delimiters_unicode_and_sibling_keys(self):
        a=(('Panel','a/b'),('Counter','c'));b=(('Panel','a'),('Counter','b/c'))
        self.assertEqual('/'.join(k for t,k in a),'/'.join(k for t,k in b));self.assertNotEqual(nested.node_id(a),nested.node_id(b))
        self.assertIn('ed',nested.node_id((('Counter','한:글/키'),)))
        tree=copy.deepcopy(nested.load_protocol()['initial_tree']);tree[0]['children'].append(dict(type='CounterAlt',key='bucket',title='Duplicate key',initial=0,present=True,visible=True,children=[]))
        with self.assertRaises(ValueError):nested.validate_tree(tree)

    def test_reorder_and_initializer_prop_change_preserve_value_and_generation(self):
        for name in ('increment_left','reverse_roots','reverse_children','change_props'):
            value=cell(self.steps[name],LA);self.assertEqual((value['count'],value['generation']),(2,3));self.assertEqual(owner(self.steps[name])['created'],8)
        self.assertEqual(cell(self.steps['change_props'],LA,2)['count'],1)

    def test_reset_value_retains_generation_and_bad_payload_has_no_side_effect(self):
        a=self.steps['reset_value'];b=self.steps['bad_payload'];self.assertEqual((cell(a,LA)['count'],cell(a,LA)['generation']),(101,3))
        self.assertEqual(owner(a),owner(b));self.assertEqual(b['results'][0]['status'],'rejected-type')

    def test_visibility_retains_hidden_instances_and_binding_resumes_on_show(self):
        hidden=self.steps['hidden_send'];self.assertEqual(owner(hidden)['live'],8);self.assertEqual(owner(hidden)['released'],0)
        self.assertFalse(cell(hidden,LA)['visible']);self.assertEqual(hidden['results'][0]['status'],'rejected-hidden')
        frame=next(f['frame'] for f in hidden['frames'] if f['token']==1);self.assertEqual(len(frame['nodes']),10)
        shown=cell(self.steps['show_retained'],LA);self.assertEqual((shown['count'],shown['generation']),(102,3))

    def test_atomic_presence_cycle_differs_from_two_commits_without_intermediate_frame(self):
        atomic=self.steps['atomic_presence_cycle'];separate=self.steps['renderless_presence_cycle']
        self.assertEqual((cell(atomic,LA)['count'],cell(atomic,LA)['generation']),(103,3));self.assertEqual(atomic['results'][0]['journal'],[])
        self.assertEqual((cell(separate,LA)['count'],cell(separate,LA)['generation']),(100,12));self.assertEqual(separate['results'][-1]['status'],'rejected-stale')
        self.assertEqual([len(r['journal']) for r in separate['results']],[4,4,0])

    def test_failed_transaction_preserves_props_cells_counters_revision_and_lease(self):
        reference=nested.Reference();events=reference.spec['events']
        for event in events:
            if event['event']=='failed_batch':break
            for action in event['actions']:reference.perform(action)
        before=copy.deepcopy(reference.owners);event=next(e for e in events if e['event']=='failed_batch')
        result=reference.perform(event['actions'][0]);self.assertEqual(result['status'],'rejected-update');self.assertEqual(result['journal'],[]);self.assertEqual(reference.owners,before)
        self.assertEqual(reference.perform(event['actions'][1])['status'],'sent')

    def test_reparent_reinitializes_entire_subtree_and_invalidates_old_path_lease(self):
        before=self.steps['capture_nested'];after=self.steps['reparent_nested'];self.assertEqual(cell(before,OLD)['count'],8)
        self.assertEqual(cell(after,NEW)['count'],7);self.assertNotEqual(cell(before,OLD)['generation'],cell(after,NEW)['generation'])
        self.assertEqual(after['results'][-1]['status'],'rejected-stale');self.assertEqual(owner(after)['created']-owner(before)['created'],2)

    def test_type_change_and_parent_remount_recreate_only_affected_descendants_postorder(self):
        before=self.steps['capture_retyped'];after=self.steps['remount_parent'];self.assertEqual(cell(before,ALT),cell(after,ALT))
        journal=after['results'][0]['journal'];unmounts=[j['path'] for j in journal if j['kind']=='unmount'];self.assertEqual(len(unmounts),6)
        self.assertEqual(unmounts[-1],R);self.assertEqual(unmounts[-2],RG)
        self.assertEqual([r['status'] for r in self.steps['check_parent_remount']['results']],['rejected-stale','rejected-stale','sent'])

    def test_hidden_child_initialization_and_delimiter_collision_branches_stay_independent(self):
        hidden=self.steps['hidden_child_edit'];gamma=LG+path(('Counter','gamma'));self.assertEqual(cell(hidden,gamma)['count'],9);self.assertFalse(cell(hidden,gamma)['visible'])
        self.assertEqual(hidden['results'][-1]['status'],'rejected-hidden');self.assertEqual(cell(self.steps['show_hidden_child'],gamma)['count'],10)
        a=path(('Panel','a/b'),('Counter','c'));b=path(('Panel','a'),('Counter','b/c'))
        self.assertEqual((cell(self.steps['structured_keys'],a)['count'],cell(self.steps['structured_keys'],b)['count']),(12,13))
        self.assertEqual(cell(self.steps['remove_collision_one'],b)['count'],14)

    def test_owner_move_destroy_recreate_cannot_revive_old_token_even_if_generation_matches(self):
        moved=self.steps['moved_owner_events'];self.assertEqual(owner(moved)['slot'],'moved');self.assertEqual(moved['results'][1]['status'],'rejected-owner')
        recreated=self.steps['recreate_owner'];self.assertEqual(cell(recreated,LA,3)['generation'],cell(self.steps['initial'],LA)['generation'])
        self.assertEqual(recreated['results'][1]['status'],'rejected-owner');self.assertEqual(cell(recreated,LA,3)['count'],2)
        self.assertTrue(all(r['status']=='rejected-owner' for r in self.steps['destroyed_owner_events']['results']))

    def test_counter_and_generation_overflow_are_rejected_atomically_without_huge_allocations(self):
        boundary=self.steps['counter_boundary'];self.assertEqual(cell(boundary,NEW)['count'],nested.LIMIT);self.assertEqual(boundary['results'][-1]['status'],'rejected-overflow')
        reference=nested.Reference();reference.perform(dict(op='create',owner='main'));active=reference.owner('main');active['created']=nested.LIMIT;active['released']=nested.LIMIT-len(active['cells'])
        before=copy.deepcopy(reference.owners);node=dict(type='Counter',key='fresh',title='Fresh',initial=0,present=True,visible=True,children=[])
        result=reference.perform(dict(op='transaction',owner='main',updates=[dict(op='insert',parent=[],index=2,node=node)]))
        self.assertEqual(result['status'],'rejected-overflow');self.assertEqual(reference.owners,before)

    def test_protocol_types_limits_and_forged_reference_native_state_or_frame_are_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            for kind in ('bool','reorder','native','depth'):
                spec=nested.load_protocol()
                if kind=='bool':spec['initial_tree'][0]['initial']=True
                elif kind=='reorder':spec['events'].reverse()
                elif kind=='native':spec['native_nested_status']='implemented'
                else:
                    node=spec['initial_tree'][0]
                    for i in range(7):node['children']=[copy.deepcopy(spec['initial_tree'][1])];node=node['children'][0]
                file=Path(directory)/'protocol.json';file.write_text(json.dumps(spec),encoding='utf-8')
                with mock.patch.object(nested,'PROTOCOL',file),self.subTest(kind=kind),self.assertRaises(ValueError):nested.load_protocol()
        for kind in ('native','generation','frame'):
            record=nested.expected_record('builder')
            if kind=='native':record['native_verified']=True
            elif kind=='generation':record['steps'][0]['owners'][0]['cells'][0]['generation']=True
            else:record['steps'][0]['frames'][0]['frame']['paint'].reverse()
            with self.subTest(kind=kind),self.assertRaises(ValueError):nested.validate_reference_record(record,'builder')

    def test_domain_only_generation_and_immutable_reference_output(self):
        header=nested.generate();self.assertIn('namespace nested_input',header);self.assertIn(str(nested.LIMIT),header)
        self.assertNotIn('struct Cell',header);self.assertNotIn('created',header);self.assertNotIn('rejected-owner',header);self.assertNotIn('nested.root',header)
        with tempfile.TemporaryDirectory() as directory,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            file=Path(directory)/'inputs.hpp';args=['--generate','--output',str(file)]
            self.assertEqual(nested.main(args),0);before=file.stat().st_mtime_ns;self.assertEqual(nested.main(args),0);self.assertEqual(file.stat().st_mtime_ns,before)
            output=Path(directory)/'validation.json';self.assertEqual(nested.main(['--output',str(output)]),0);before=output.read_bytes()
            self.assertEqual(nested.main(['--output',str(output)]),1);self.assertEqual(output.read_bytes(),before)


if __name__=='__main__':unittest.main()
