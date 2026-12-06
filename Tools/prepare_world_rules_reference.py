#!/usr/bin/env python3
"""Development-only golden fixture from the supplied original World.walkable.
The packaged native runtime never loads or executes the original Python server.
"""
import argparse,base64,hashlib,json,struct,sys,types,zlib
from pathlib import Path

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('baseline',type=Path)
    parser.add_argument('--plugin',type=Path,default=Path(__file__).resolve().parents[1]);args=parser.parse_args()
    sys.dont_write_bytecode=True;sys.path.insert(0,str(args.baseline/'Server'))
    from nxt.world import World
    source=args.baseline/'Server/nxt/world.py';world=json.loads((args.baseline/'Server/data/world.json').read_text())
    tuples=set()
    for m in world['maps'].values():
        w,h=m['width'],m['height'];collision,behavior,elevation=m['collision'],m['behavior'],m['elevation']
        for index in range(w*h):
            c,b,e=collision[index],behavior[index],elevation[index]
            tuples.add((c,b,e,-1,0))
            for prior in (index-1 if index%w else -1,index-w if index>=w else -1):
                if prior<0:continue
                tuples.add((c,b,e,elevation[prior],behavior[prior]))
                tuples.add((collision[prior],behavior[prior],elevation[prior],e,b))
    for b in range(512):
        for e,previous,from_behavior in ((1,3,0),(3,1,16),(3,3,0),(7,3,16),(0,7,16),(15,7,16)):
            tuples.add((0,b,e,previous,from_behavior))
    fake=types.SimpleNamespace(c=types.SimpleNamespace(data={}))
    rows=[];m=dict(id='kanto_test',width=1,height=1,collision=[0],behavior=[0],elevation=[0],objects=[])
    for collision,behavior,elevation,previous,from_behavior in sorted(tuples):
        m.update(collision=[collision],behavior=[behavior],elevation=[elevation])
        for surf in (False,True):
            for cleared,blocked in ((False,False),(True,False),(False,True),(True,True)):
                m['objects']=([dict(id=1,graphics=95,x=0,y=0)] if cleared else [])+([dict(id=2,graphics=97,x=0,y=0)] if blocked else [])
                state={'adventure':{'cutTrees':{'kanto_test':[1]}}} if cleared else None
                expected=World.walkable(fake,m,0,0,surf,from_elevation=None if previous<0 else previous,state=state,from_behavior=from_behavior)
                rows.append((collision,behavior,elevation,previous,from_behavior,int(surf),int(cleared),int(blocked),int(expected)))
    payload=b''.join(struct.pack('<9i',*row) for row in rows)
    fixture={'format':1,'source':'0.6.12-alpha Server/nxt/world.py World.walkable','source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'cases':len(rows),'fixture_sha256':hashlib.sha256(payload).hexdigest(),'encoding':'zlib+base85; rows of9 little-endian int32','data':base64.b85encode(zlib.compress(payload,9)).decode()}
    target=args.plugin/'Tools/tests/world_rules_reference.json';target.write_text(json.dumps(fixture,separators=(',',':'))+'\n');print(f'Generated {len(rows)} source reference cases ({target.stat().st_size} bytes)')
if __name__=='__main__':main()
