#!/usr/bin/env python3
"""Execute production hidden-item selection policy against original source.

Frozen fixtures are regenerated only with --refresh-baseline PATH. This does
not execute Unreal authority, persistence, or RPC integration.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace

ROOT=Path(__file__).resolve().parents[1]
FIXTURE=ROOT/'Tools/tests/field_interaction_reference.json'

def refresh(baseline):
    sys.path.insert(0,str(baseline/'Server'))
    from nxt.adventure import Adventure
    source=baseline/'Server/nxt/adventure.py'
    world=json.loads((baseline/'Server/data/world.json').read_text())
    adventure=Adventure(SimpleNamespace(data=world,maps=world['maps'],species=world['species'],items=world['items']))
    cases=[]
    def append(state,finder):
        rows=adventure.hidden_by_map[state['map']]
        result=adventure.hidden_at(state,itemfinder=finder)
        dx,dy={'up':(0,-1),'down':(0,1),'left':(-1,0),'right':(1,0)}[state['direction']]
        m=world['maps'][state['map']];x,y=state['x'],state['y']
        candidates=[[r['x'],r['y'],r.get('elevation',0),int(adventure.item_collected(state,r)),int(r.get('requiresItemfinder',False)),int(r.get('underfootOnly',False))] for r in rows]
        cases.append([x,y,x+dx,y+dy,m['elevation'][y*m['width']+x],int(finder),candidates,rows.index(result) if result else -1])
    for pickup in adventure.hidden_pickups.values():
        m=world['maps'][pickup['map']];x,y=pickup['x'],pickup['y']
        poses=[(x,y,'right'),(x-1,y,'right'),(x+1,y,'left'),(x,y-1,'down'),(x,y+1,'up'),(x-2,y,'right')]
        for px,py,direction in poses:
            if not (0<=px<m['width'] and 0<=py<m['height']):continue
            for finder in (False,True):
                for collected in (False,True):
                    append({'map':pickup['map'],'x':px,'y':py,'direction':direction,'adventure':{'itemPickups':[pickup['id']] if collected else []}},finder)
    # Simultaneous underfoot/ahead candidates and nonmatching elevation are
    # explicit regression cases, using the same original source function.
    mid='kanto_fixture';world['maps'][mid]={'width':4,'height':4,'elevation':[3]*16}
    rows=[{'id':'ahead','map':mid,'x':2,'y':1,'elevation':3}, {'id':'underfoot','map':mid,'x':1,'y':1,'elevation':3}]
    adventure.hidden_by_map[mid]=rows
    for finder in (False,True):
        for collected in ([],['underfoot'],['ahead','underfoot']):append({'map':mid,'x':1,'y':1,'direction':'right','adventure':{'itemPickups':collected}},finder)
    rows[1]['elevation']=2
    append({'map':mid,'x':1,'y':1,'direction':'right','adventure':{'itemPickups':[]}},False)
    FIXTURE.write_text(json.dumps({'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'cases':cases},separators=(',',':'))+'\n')

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--refresh-baseline',type=Path);args=parser.parse_args()
    if args.refresh_baseline:refresh(args.refresh_baseline.resolve())
    fixture=json.loads(FIXTURE.read_text())
    with tempfile.TemporaryDirectory(prefix='nxt-context-') as directory:
        temp=Path(directory);rows=[]
        for case in fixture['cases']:
            values=[*case[:6],len(case[6]),*(v for row in case[6] for v in row),case[7]]
            rows.append(' '.join(str(v) for v in values))
        (temp/'cases.txt').write_text('\n'.join(rows)+'\n')
        subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(ROOT/'Source/PokemonNXTRuntime/Public'),str(ROOT/'Tools/tests/field_interaction_harness.cpp'),'-o',str(temp/'context')],check=True)
        result=json.loads(subprocess.check_output([str(temp/'context'),str(temp/'cases.txt')],text=True))
    result.update({'status':'PASS','scope':'Actual production hidden-item eligibility/priority rules compared with original standalone Adventure.hidden_at outputs; Unreal authority/RPC/persistence integration not executed.','reference_cases':len(fixture['cases']),'sha256':{rel:hashlib.sha256((ROOT/rel).read_bytes()).hexdigest() for rel in ['Source/PokemonNXTRuntime/Public/NXTFieldInteractionRules.h','Tools/tests/field_interaction_harness.cpp','Tools/tests/field_interaction_reference.json']}})
    (ROOT/'Docs/field_interaction_test_results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
if __name__=='__main__':main()
