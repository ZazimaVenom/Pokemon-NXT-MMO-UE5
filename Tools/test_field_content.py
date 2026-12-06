#!/usr/bin/env python3
"""Validate field-rule bindings against the shipped authoritative content.
These checks do not replace Unreal compilation or native gameplay play tests.
"""
import json
import struct
from pathlib import Path
import unittest

P=Path(__file__).resolve().parents[1]
W=json.loads((P/'Content/Data/world.json').read_text())
R=json.loads((P/'Content/Data/field_rules.json').read_text())

class FieldContent(unittest.TestCase):
    def test_all_approved_gifts_have_real_native_bindings(self):
        self.assertEqual(len(R['gifts']),52)
        ids=set()
        for gift in R['gifts']:
            self.assertNotIn(gift['id'],ids);ids.add(gift['id'])
            self.assertIn(gift['map'],W['maps'])
            self.assertIn(gift['npc'],[o['id'] for o in W['maps'][gift['map']]['objects']])
            self.assertEqual(W['items'][gift['item']]['source'],'kanto')
            self.assertEqual(W['items'][gift['item']]['sourceId'],gift['sourceItemId'])
            self.assertTrue(gift['sourceCommand'].startswith('0x'))
            self.assertTrue(1<=gift['quantity']<=999)
            for trainer in gift.get('trainers',[]):self.assertIn(trainer,W['adventureRom']['trainers'])
            for key in ('requiredItems','consumeItems'):
                for sid in gift.get(key,{}):
                    self.assertTrue(any(i.get('source')=='kanto' and i.get('sourceId')==int(sid) for i in W['items'].values()))

    def test_exclusive_fossils_share_one_choice(self):
        fossils=[g for g in R['gifts'] if g.get('group')=='mt_moon_fossil']
        self.assertEqual({g['sourceItemId'] for g in fossils},{357,358})
        self.assertTrue(all(g['badge']=='kanto_1' for g in fossils))

    def test_story_encounters_preserve_source_teams_and_gates(self):
        self.assertEqual(len(W['adventure']['storyEvents']),3)
        for event in W['adventure']['storyEvents']:
            obj=next(o for o in W['maps'][event['map']]['objects'] if o['id']==event['npc'])
            self.assertEqual(obj['storyEvent'],event['id'])
            self.assertIn(event['species'],W['species'])
            self.assertIn(event['requiredItem'],W['items'])
            for move in event.get('moves',[]):self.assertIn(str(move),W['moves'])
        sudo=next(e for e in W['adventure']['storyEvents'] if e['id']=='johto_sudowoodo')
        self.assertEqual((sudo['species'],sudo['level'],sudo['requiredBadge'],sudo['requiredItem']),('fr_185',20,'johto_3','squirtbottle'))

    def test_every_personal_door_variant_resolves_to_art(self):
        f=W['kantoFieldServices'];count=0
        for group in ('doors','trainerDoors','mansionSwitches'):
            for row in f[group]:
                m=W['maps'][row['map']]
                variants=[row['openTiles']] if 'openTiles' in row else [row['on'],row['off']]
                for tiles in variants:
                    for tile in tiles:
                        count+=1
                        self.assertTrue(0<=tile['x']<m['width'] and 0<=tile['y']<m['height'])
                        self.assertIn(tile['collision'],(0,1))
                        for key in ('ground','overlay'):
                            if tile.get(key):self.assertTrue((P/'SourceAssets/Assets'/tile[key]).is_file(),tile[key])
        self.assertGreater(count,200)

    def test_lift_destinations_are_safe_source_arrivals(self):
        lift=W['kantoFieldServices']['elevators'][0]
        self.assertEqual(lift['map'],'kanto_1_46')
        self.assertEqual(len(lift['destinations']),3)
        for exit in lift['destinations']:
            m=W['maps'][exit['id']];x,y=exit['arrival']
            self.assertEqual(m['collision'][y*m['width']+x],0)

    def test_all_objectives_reward_only_published_items(self):
        self.assertEqual(len(W['adventure']['goals']),11)
        for g in W['adventure']['goals']:
            self.assertIn(g['metric'],('caught','seen','visited','trainers','badges'))
            self.assertGreater(g['target'],0)
            for item,n in g.get('reward',{}).get('items',{}).items():
                self.assertIn(item,W['items']);self.assertTrue(1<=n<=999)

    def test_field_catalog_staged_byte_exact(self):
        self.assertEqual((P/'Content/Data/field_rules.json').read_bytes(),(P/'SourceAssets/Data/field_rules.json').read_bytes())

    def test_player_walk_bicycle_surf_and_follower_crops_fit_assets(self):
        def dimensions(path):
            with (P/'SourceAssets/Assets'/path).open('rb') as stream:
                return struct.unpack('>II',stream.read(24)[16:24])
        for graphic in ('0','7','1','8'):
            spec=W['objects']['kanto'][graphic]
            self.assertEqual(dimensions(spec['image']),(spec['width']*spec['frames'],spec['height']))
            self.assertGreaterEqual(spec['frames'],9)
            self.assertGreater(spec['height']-spec.get('visibleTop',0)-5,0)
        for species in W['species'].values():
            width,height=dimensions(species['icon'])
            self.assertGreaterEqual(width,32)
            self.assertGreaterEqual(height,32)

    def test_escape_items_and_full_waypoint_catalog(self):
        ropes={k for k,v in W['items'].items() if v.get('mechanics',{}).get('effect')=='escape' and v['mechanics'].get('field')}
        self.assertEqual(ropes,{'escaperope','fr_escaperope'})
        for key in ropes:
            self.assertEqual(W['items'][key]['sourceId'],85)
            self.assertFalse(W['items'][key]['mechanics']['battle'])
        outdoors={k for k,m in W['maps'].items() if m.get('mapType') in (1,2,3) and m.get('playable',True)}
        self.assertEqual(len(outdoors),206)
        self.assertTrue({'kanto_3_0','johto_3_0'}<=outdoors)
        self.assertTrue(any(m.get('escapeAllowed',m.get('mapType')==4) for m in W['maps'].values()))
        self.assertLess(len(outdoors)+len(W['items'])+len(R['gifts'])+128,1024)

    def test_alpha_atlas_complete_command_catalog_fits_bounded_list(self):
        playable=sum(m.get('playable',True) for m in W['maps'].values())
        self.assertEqual(playable,951)
        # Deliberately count every item and gift plus every possible object on
        # the largest map, even though most never supply a command or coexist
        # beside the player. The remaining 128 covers all goals and services.
        bound=playable+len(W['items'])+len(R['gifts'])+max(len(m['objects']) for m in W['maps'].values())+128
        self.assertLess(bound,2048)

    def test_complete_journal_content_fits_independent_owner_rpc(self):
        # A conservative envelope from the actual shipped definitions. Keeping
        # source-only gym/story/goal fields overstates the production schema;
        # 4 KiB of padding exceeds the four small licence rows it sends.
        # Native automation additionally serializes the real C++ builder.
        labels=W['adventure']['badgeNames'];regions=[]
        for region in ('kanto','johto'):
            badges=[dict(g,id=f"{region}_{g['order']}",name=labels[f"{region}_{g['order']}"],leader=g['name'],earned=False)
                    for g in W['adventureRom']['gyms'] if g['source']==region]
            regions.append(dict(id=region,name='Johto / Crystal encounters',badges=badges,nextGym=max(badges,key=lambda b:len(json.dumps(b)))))
        goals=[dict(g,current=g['target'],complete=False,claimed=False,reward=dict(g.get('reward',{}),items=g.get('reward',{}).get('items',{}))) for g in W['adventure']['goals']]
        story=[dict(e,cleared=False,ready=False,badgeEarned=False,itemOwned=False,**{k:e.get(k,'') for k in ('requiredBadge','requiredBadgeName','leader','city')}) for e in W['adventure']['storyEvents']]
        envelope=dict(schema=1,map=max(W['maps'],key=len),alphaAtlas=False,regions=regions,goals=goals,story=story,
                      visitedCount=2147483647,seenCount=2147483647,caughtCount=2147483647,stored=2147483647,
                      trainers=dict(count=2147483647),unlocks=[r['id'] for r in W['adventure']['unlocks']],licencePadding='x'*4096)
        self.assertLess(len(json.dumps(envelope,ensure_ascii=False,separators=(',',':')).encode()),32768)

    def test_complete_collection_and_largest_visual_state_leave_menu_budget(self):
        # Combine every collected/visited ID and a full reserve page with every
        # possible patch on each real map. This deliberately overestimates
        # mutually exclusive puzzle states, independent of the native pager.
        variants={}
        for group in ('doors','trainerDoors','mansionSwitches'):
            for row in W['kantoFieldServices'][group]:
                target=variants.setdefault(row['map'],{})
                for tile in row.get('openTiles',row.get('on',[]))+row.get('off',[]):
                    target[tile['x'],tile['y']]=tile
        label=max((i['name'] for i in W['items'].values()),key=len)
        base=dict(seenSpecies=list(W['species']),caughtSpecies=list(W['species']),visited=list(W['maps']),
                  seenVarieties={k:63 for k in W['species']},caughtVarieties={k:63 for k in W['species']},
                  heldReserve=[dict(key='kanto:65535',label=label,quantity=999)]*64,
                  reserveTotal=2048,reservePage=31,reservePages=32,mailCount=1024,
                  surf=False,bicycle=False,alphaAtlas=False,coins=9999,safariBalls=30,safariSteps=600,repelSteps=250,blockBeauty=40,blockSmart=40)
        worst=0
        for mid,m in W['maps'].items():
            state=dict(base,map=mid,tiles=list(variants.get(mid,{}).values()),hidden=[o['id'] for o in m['objects']],
                       moved=[dict(id=o['id'],x=m['width']-1,y=m['height']-1) for o in m['objects'] if o.get('graphics')==97])
            worst=max(worst,len(json.dumps(state,ensure_ascii=False,separators=(',',':')).encode('utf-8')))
        self.assertLess(worst,58000)
        # Native menus reserve 2 KiB for page controls and metadata before
        # partitioning actions into the remaining 60,000-byte message budget.
        self.assertGreater(65536-worst-2048,7000)

if __name__=='__main__':unittest.main(verbosity=2)
