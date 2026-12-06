"""Synthetic data-bound tests for the inspection utility, not Unreal runtime tests."""
import copy
import json
import unittest
import tempfile
from pathlib import Path
from validate_rival_save import validate, validate_path, COMPACT_FIELDS

def record(i):
    return {'id':i,'name':f'NXTBot{i:04d}','region':'Kanto','map':'kanto_3_19',
            'x':12,'y':19,'rating':1000,'wins':0,'losses':0,'seed':i,'travel':0,
            'nextTravel':1800000060,'nextAction':1800000000,'direction':0,'money':3000,'balls':25,
            'party':[{'id':f'{i}-{j}','species':'fr_1','variety':'normal','level':100,'xp':2147483647,
                      'hp':9999,'maxHp':9999,'status':'','held':'','moves':[1,2,3,4],'pp':[99,99,99,99],
                      'nature':24,'friendship':255,'sleep':0,'ivs':[31]*6,'evs':[255,255,0,0,0,0],
                      'pending':[65535]*100} for j in range(6)]}

def encoded(records):
    return json.dumps({'schema':1,'records':records}, separators=(',',':')).encode()

def compact_record(i):
    r=record(i)
    r.update(storage=[],potions=3,nextRanked=1800000000,nextField=1800000000,entered=1800000000,mapWins=0,wildLosses=0)
    for j,c in enumerate(r['party']):
        c.update(ppups=[],personality=0,ability=0,ot='',ball='',heldSource='',heldId=0,mail='',condition=[],pendingSources=[],pendingLevels=[])
        r['party'][j]=[c[key] for key in COMPACT_FIELDS]
    return r

class Bounds(unittest.TestCase):
    def test_interrupted_population_commit_preserves_prefix(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory);index=root/'current.json';shard=root/'rivals_00.json'
            index.write_text(json.dumps({'schema':3,'count':1,'shardSize':100,'shards':1}))
            payload={'schema':2,'first':1,'records':[compact_record(1),compact_record(2)]}
            shard.write_text(json.dumps(payload,separators=(',',':')))
            result=validate_path(index)
            self.assertEqual((result['records'],result['creatures'],result['uncommitted_records_ignored']),(1,6,1))
            payload['records'][1]['id']=3
            shard.write_text(json.dumps(payload,separators=(',',':')))
            with self.assertRaises(ValueError):validate_path(index)
            payload['records']=[compact_record(1)]
            shard.write_text(json.dumps(payload,separators=(',',':')))
            index.write_text(json.dumps({'schema':3,'count':2,'shardSize':100,'shards':1}))
            with self.assertRaises(ValueError):validate_path(index)
    def test_sharded_index_and_full_collections(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            records=[compact_record(i) for i in range(1,102)]
            for i in range(114):
                c=copy.deepcopy(records[0]['party'][0]);c[0]=f'stored-{i}';records[0]['storage'].append(c)
            for shard, group in enumerate((records[:100],records[100:])):
                (root/f'rivals_{shard:02d}.json').write_text(json.dumps({'schema':2,'first':shard*100+1,'records':group},separators=(',',':')))
            index=root/'current.json'
            index.write_text(json.dumps({'schema':3,'count':101,'shardSize':100,'shards':2}))
            result=validate_path(index)
            self.assertEqual(result['records'],101)
            self.assertEqual(result['creatures'],101*6+114)
            self.assertLess(result['largest_shard_bytes'],25*1024*1024)
    def test_maximum_population_and_no_history(self):
        records=[record(i) for i in range(1,5001)]
        result=validate(encoded(records))
        self.assertEqual(result['records'],5000)
        first=result['bytes']
        for r in records: r['wins']=9
        self.assertEqual(validate(encoded(records))['bytes'],first)
    def test_rejects_history_and_oversized_party(self):
        r=record(1);r['history']=['extra']
        with self.assertRaises(ValueError):validate(encoded([r]))
        r=record(1);r['party'].append(copy.deepcopy(r['party'][0]))
        with self.assertRaises(ValueError):validate(encoded([r]))
    def test_rejects_identity_corruption(self):
        with self.assertRaises(ValueError):validate(encoded([record(2)]))
        with self.assertRaises(ValueError):validate(b'{bad')
    def test_rejects_nonfinite_time(self):
        r=record(1);r['nextAction']=float('nan')
        with self.assertRaises(ValueError):validate(encoded([r]))
    def test_rejects_5001(self):
        with self.assertRaises(ValueError):validate(encoded([record(i) for i in range(1,5002)]))

if __name__=='__main__':unittest.main()
