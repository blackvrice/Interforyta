import contextlib
import copy
import io
import math
from pathlib import Path
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT/'tools'))
import pure_layout as model
import verify_pure_layout as native


class PureLayoutTests(unittest.TestCase):
    def profile(self,mode='cached',size=8,probe='counts'):
        frames=model.reference(size);counts=model.expected_counts(size,mode)
        events=[dict(event=f['event'],status=f['status'],boxes=len(f['boxes']),box_fnv1a64=f['box_fnv1a64'],cache_entries=c['cache_entries'],counts=c['counts'] if probe=='counts' else None,
                     staging_ms=0.1,cache_prune_ms=0.01,measure_ms=0.02,place_ms=0.03) for f,c in zip(frames,counts,strict=True)]
        affinity=dict(supported=True,applied=True,mask='2',previous_mask='6') if sys.platform=='win32' else dict(supported=False,applied=False,mask='',previous_mask='')
        return dict(schema_version=1,case_id='p2-pure-layout-v1',protocol_sha256=native.runner.sha256(model.PROTOCOL),mode=mode,size=size,run_kind='check',instrumented=probe=='counts',affinity=affinity,
                    samples=[dict(cycle=0,warmup=False,construct_ms=0.1,teardown_ms=0.1,source_expired=True,final_cache_entries=0,events=events)],witness_frames=frames,expired_sources=1,final_cache_entries=0)

    def rejects(self,change,mode='cached',probe='counts'):
        data=self.profile(mode,probe=probe);change(data)
        with self.assertRaises((ValueError,KeyError,TypeError)):native.validate_profile(data,mode,8,probe,True)

    def test_independent_integer_reference_has_known_intrinsic_grid_and_remainder(self):
        f=model.reference(8)[0];self.assertEqual(f['boxes'][0],dict(id='root',bounds=[0,0,900,266]))
        cards={b['id']:b['bounds'] for b in f['boxes'] if b['id'] in ('item-0','item-1','item-2')}
        self.assertEqual(cards,{'item-0':[12,12,286,74],'item-1':[308,12,285,74],'item-2':[603,12,285,74]})

    def test_immutable_versions_propagate_only_edited_path_and_rejected_edit_rolls_back(self):
        frames=model.reference(8);before=frames[1]['tree'];after=frames[2]['tree']
        self.assertEqual(after['children'][0],before['children'][0]);self.assertEqual(after['version'],1)
        self.assertEqual(after['children'][-1]['version'],1);self.assertEqual(after['children'][-1]['children'][1],before['children'][-1]['children'][1])
        self.assertEqual(frames[10]['tree'],frames[11]['tree']);self.assertEqual(frames[11]['status'],'rejected-update')

    def test_hide_show_reverse_resize_and_append_erase_have_full_boxes(self):
        frames=model.reference(8);self.assertEqual([len(f['boxes']) for f in frames[:5]],[41,41,41,36,41])
        self.assertEqual(frames[5]['boxes'][1]['id'],'item-7');self.assertEqual(frames[6]['boxes'][1]['bounds'][2],376)
        self.assertEqual(len(frames[12]['boxes']),46);self.assertEqual(len(frames[13]['boxes']),41)

    def test_reference_cache_cannot_be_poisoned_by_caller(self):
        a=model.reference(8);a[0]['tree']['gap']=-1;self.assertEqual(model.reference(8)[0]['tree']['gap'],10)
        a=model.expected_counts(8,'cached');a[0]['counts']['hits']=999;self.assertEqual(model.expected_counts(8,'cached')[0]['counts']['hits'],0)

    def test_cache_counter_reference_separates_measurement_and_full_placement(self):
        full=model.expected_counts(8,'full');cached=model.expected_counts(8,'cached')
        self.assertEqual(full[1]['counts']['measured'],41);self.assertEqual(cached[1]['counts'],dict(requests=1,measured=0,hits=1,pruned=0,placed=41))
        self.assertEqual(cached[2]['counts']['measured'],3);self.assertEqual(cached[2]['counts']['placed'],41)

    def test_tree_limits_and_duplicate_ids_are_rejected(self):
        root=model.initial_tree(8);root['children'].append(copy.deepcopy(root['children'][0]))
        with self.assertRaises(ValueError):model.validate_tree(root)
        for key,value in [('min_width',False),('max_width',0),('gap',-1),('padding',65),('kind','flex-all-css')]:
            root=model.initial_tree(8);root[key]=value
            with self.assertRaises(ValueError):model.validate_tree(root)

    def test_all_counter_policies_and_timing_control_profiles_validate(self):
        for mode in model.MODES:
            for probe in ('counts','timing'):
                v=native.validate_profile(self.profile(mode,probe=probe),mode,8,probe,True);self.assertEqual(v['verified_frames'],14)
                self.assertNotIn('native_processes',v)

    def test_whole_source_tree_and_typed_boxes_must_match(self):
        self.rejects(lambda d:d['witness_frames'][2]['tree'].update(gap=12))
        self.rejects(lambda d:d['witness_frames'][0]['boxes'][0]['bounds'].__setitem__(2,899))
        self.rejects(lambda d:d['witness_frames'][0]['tree'].update(visible=1))

    def test_cache_stale_hit_remainder_and_record_fingerprint_cannot_be_forged(self):
        self.rejects(lambda d:d['samples'][0]['events'][2]['counts'].update(hits=999))
        self.rejects(lambda d:d['samples'][0]['events'][2].update(cache_entries=0))
        self.rejects(lambda d:d['samples'][0]['events'][0].update(box_fnv1a64='0'*16))

    def test_counter_free_and_instrumented_paths_are_not_interchangeable(self):
        self.rejects(lambda d:d.update(instrumented=False))
        self.rejects(lambda d:d['samples'][0]['events'][0].update(counts={}),probe='timing')
        self.rejects(lambda d:d['samples'][0]['events'][0]['counts'].update(requests=True))

    def test_nonfinite_negative_timings_and_wrong_affinity_rejected(self):
        for value in (-1,math.nan,math.inf,True):self.rejects(lambda d:d['samples'][0]['events'][0].update(measure_ms=value))
        if sys.platform=='win32':self.rejects(lambda d:d['affinity'].update(mask='4'))
        self.rejects(lambda d:d['affinity'].update(applied=False if sys.platform=='win32' else True))

    def test_lifetimes_and_existing_outputs_protected(self):
        self.rejects(lambda d:d.update(final_cache_entries=1));self.rejects(lambda d:d['samples'][0].update(source_expired=False))
        with tempfile.TemporaryDirectory() as directory:
            marker=Path(directory)/'keep';marker.write_bytes(b'keep')
            with contextlib.redirect_stderr(io.StringIO()):self.assertEqual(native.main(['--build','missing','--output',directory,'--check']),1)
            self.assertEqual(marker.read_bytes(),b'keep');self.assertFalse((Path(directory)/'summary.json').exists())

    def test_pilot_requires_gate_before_any_native_process(self):
        with tempfile.TemporaryDirectory() as folder:
            output=Path(folder)/'pilot'
            with contextlib.redirect_stdout(io.StringIO()):self.assertEqual(native.main(['--build','missing','--output',str(output)]),1)
            self.assertFalse(any(output.glob('r*')))

    def test_statistics_weight_independent_processes_and_exclude_warmup(self):
        jobs=[];profiles=[]
        for round_index in range(1,4):
            for size in model.SIZES:
                for mode in model.MODES:
                    jobs.append(dict(round=round_index,size=size,mode=mode));samples=[]
                    for cycle in range([0,2,3,8][round_index]):
                        value=999 if cycle==0 else round_index
                        samples.append(dict(cycle=cycle,warmup=cycle==0,events=[dict(event=e,**{k:value for k in native.TIMINGS}) for e in model.EVENTS]))
                    profiles.append(dict(samples=samples))
        rows,process,groups=native.aggregate(jobs,profiles)
        self.assertTrue(all(r['cycle']>0 for r in rows));self.assertEqual(len(process),18*14)
        group=next(g for g in groups if g['size']==8 and g['mode']=='full' and g['event']=='idle')
        self.assertEqual(group['metrics']['measure_ms'],dict(round_values=[1,2,3],min=1,median=2,max=3,iqr=1.0))
        self.assertEqual(group['metrics']['layout_ms']['median'],6)


if __name__=='__main__':unittest.main()
