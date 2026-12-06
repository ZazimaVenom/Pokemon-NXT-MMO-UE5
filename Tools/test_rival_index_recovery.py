"""Offline filesystem recovery tests. These do not execute the Unreal codec."""
import copy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from recover_rival_index import (apply_plan, host_lease, inspect, install_missing_index,
                                MAX_SHARD_BYTES)
from test_rival_save_validator import compact_record
from validate_rival_save import validate_path

class Recovery(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / 'Rivals'
        self.root.mkdir()
        self.catalog = Path(self.temp.name) / 'world.json'
        self.catalog.write_text(json.dumps({'maps': {'kanto_3_19': {}}, 'species': {'fr_1': {}}}))

    def shard(self, number, records):
        path = self.root / f'rivals_{number:02d}.json'
        path.write_text(json.dumps({'schema': 2, 'first': number*100+1,
                                    'records': records}, separators=(',', ':')))
        return path

    def plan(self, count=1):
        return inspect(self.root, self.catalog, count)

    def test_report_never_infers_committed_count_or_writes_index(self):
        path = self.shard(0, [compact_record(1), compact_record(2)])
        before = path.read_bytes()
        report = inspect(self.root, self.catalog)
        self.assertIsNone(report['selected_count'])
        self.assertEqual(report['maximum_contiguous_records'], 2)
        self.assertFalse((self.root/'current.json').exists())
        self.assertEqual(path.read_bytes(), before)
        with self.assertRaises(ValueError):
            apply_plan(self.root, report)

    def test_exact_prefix_restored_shards_unchanged(self):
        path = self.shard(0, [compact_record(1), compact_record(2)])
        before = hashlib.sha256(path.read_bytes()).hexdigest()
        result = apply_plan(self.root, self.plan())
        self.assertEqual(result['unselected_records_preserved'], 1)
        self.assertEqual(validate_path(self.root/'current.json')['records'], 1)
        self.assertEqual(hashlib.sha256(path.read_bytes()).hexdigest(), before)
        self.assertEqual(sorted(p.name for p in self.root.iterdir()),
                         ['current.json', 'current.json.lock', 'rivals_00.json'])

    def test_full_boundary_and_second_shard(self):
        self.shard(0, [compact_record(i) for i in range(1,101)])
        self.shard(1, [compact_record(101)])
        plan = self.plan(101)
        self.assertEqual(plan['maximum_contiguous_records'], 101)
        self.assertEqual(plan['selected_creatures'], 606)
        apply_plan(self.root, plan)
        self.assertEqual(validate_path(self.root/'current.json')['records'], 101)

    def test_old_higher_shard_is_reported_and_preserved(self):
        self.shard(0, [compact_record(1)])
        path = self.shard(2, [compact_record(201)])
        before = path.read_bytes()
        plan = self.plan()
        self.assertEqual((plan['maximum_contiguous_records'], plan['present_records']), (1, 2))
        apply_plan(self.root, plan)
        self.assertEqual(path.read_bytes(), before)

    def test_missing_committed_prefix_refused(self):
        self.shard(1, [compact_record(101)])
        with self.assertRaises(ValueError): self.plan(101)
        self.shard(0, [compact_record(1)])
        with self.assertRaises(ValueError): self.plan(101)
        self.assertFalse((self.root/'current.json').exists())

    def test_corrupt_suffix_and_history_refused(self):
        records = [compact_record(1), compact_record(2)]
        records[1]['id'] = 3
        self.shard(0, records)
        with self.assertRaises(ValueError): self.plan()
        records[1] = compact_record(2)
        records[1]['history'] = []
        self.shard(0, records)
        with self.assertRaises(ValueError): self.plan()

    def test_invalid_unselected_shard_refused(self):
        self.shard(0, [compact_record(1)])
        path = self.shard(2, [compact_record(201)])
        path.write_bytes(b'{"schema":2,')
        with self.assertRaises(ValueError): self.plan()

    def test_changed_shard_or_catalog_invalidates_plan(self):
        self.shard(0, [compact_record(1)])
        plan = self.plan()
        record = compact_record(1); record['wins'] = 1
        self.shard(0, [record])
        with self.assertRaises(ValueError): apply_plan(self.root, plan)
        plan = self.plan()
        self.catalog.write_text(self.catalog.read_text()+'\n')
        with self.assertRaises(ValueError): apply_plan(self.root, plan)
        self.assertFalse((self.root/'current.json').exists())

    def test_added_or_removed_shard_invalidates_plan(self):
        self.shard(0, [compact_record(1)])
        plan = self.plan()
        path = self.shard(2, [compact_record(201)])
        with self.assertRaises(ValueError): apply_plan(self.root, plan)
        plan = self.plan(); path.unlink()
        with self.assertRaises(ValueError): apply_plan(self.root, plan)

    def test_existing_index_legacy_or_corrupt_never_overwritten(self):
        self.shard(0, [compact_record(1)])
        plan = self.plan()
        index = self.root/'current.json'
        for raw in (b'{broken', b'{"schema":1,"records":[]}', b'{"schema":3,"count":0,"shardSize":100,"shards":0}'):
            index.write_bytes(raw)
            with self.assertRaises(ValueError): apply_plan(self.root, plan)
            self.assertEqual(index.read_bytes(), raw)

    def test_zero_empty_and_out_of_range_refused(self):
        with self.assertRaises(ValueError): self.plan()
        self.shard(0, [compact_record(1)])
        for count in (0, -1, 5001, True):
            with self.assertRaises(ValueError): self.plan(count)

    def test_unknown_content_or_collection_overflow_refused(self):
        for field in ('map', 'species', 'collection'):
            r = compact_record(1)
            if field == 'map': r['map'] = 'missing'
            elif field == 'species': r['party'][0][1] = 'missing'
            else: r['storage'] = [copy.deepcopy(r['party'][0]) for _ in range(115)]
            self.shard(0, [r])
            with self.assertRaises(ValueError): self.plan()

    def test_duplicate_keys_and_oversized_shards_refused(self):
        path = self.shard(0, [compact_record(1)])
        path.write_bytes(path.read_bytes().replace(b'"schema":2', b'"schema":1,"schema":2'))
        with self.assertRaises(ValueError): self.plan()
        with path.open('wb') as handle: handle.truncate(MAX_SHARD_BYTES+1)
        with self.assertRaises(ValueError): self.plan()

    @unittest.skipIf(os.name == 'nt', 'Unix flock test; Windows sharing must be exercised on Windows')
    def test_live_host_lease_blocks_inspect_and_apply(self):
        self.shard(0, [compact_record(1)])
        plan = self.plan()
        with host_lease(self.root):
            with self.assertRaises(ValueError): self.plan()
            with self.assertRaises(ValueError): apply_plan(self.root, plan)
        self.assertFalse((self.root/'current.json').exists())

    @unittest.skipIf(os.name == 'nt', 'Symlink privilege is platform dependent')
    def test_shard_and_index_symlinks_refused(self):
        path = self.shard(0, [compact_record(1)])
        real = path.with_suffix('.backup'); path.rename(real); path.symlink_to(real)
        with self.assertRaises(ValueError): self.plan()
        path.unlink(); real.rename(path)
        plan = self.plan()
        (self.root/'current.json').symlink_to(self.root/'missing-target')
        with self.assertRaises(ValueError): apply_plan(self.root, plan)

    def test_exclusive_publication_never_clobbers_racing_index(self):
        path = self.root/'current.json'; path.write_bytes(b'existing')
        with self.assertRaises(OSError): install_missing_index(self.root, b'new')
        self.assertEqual(path.read_bytes(), b'existing')
        self.assertEqual(list(self.root.glob('*.tmp')), [])

    def test_post_publish_flush_failure_reports_visible_index(self):
        self.shard(0, [compact_record(1)])
        plan = self.plan()
        with patch('recover_rival_index.flush_directory', side_effect=OSError('injected')):
            with self.assertRaisesRegex(OSError, 'visible.*durability'):
                apply_plan(self.root, plan)
        self.assertEqual(validate_path(self.root/'current.json')['records'], 1)

    def test_interrupted_repair_temp_is_not_overwritten_or_multiplied(self):
        self.shard(0, [compact_record(1)])
        plan = self.plan()
        temp = self.root/'current.json.recovery.tmp'
        temp.write_bytes(b'incomplete repair')
        with self.assertRaises(FileExistsError): apply_plan(self.root, plan)
        self.assertEqual(temp.read_bytes(), b'incomplete repair')
        self.assertFalse((self.root/'current.json').exists())
        self.assertEqual(len(list(self.root.glob('*.tmp'))), 1)

    def test_cli_report_plan_apply_and_validate(self):
        self.shard(0, [compact_record(1), compact_record(2)])
        tool = Path(__file__).with_name('recover_rival_index.py')
        plan = Path(self.temp.name)/'review-plan.json'
        review = subprocess.run([sys.executable, str(tool), 'inspect', str(self.root),
                                 '--catalog', str(self.catalog), '--count', '1', '--plan', str(plan)],
                                capture_output=True, text=True, check=True)
        self.assertEqual(json.loads(review.stdout), json.loads(plan.read_bytes()))
        result = subprocess.run([sys.executable, str(tool), 'apply', str(self.root),
                                 '--plan', str(plan)], capture_output=True, text=True, check=True)
        self.assertEqual(json.loads(result.stdout)['status'], 'index_restored')
        self.assertEqual(validate_path(self.root/'current.json')['records'], 1)

if __name__ == '__main__':
    unittest.main()
