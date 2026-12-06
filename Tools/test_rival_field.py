#!/usr/bin/env python3
"""Compare actual portable rival field rules with frozen standalone executions."""
from pathlib import Path
import argparse, ast, collections, hashlib, json, random, subprocess, tempfile, types

ROOT=Path(__file__).resolve().parents[1]
REFERENCE=ROOT/'Tools/tests/rival_field_reference.json'

def fixtures(baseline):
    source=baseline/'Server/nxt/ai_trainers.py'
    tree=ast.parse(source.read_text())
    cls=next(n for n in tree.body if isinstance(n,ast.ClassDef) and n.name=='AutonomousTrainers')
    wanted={'_map_rank','_materialized_bots','_ensure_materialized_spacing','_step_bot','_resident_floor','_can_depart_map','_travel_delay','_travel_reason'}
    functions=[]
    for node in cls.body:
        if isinstance(node,ast.FunctionDef) and node.name in wanted:
            node.decorator_list=[];functions.append(node)
    scope={};exec(compile(ast.fix_missing_locations(ast.Module(body=functions,type_ignores=[])),str(source),'exec'),scope)
    rng=random.Random(741902);rows=[]
    def bind(obj,name):setattr(obj,name,types.MethodType(scope[name],obj))
    for case in range(250):
        n=rng.randint(1,100);limit=rng.randint(1,32);map_id=f'kanto_{case%16}_{case%33}'
        bots=[{'id':i,'state':{'map':map_id,'x':rng.randrange(80),'y':rng.randrange(80)}} for i in rng.sample(range(1,5001),n)]
        old=rng.sample([b['id'] for b in bots],min(n,rng.randint(0,limit)))+[6000]
        obj=types.SimpleNamespace(by_map={map_id:bots},by_id={b['id']:b for b in bots},materialized={map_id:tuple(old)},materialized_layout={},world_per_map=limit,_map_rank=scope['_map_rank'])
        expected=[b['id'] for b in scope['_materialized_bots'](obj,map_id)]
        rows.append(['C',map_id,n,limit,len(old),*[v for b in bots for v in (b['id'],b['state']['x'],b['state']['y'])],*old,len(expected),*expected])
    for case in range(350):
        map_id='johto_1_7';ident=rng.randint(1,5000);spacing=rng.randint(2,12)
        points=list(dict.fromkeys((rng.randrange(40),rng.randrange(40)) for _ in range(rng.randint(1,128))))
        anchors=list(dict.fromkeys((rng.randrange(40),rng.randrange(40)) for _ in range(rng.randint(0,12))))
        current=rng.choice(points) if case%2 else (rng.randrange(40),rng.randrange(40))
        bot={'id':ident,'state':{'x':current[0],'y':current[1],'direction':'down','revision':0}}
        runtime={};obj=types.SimpleNamespace(materialized_layout={},c=types.SimpleNamespace(maps={map_id:{'id':map_id}}),_training_points=lambda m:points,_map_rank=scope['_map_rank'],materialized_spacing=spacing,runtime={},dirty=set(),_runtime_for=lambda b:runtime)
        scope['_ensure_materialized_spacing'](obj,map_id,[bot],anchors)
        offset=scope['_map_rank'](map_id,ident)%len(points);ordered=points[offset:]+points[:offset]
        rows.append(['S',len(points),len(anchors),*current,ident,spacing,*[v for p in ordered for v in p],*[v for p in anchors for v in p],bot['state']['x'],bot['state']['y']])
    # Capture weights from the source's actual weighted choice list.
    for case in range(300):
        start=(30,30);radius=rng.randint(2,16);anchor=(30+rng.randint(-radius,radius),30+rng.randint(-radius,radius))
        directions=[('down',30,31),('up',30,29),('left',29,30),('right',31,30)]
        terrain={p[1:] for p in directions if rng.choice([False,True])}
        current=rng.choice([False,True])
        if current:terrain.add(start)
        heading=rng.choice([x[0] for x in directions]);rt={'next_step':0,'busy_until':0,'anchor':anchor,'heading':heading,'path':[]}
        captured=[]
        def choose(values):captured.extend(values);return values[0]
        scope['encounter_slots']=lambda m,s: (s['x'],s['y']) in terrain
        obj=types.SimpleNamespace(c=types.SimpleNamespace(maps={'m':{}},rng=types.SimpleNamespace(choice=choose)),_runtime_for=lambda b:rt,engaged={},field_step=.16,_neighbors=lambda m,s,p:iter(directions),materialized_roam_radius=radius,_map_has_training=lambda m:True,dirty=set())
        bot={'id':case+1,'state':{'map':'m','x':30,'y':30,'revision':0},'personality':{'training':.3}}
        # Empty dictionaries are false in the source; use a genuine map identity.
        obj.c.maps['m']={'id':'m'}
        scope['_step_bot'](obj,bot,set(),10)
        for option,count in collections.Counter(captured).items():
            direction,x,y=option;distance=max(abs(x-anchor[0]),abs(y-anchor[1]))
            rows.append(['W',int(current),int((x,y) in terrain),int(direction==heading),distance,radius,count])
    reasons={None:0,'repair':1,'unsafe':2,'retreat':3,'progress':4,'routine':5}
    for case in range(800):
        valid=case%17!=0;level=rng.randint(1,100);q90=rng.randint(1,100);losses=rng.randrange(8);wins=rng.randrange(20);now=10000;entered=now-rng.randrange(1000);due=now+rng.randint(-500,500)
        losses_limit=rng.randint(1,6);safe=rng.randint(1,10);progress=rng.randint(1,10);target=rng.randint(1,12);dwell=rng.randint(60,600);retreat=rng.randint(15,dwell)
        personality={'travelRegion':'Kanto','mapEnteredAt':entered,'nextTravelAt':due,'consecutiveWildLosses':losses,'mapWildWins':wins}
        obj=types.SimpleNamespace(_travel_metadata=lambda b,n:personality,c=types.SimpleNamespace(maps={'m':{'region':'Kanto'}}),_travel_map_allowed=lambda m:valid,_travel_profile=lambda m:{'q90':q90},_party_level=lambda b:level,travel_safe_margin=safe,travel_loss_retreats=losses_limit,travel_retreat_dwell=retreat,travel_min_dwell=dwell,travel_progress_margin=progress,travel_map_win_target=target)
        expected=scope['_travel_reason'](obj,{'state':{'map':'m'}},now)
        rows.append(['T',int(valid),level,q90,losses,wins,now,entered,due,losses_limit,safe,progress,target,dwell,retreat,reasons[expected]])
    for case in range(300):
        n=rng.randrange(129);configured=rng.randint(1,32);residents=rng.randrange(40)
        obj=types.SimpleNamespace(c=types.SimpleNamespace(maps={'m':{'id':'m'}}),_travel_map_allowed=lambda m:True,_training_points=lambda m:list(range(n)),map_resident_floor=configured,by_map={'m':list(range(residents))})
        bind(obj,'_resident_floor');floor=scope['_resident_floor'](obj,'m');rows.append(['F',configured,n,floor])
        for reason in ['repair','unsafe','retreat','progress','routine']:
            expected=scope['_can_depart_map'](obj,{'state':{'map':'m'}},reason);rows.append(['D',reasons[reason],residents,floor,int(expected)])
    for case in range(300):
        ident=rng.randint(1,5000);count=rng.choice([0,rng.randrange(10000),2147483647]);low=rng.randint(60,500);high=rng.randint(low,2000)
        obj=types.SimpleNamespace(travel_min_seconds=low,travel_max_seconds=high)
        expected=scope['_travel_delay'](obj,{'id':ident,'personality':{'travelCount':count}})
        rows.append(['L',ident,count,low,high,expected])
    return {'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'source':'Server/nxt/ai_trainers.py','rows':rows}

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--refresh-baseline',type=Path);args=parser.parse_args()
    if args.refresh_baseline:REFERENCE.write_text(json.dumps(fixtures(args.refresh_baseline),separators=(',',':'))+'\n')
    data=json.loads(REFERENCE.read_text());stdin='\n'.join(' '.join(map(str,row)) for row in data['rows'])+'\n'
    header=ROOT/'Source/PokemonNXTRuntime/Public/NXTRivalFieldRules.h';source=ROOT/'Tools/tests/test_rival_field.cpp'
    with tempfile.TemporaryDirectory(prefix='nxt-rival-field-') as directory:
        exe=Path(directory)/'rival_field'
        subprocess.run(['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(header.parent),str(source),'-o',str(exe)],check=True,timeout=60)
        result=json.loads(subprocess.check_output([str(exe)],input=stdin,text=True,timeout=60))
    result.update(scope='Actual portable cohort, spacing, movement-weight, travel and activity-page rules versus frozen standalone executions; Unreal runtime NOT RUN.',reference_cases=len(data['rows']),ubsan=True,sha256={str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in [header,source,REFERENCE]})
    (ROOT/'Docs/rival_field_test_results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result))
if __name__=='__main__':main()
