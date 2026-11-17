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
import hybrid_row_memory as memory


def allocate(identity,size,kind='scalar',alignment=None):return dict(event='allocate',id=identity,bytes=size,kind=kind,alignment=alignment)
def free(identity,kind='scalar',hint=None):return dict(event='free',id=identity,kind=kind,supplied_size=hint)
def records(*events):return [dict(operation=f'phase-{i}',events=list(items)) for i,items in enumerate(events)]
def replay(rows):return memory.replay(rows,[r['operation'] for r in rows])


class RowMemoryTests(unittest.TestCase):
    def test_protocol_remains_unmeasured_and_canaries_are_explicitly_synthetic(self):
        data=memory.validate_protocol()
        self.assertEqual(data['native_probe_status'],'not-implemented');self.assertIs(data['actual_memory_observed'],False)
        for field in ('measured_memory_bytes','process_memory_bytes','timing_ms'):self.assertIsNone(data[field])
        self.assertEqual(data['canaries']['origin'],'synthetic-contract');self.assertEqual(len(data['canaries']['rejected_canaries']),4)

    def test_72_cases_and_216_planned_processes_keep_policy_pairs_and_rounds(self):
        cases=memory.cases();order=memory.planned_process_order();self.assertEqual(len(cases),72);self.assertEqual(len(order),216)
        self.assertEqual(len({tuple(c.items()) for c in cases}),72)
        self.assertEqual([{k:v for k,v in x.items() if k!='round'} for x in order[72:144]],list(reversed(cases)))
        self.assertEqual([x['policy'] for x in cases[:2]],memory.history.POLICIES)

    def test_operation_plan_exposes_capture_overflow_and_release_without_fake_zero_phases(self):
        case=dict(size=128,scenario='structure',history_limit=4,text_profile='long-utf8',policy='shared-rows');plan=memory.operation_plan(case)
        self.assertNotIn('erased_evict',plan);self.assertIn('cleared_evict',plan);self.assertIn('reinserted_evict',plan)
        self.assertNotIn('idle_capture',plan);self.assertEqual(plan[-2:],['owner_release','history_release'])
        case['history_limit']=0;plan=memory.operation_plan(case);self.assertFalse(any(p.endswith(('_capture','_evict')) for p in plan))
        for field,value in [('size',True),('history_limit',False),('text_profile','auto'),('policy','pmr-copy')]:
            bad={**case,field:value}
            with self.subTest(field=field),self.assertRaises(ValueError):memory.operation_plan(bad)

    def test_short_long_oracle_preserves_values_ids_order_clear_and_fresh_title(self):
        for case in memory.cases():
            snapshots=memory.expected_cards(case);self.assertEqual(len(snapshots[0]),case['size'])
            self.assertEqual(snapshots[0][-1]['value'],case['size']-1)
            if case['scenario']=='value':self.assertEqual(snapshots[1][-1]['value'],case['size']);self.assertEqual(snapshots[1],snapshots[2])
            else:
                self.assertEqual(snapshots[4],[]);self.assertEqual(snapshots[5][0]['id'],'item-0');self.assertEqual(snapshots[5][0]['value'],2)
                self.assertEqual(snapshots[1][1]['id'],'added');self.assertEqual(snapshots[2][-2]['id'],'added')
            if case['text_profile']=='long-utf8':self.assertGreaterEqual(len(snapshots[0][0]['title'].encode('utf-8')),194)
            else:self.assertEqual(snapshots[0][0]['title'],'Item 0')
        short=dict(size=8,scenario='value',history_limit=1,text_profile='short-ascii',policy='whole-model')
        self.assertEqual(memory.expected_cards(short),memory.expected_cards({**short,'policy':'shared-rows'}))

    def test_event_sums_and_cross_phase_free_use_original_allocation_size(self):
        rows=records([allocate(1,64)],[allocate(2,32),free(1,hint=999)],[],[free(2)])
        stats=replay(rows);self.assertEqual(stats['allocated_bytes'],96);self.assertEqual(stats['freed_bytes'],96)
        self.assertEqual(stats['peak_live_requested_bytes'],96);self.assertEqual(stats['max_live_blocks'],2)
        self.assertEqual(stats['operations'][2]['entry_live_requested_bytes'],32)
        self.assertEqual(stats['operations'][2]['peak_live_requested_bytes'],32)
        self.assertEqual(stats['operations'][-1]['freed_bytes'],32)

    def test_transient_peak_is_not_end_state_or_sum_of_phase_peaks(self):
        stats=replay(records([allocate(1,100),free(1),allocate(2,80)],[],[allocate(3,10),free(3),free(2)]))
        self.assertEqual(stats['operations'][0]['live_requested_bytes'],80)
        self.assertEqual([p['peak_live_requested_bytes'] for p in stats['operations']],[100,80,90])
        self.assertEqual(stats['peak_live_requested_bytes'],100)

    def test_zero_request_is_still_a_live_block_and_allocation_families_are_supported(self):
        events=[]
        for identity,kind in enumerate(memory.KINDS,1):events.append(allocate(identity,0,kind,64 if kind.startswith('aligned-') else None))
        stats=replay(records(events,[free(i,kind) for i,kind in enumerate(memory.KINDS,1)]))
        self.assertEqual(stats['total_allocations'],4);self.assertEqual(stats['allocated_bytes'],0);self.assertEqual(stats['max_live_blocks'],4)
        self.assertEqual(stats['operations'][0]['live_blocks'],4);self.assertEqual(stats['operations'][0]['live_requested_bytes'],0)

    def test_reused_pointer_must_receive_new_monotonic_identity(self):
        self.assertEqual(replay(records([allocate(1,5),free(1),allocate(2,7),free(2)]))['allocated_bytes'],12)
        for identity in (0,1,3,True):
            with self.subTest(identity=identity),self.assertRaises(ValueError):replay(records([allocate(1,5),free(1),allocate(identity,7),free(identity)]))

    def test_unknown_double_free_family_mismatch_failed_event_and_leak_are_invalid(self):
        for events in ([free(1)],[allocate(1,5),free(1),free(1)],[allocate(1,5),free(1,'array')],[dict(event='failed_alloc')],[allocate(1,0)]):
            with self.subTest(events=events),self.assertRaises(ValueError):replay(records(events))

    def test_non_integer_bytes_ids_alignment_and_delete_hints_are_invalid(self):
        for field,value in [('bytes',True),('bytes',-1),('bytes',1.5),('bytes',float('nan')),('id',False),('alignment',16)]:
            event=allocate(1,5);event[field]=value
            with self.subTest(field=field,value=value),self.assertRaises(ValueError):replay(records([event,free(1)]))
        for alignment in (None,0,3,True):
            with self.subTest(alignment=alignment),self.assertRaises(ValueError):replay(records([allocate(1,5,'aligned-scalar',alignment),free(1,'aligned-scalar')]))
        with self.assertRaises(ValueError):replay(records([allocate(1,5),free(1,hint=True)]))

    def test_missing_reordered_duplicate_phases_and_extra_event_fields_are_invalid(self):
        rows=records([allocate(1,4)],[free(1)]);operations=[r['operation'] for r in rows]
        for changed in (rows[:-1],list(reversed(rows))):
            with self.assertRaises(ValueError):memory.replay(changed,operations)
        with self.assertRaises(ValueError):memory.replay(rows,['phase-0','phase-0'])
        changed=copy.deepcopy(rows);changed[0]['events'][0]['estimated_bytes']=4
        with self.assertRaises(ValueError):replay(changed)

    def test_counter_overflow_cannot_be_hidden_by_later_free(self):
        with self.assertRaises(ValueError):replay(records([allocate(1,memory.UINT64_MAX),allocate(2,1),free(1),free(2)]))
        with self.assertRaises(ValueError):replay(records([allocate(1,memory.UINT64_MAX+1),free(1)]))

    def test_claimed_totals_peak_bool_and_native_origin_cannot_replace_synthetic_evidence(self):
        canary=memory.canaries()['ledger'];operations=[r['operation'] for r in canary['records']]
        for field,value in [('live_blocks',False),('allocated_bytes',95),('peak_live_requested_bytes',64)]:
            data=copy.deepcopy(canary);data['statistics'][field]=value
            with self.subTest(field=field),self.assertRaises(ValueError):memory.validate_ledger(data,operations)
        data=copy.deepcopy(canary);data['origin']='native'
        with self.assertRaises(ValueError):memory.validate_ledger(data,operations)

    def test_protocol_types_and_cli_output_are_strict_and_immutable(self):
        with tempfile.TemporaryDirectory() as directory,contextlib.redirect_stdout(io.StringIO()),contextlib.redirect_stderr(io.StringIO()):
            output=Path(directory)/'validation.json';self.assertEqual(memory.main(['--output',str(output)]),0);before=output.read_bytes()
            self.assertEqual(memory.main(['--output',str(output)]),1);self.assertEqual(output.read_bytes(),before)
            data=memory.load_protocol();data['measured_memory_bytes']=0;protocol=Path(directory)/'protocol.json';protocol.write_text(json.dumps(data),encoding='utf-8')
            with mock.patch.object(memory,'PROTOCOL',protocol),self.assertRaises(ValueError):memory.load_protocol()


if __name__=='__main__':unittest.main()
