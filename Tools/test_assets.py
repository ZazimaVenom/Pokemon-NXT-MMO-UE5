#!/usr/bin/env python3
"""Checks source integrity and exact collision preservation without Unreal."""
import hashlib
import json
import unittest
from pathlib import Path
from prepare_assets import asset_path, rectangles

PLUGIN = Path(__file__).resolve().parents[1]

class ContentChecks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.world = json.loads((PLUGIN/'Content/Data/world.json').read_text())
        cls.manifest = json.loads((PLUGIN/'Content/Data/import_manifest.json').read_text())

    def test_all_asset_bytes_match_manifest(self):
        for row in self.manifest['assets']:
            file = PLUGIN/'SourceAssets/Assets'/row['source']
            self.assertTrue(file.is_file(), row['source'])
            data = file.read_bytes()
            self.assertEqual(len(data), row['bytes'], row['source'])
            self.assertEqual(hashlib.sha256(data).hexdigest(), row['sha256'], row['source'])

    def test_unreal_paths_are_unique_and_deterministic(self):
        names = set()
        for row in self.manifest['assets']:
            if 'package' not in row:
                continue
            self.assertEqual(row['package'], asset_path(row['source']))
            self.assertNotIn(row['package'].lower(), names)
            names.add(row['package'].lower())

    def test_all_maps_and_art_are_present(self):
        self.assertEqual(len(self.world['maps']), 959)
        self.assertEqual(len(self.manifest['maps']), 959)
        self.assertEqual({r['id'] for r in self.manifest['maps']}, set(self.world['maps']))
        for m in self.world['maps'].values():
            for field in ('image','ground','overlay'):
                if m.get(field):
                    self.assertTrue((PLUGIN/'SourceAssets/Assets'/m[field]).is_file(), m[field])

    def test_collision_rectangles_preserve_each_authored_tile(self):
        for row in self.manifest['maps']:
            m = self.world['maps'][row['id']]
            self.assertEqual(row['solidRectangles'], rectangles(m['collision'],m['width'],m['height']))
            expanded = [False]*(m['width']*m['height'])
            for x,y,w,h in row['solidRectangles']:
                self.assertGreater(w,0);self.assertGreater(h,0)
                self.assertLessEqual(x+w,m['width']);self.assertLessEqual(y+h,m['height'])
                for yy in range(y,y+h):
                    for xx in range(x,x+w):
                        index = yy*m['width']+xx
                        self.assertFalse(expanded[index],row['id'])
                        expanded[index] = True
            self.assertEqual(expanded,[bool(v) for v in m['collision']],row['id'])

    def test_layout_never_overlaps(self):
        cells = set()
        for i,row in enumerate(self.manifest['maps']):
            self.assertEqual(row['cell'],[i%32,i//32])
            self.assertNotIn(tuple(row['cell']),cells)
            cells.add(tuple(row['cell']))
            self.assertLess(row['width'],256);self.assertLess(row['height'],256)

    def test_published_mechanics_and_varieties_retained(self):
        w=self.world
        self.assertEqual(len(w['species']),877)
        self.assertEqual(len(w['moves']),361)
        self.assertEqual(len(w['items']),428)
        self.assertEqual(set(w['varietyPolicy']['order']),{'normal','ancient','metallic','shiny','mystic','shadow'})
        for key,species in w['species'].items():
            for variety,row in species.get('varieties',{}).items():
                if row.get('front'):
                    self.assertTrue((PLUGIN/'SourceAssets/Assets'/row['front']).is_file(),f'{key}/{variety}')

    def test_audio_catalog_paths_and_bindings(self):
        audio = json.loads((PLUGIN/'Content/Data/audio_catalog.json').read_text())
        self.assertEqual(len(audio['clips']),2366)
        self.assertEqual(set(audio['mapMusic']),set(self.world['maps']))
        self.assertEqual(set(audio['cries']),set(self.world['species']))
        for key,row in audio['clips'].items():
            file = PLUGIN/'SourceAssets/Assets'/row['path']
            self.assertTrue(file.is_file(),key)
            self.assertEqual(hashlib.sha256(file.read_bytes()).hexdigest(),row['sha256'],key)
        for field in ('mapMusic','cries','reverseCries'):
            for key,value in audio[field].items():
                if value:
                    self.assertIn(value,audio['clips'],key)
        for region,cues in audio['cues'].items():
            for cue,value in cues.items():
                self.assertIn(value,audio['clips'],region+'/'+cue)

    def test_runtime_data_is_identical_to_source_data(self):
        for f in (PLUGIN/'SourceAssets/Data').glob('*.json'):
            self.assertEqual(f.read_bytes(),(PLUGIN/'Content/Data'/f.name).read_bytes(),f.name)

if __name__=='__main__':
    unittest.main(verbosity=2)
