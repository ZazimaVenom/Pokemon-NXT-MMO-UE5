#!/usr/bin/env python3
"""Compare the shipped C++ battle implementation with immutable baseline fixtures.

--refresh-baseline PATH regenerates expectations by running the supplied original
Python Battle implementation (no server/network). Normal verification does not
need the legacy source. This compiles NXTNativeBattle.cpp itself, not a mirror.
Unreal adaptation, RPCs, UHT, UI and packaged multiplayer remain separate gates.
"""
from __future__ import annotations
import argparse, copy, hashlib, json, os, pathlib, shutil, subprocess, sys, tempfile, time
ROOT=pathlib.Path(__file__).resolve().parents[1]
TESTS=ROOT/'Tools/tests'
FIXTURES=TESTS/'native_battle_reference.json'

def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def qq(s):return json.dumps(s,ensure_ascii=False)
def array(v):return '{'+','.join(map(str,v))+'}'

class ScriptedRandom:
 def __init__(self,bounded=1,scalar=.75):self.bounded=bounded;self.scalar=scalar
 def randrange(self,n):return self.bounded%n
 def randint(self,a,b):return a+self.randrange(b-a+1)
 def random(self):return self.scalar
 def choice(self,seq):return seq[self.randrange(len(seq))]

def definitions(world):
 out=[]
 for mid in sorted(map(int,world['moves'])):
  for bounded,scalar,label in [(1,.75,'ordinary'),(0,0.,'secondary')]:
   out.append(dict(id=f'move_{mid}_{label}',moves=[[mid],[150]],actions=[[0,0],[0,0]],bounded=bounded,scalar=scalar,roomy=True))
 def add(name,moves,actions,**kw):out.append(dict(id=name,moves=moves,actions=actions,roomy=True,**kw))
 add('protect_blocks_hit',[[33],[182]],[[0,0],[0,0],[0,0]])
 add('substitute_absorbs_status',[[164,33],[92,33]],[[0,0],[1,0],[1,1]])
 add('toxic_residual_scales',[[92,33],[150]],[[0,0],[1,0],[1,0],[1,0]],species=['fr_4','fr_7'])
 add('charge_then_electric',[[268,85],[150]],[[0,0],[1,0],[1,0]])
 add('rain_then_thunder',[[240,87],[150]],[[0,0],[1,0],[1,0]],bounded=0,scalar=0.)
 add('sun_then_solarbeam',[[241,76],[150]],[[0,0],[1,0],[1,0]])
 add('solarbeam_charge_cycle',[[76],[150]],[[0,0],[0,0],[0,0]])
 add('hyperbeam_recharge_cycle',[[63],[150]],[[0,0],[0,0],[0,0]])
 add('future_sight_delay',[[248,150],[150]],[[0,0],[1,0],[1,0],[1,0]])
 add('wish_delayed_heal',[[273,150],[150]],[[0,0],[1,0],[1,0]],hpFractions=[.5,1.])
 add('leech_seed_residual',[[73,150],[150]],[[0,0],[1,0],[1,0]],species=['fr_1','fr_7'],hpFractions=[.5,1.])
 add('curse_ghost',[[174,150],[150]],[[0,0],[1,0],[1,0]],species=['fr_92','fr_7'])
 add('curse_non_ghost',[[174],[150]],[[0,0],[0,0]])
 add('transform_changes_moves',[[144],[33,85,98,45]],[[0,0],[1,0]],species=['fr_132','fr_25'])
 add('mimic_copies_last_move',[[150,102],[33]],[[0,0],[1,0],[1,0]])
 add('disable_locks_last_move',[[150,50],[33,150]],[[0,0],[1,0],[0,0]])
 add('encore_locks_last_move',[[150,227],[33,150]],[[0,1],[1,0],[0,0]])
 add('perish_song_three_turns',[[195,150],[150]],[[0,0],[1,0],[1,0],[1,0]])
 add('rest_sleep_count',[[156,173],[150]],[[0,0],[1,0],[1,0],[1,0]],hpFractions=[.5,1.])
 add('belly_drum_cost_and_stage',[[187,33],[150]],[[0,0],[1,0]])
 add('screens_reduce_damage',[[115,33],[33]],[[0,0],[1,0],[1,0]])
 add('sandstorm_residual',[[201,150],[150]],[[0,0],[1,0],[1,0]])
 add('hail_residual',[[258,150],[150]],[[0,0],[1,0],[1,0]])
 add('yawn_sleep_delay',[[281,150],[150]],[[0,0],[1,0],[1,0]])
 add('rollout_damage_ramp',[[205],[150]],[[0,0]]*5)
 add('fury_cutter_damage_ramp',[[210],[150]],[[0,0]]*5)
 add('pressure_two_pp',[[33],[150]],[[0,0]],species=['fr_4','fr_150'])
 add('thunder_wave_ground_immunity',[[86],[150]],[[0,0]],species=['fr_4','fr_27'])
 add('poison_steel_immunity',[[92],[150]],[[0,0]],species=['fr_4','fr_81'])
 add('willowisp_fire_immunity',[[261],[150]],[[0,0]],species=['fr_7','fr_4'])
 add('sleep_insomnia_immunity',[[95],[150]],[[0,0]],species=['fr_4','fr_163'])
 add('ability_water_absorb',[[57],[150]],[[0,0]],species=['fr_7','fr_134'],hpFractions=[1.,.5])
 add('ability_volt_absorb',[[85],[150]],[[0,0]],species=['fr_25','fr_135'],hpFractions=[1.,.5])
 add('ability_flash_fire',[[53],[150]],[[0,0]],species=['fr_4','fr_37'])
 add('ability_levitate',[[89],[150]],[[0,0]],species=['fr_4','fr_109'])
 add('ability_wonder_guard',[[33,52],[150]],[[0,0],[1,0]],species=['fr_4','fr_292'])
 reserve=[[dict(species='fr_7',moves=[33,150])],[]]
 add('switch_clears_stat_stages',[[14,150],[150]],[[0,0],[{'switch':1},0],[{'switch':0},0]],reserves=reserve)
 add('baton_pass_preserves_stages',[[14,226],[150]],[[0,0],[{'slot':1,'uidIndex':1},0],[0,0]],reserves=reserve)
 add('switch_clears_leech_seed',[[150],[73,150]],[[0,0],[{'switch':1},1],[{'switch':0},1],[0,1]],reserves=reserve,species=['fr_4','fr_1'])
 add('spikes_damage_on_entry',[[150],[191,150]],[[0,0],[{'switch':1},1]],reserves=reserve)
 add('mean_look_prevents_switch',[[150],[212]],[[0,0],[{'switch':1},0]],reserves=reserve)
 for terrain in ['grass','long_grass','sand','underwater','water','pond','mountain','cave','building','plain']:
  add('nature_power_'+terrain,[[267],[150]],[[0,0]],terrain=terrain)
  add('secret_power_'+terrain,[[290],[150]],[[0,0]],terrain=terrain,bounded=0,scalar=0.)
  add('camouflage_'+terrain,[[293],[150]],[[0,0]],terrain=terrain)
 for code in [133,134,135,136,137,138,139,140,141,142,179,180,183,185,186,187,196,198,200,219]:
  key=next((k for k,v in world['items'].items() if v.get('source')=='kanto' and v.get('sourceId')==code),None)
  if key:add('held_'+str(code),[[33],[33]],[[0,0],[0,0]],held=[key,''],hpFractions=[.4,1.])
 for key in ['pokeball','greatball','ultraball','masterball','premierball','luxuryball','timerball','netball','nestball','repeatball','diveball']:
  if key not in world['items']:continue
  for roll,label in [(0,'catch'),(65535,'fail')]:
   add('capture_'+key+'_'+label,[[33],[150]],[[{'capture':key},0]],kind='wild',items=[{key:2},{}],bounded=roll,scalar=.75,hpFractions=[1.,.25],levels=[50,10],caughtSpecies=[['fr_7'],[]],terrain='underwater' if key=='diveball' else 'plain')
 for key,conditions in [('potion',{'hpFractions':[.5,1.]}),('potion',{}),('fullrestore',{'hpFractions':[.5,1.],'status':['poison','']}),('fr_ether',{'ppZero':True}),('fr_xattack',{}),('fr_guardspec',{}),('fr_direhit',{}),('rarecandy',{})]:
  if key in world['items']:add('item_'+key+('_effect' if conditions else '_nochange'),[[33],[150]],[[{'item':key,'index':0,'slot':0},0]],kind='wild',items=[{key:2},{}],**conditions)
 add('audio_shiny_sendout',[[33],[150]],[[0,0]],varieties=['shiny','mystic'])
 add('audio_duel_concession',[[33],[150]],[[{'kind':'run'},0]])
 add('audio_tera_stat_change',[[33],[150]],[[{'tera':True,'slot':0},0]],kind='wild',items=[{'teraorb':1},{}])
 add('audio_safari_capture',[[33],[150]],[[{'capture':'fr_safariball'},{'kind':'safari_flee'}]],kind='wild',terrain='safari',items=[{'fr_safariball':30},{}],bounded=0)
 add('audio_safari_fail',[[33],[150]],[[{'capture':'fr_safariball'},{'kind':'safari_watch'}]],kind='wild',terrain='safari',items=[{'fr_safariball':30},{}],bounded=65535)
 add('audio_safari_escape',[[33],[150]],[[{'kind':'run'},{'kind':'safari_watch'}]],kind='wild',terrain='safari',items=[{'fr_safariball':30},{}],bounded=65535)
 return out

def baseline_snapshot(b):
 def mon(m):
  return dict(uid=m['uid'],species=m['species'],hp=m['hp'],status=m['status'],sleep=m.get('sleep',0),held=b.item_system.held_key(m) or '',moves=[[s['id'],s['pp'],s.get('ppUps',0)] for s in m['moves']],effectiveMoves=[[s['id'],s['pp'],s.get('ppUps',0)] for s in b._moves(m)],stages=b.tiers(m),types=b.types(m),ability=b.ability(m))
 caught=None if b.caught is None else {k:b.caught.get(k) for k in ['species','hp','status','friendship','captureBall']}
 multipliers={k:b.item_system.multiplier(k,b,0) for k in b.items[0] if b.item_system.rule(k).get('effect')=='capture'}
 audio=[dict(sequence=i,side=e.get("side",-1),cue=e["cue"],text={k:v for k,v in e.items() if k not in {"id","source","side","cue"} and isinstance(v,str)},numbers={k:float(v) for k,v in e.items() if k not in {"id","source","side","cue"} and isinstance(v,(int,float))}) for i,e in enumerate(b.audio_events)]
 return copy.deepcopy(dict(turn=b.turn,ended=b.ended,winner=-1 if b.winner is None else b.winner,active=b.active,weather=b.weather,weatherTurns=b.weather_turns,sides=[[s[k] for k in ['reflect','lightScreen','safeguard','mist','spikes']] for s in b.side],rosters=[[mon(m) for m in roster] for roster in b.rosters],usable=[b.usable(b.mon(s)) for s in (0,1)],future=[[d['turns'],d['targetSide'],d['sourceSide'],d['damage'],d['move']['id']] for d in b.future],wishes=[[d['turns'],d['side'],d['amount']] for d in b.wishes],items=b.items,caught=caught,multipliers=multipliers,audioRevision=b.audio_revision,audio=audio))

def refresh(path):
 sys.path.insert(0,str(path/'Server'))
 from nxt.content import Content
 from nxt.combat import Battle
 from nxt.security import RequestError
 world_path=path/'Server/data/world.json'
 world=json.loads(world_path.read_text())
 base=Content(world_path);cases=[]
 for spec in definitions(world):
  c=copy.copy(base);c.species={k:dict(v,baseStats=v["baseStats"][:]) for k,v in base.species.items()};c.rng=ScriptedRandom(spec.get('bounded',1),spec.get('scalar',.75))
  if spec.get('roomy'):
   for s in c.species.values():s['baseStats'][0]=255
  teams=[]
  for side in (0,1):
   species=spec.get('species',['fr_4','fr_7'])[side]
   m=c.new_mon(species,spec.get('levels',[50,50])[side],'Test');m.update(uid=f'side{side}_lead',ivs=[15]*6,evs=[0]*6,nature=0,personality=1,abilitySlot=0,heldItemId=0,heldItemSource='kanto',friendship=70,status=spec.get('status',['',''])[side])
   m['variety']=spec.get('varieties',['normal','normal'])[side]
   m['moves']=[dict(id=mid,pp=c.moves[str(mid)]['pp']) for mid in spec['moves'][side]]
   if side==0 and spec.get('ppZero'):m['moves'][0]['pp']=0
   held=spec.get('held',['',''])[side]
   if held:m['heldItemId']=c.items[held]['sourceId'];m['heldItemSource']=c.items[held].get('source','kanto')
   m['hp']=max(1,int(c.stats(m)[0]*spec.get('hpFractions',[1.,1.])[side]));roster=[m]
   for index,definition in enumerate(spec.get('reserves',[[],[]])[side],1):
    q=c.new_mon(definition['species'],50,'Test');q.update(uid=f'side{side}_reserve{index}',ivs=[15]*6,evs=[0]*6,nature=0,personality=1,abilitySlot=0,heldItemId=0,heldItemSource='kanto',friendship=70)
    q['moves']=[dict(id=mid,pp=c.moves[str(mid)]['pp']) for mid in definition['moves']];q['hp']=c.stats(q)[0];roster.append(q)
   teams.append(roster)
  b=Battle(c,spec.get('kind','duel'),[1,2 if spec.get('kind','duel')=='duel' else None],['One','Two'],teams,spec.get('items',[{},{}]),terrain=spec.get('terrain','plain'))
  for side,ids in enumerate(spec.get('caughtSpecies',[[],[]])):b.caught_species[side].update(ids)
  states=[baseline_snapshot(b)];errors=[]
  for turn,slots in enumerate(spec['actions']):
   if b.ended:break
   good=True
   for side,slot in enumerate(slots):
    if side in b.choice or (side==1 and b.kind!='duel'):continue
    if isinstance(slot,int):action=dict(action='attack',slot=slot)
    elif 'kind' in slot:action=dict(action=slot['kind'])
    elif 'tera' in slot:action=dict(action='attack',slot=slot['slot'],tera=slot['tera'])
    elif 'switch' in slot:action=dict(action='switch',uid=teams[side][slot['switch']]['uid'])
    elif 'capture' in slot:action=dict(action='capture',item=slot['capture'])
    elif 'item' in slot:action=dict(action='item',item=slot['item'],uid=teams[side][slot['index']]['uid'],slot=slot['slot'])
    else:action=dict(action='attack',slot=slot['slot'],uid=teams[side][slot['uidIndex']]['uid'])
    try:b.choose(side,action)
    except RequestError:errors.append(f'choose:{turn}:{side}');good=False;break
   if not good:break
   b.resolve();states.append(baseline_snapshot(b))
  cases.append(dict(spec=spec,teams=teams,expected=dict(id=spec['id'],states=states,errors=errors)))
 source_files=['combat.py','content.py','items.py','growth.py','varieties.py']
 fixture=dict(schema=1,reference='Original Pokemon NXT 0.6.12-alpha Python Battle, deterministic bounded/scalar RNG',baseline_hashes={x:sha(path/'Server/nxt'/x) for x in source_files},world_sha256=sha(world_path),cases=cases)
 TESTS.mkdir(exist_ok=True);FIXTURES.write_text(json.dumps(fixture,ensure_ascii=False,separators=(',',':'))+'\n')
 print(f'Generated {len(cases)} baseline cases in {FIXTURES}')

def emit_rule(prefix,rule,lines):
 for key,value in rule.items():
  if isinstance(value,(int,float)):lines.append(f'{prefix}.numbers[{qq(key)}]={str(float(value))};')
  elif isinstance(value,str):lines.append(f'{prefix}.text[{qq(key)}]={qq(value)};')
  elif isinstance(value,list) and all(isinstance(x,str) for x in value):lines.append(f'{prefix}.lists[{qq(key)}]={{'+','.join(qq(x) for x in value)+'};')
  elif isinstance(value,list) and len(value)==2 and all(isinstance(x,int) for x in value):lines.append(f'{prefix}.ratios[{qq(key)}]={array(value)};')

def generate_cpp(world,fixtures):
 lines=[];database_parts=[];database_records=0
 def database_record():
  nonlocal database_records
  if database_records%40==0:
   if database_parts:lines.append('}')
   name=f'FillDatabase{len(database_parts)}';database_parts.append(name);lines.append(f'void {name}(Database& db){{')
  database_records+=1
 used_species={m['species'] for case in fixtures['cases'] for roster in case['teams'] for m in roster}
 used_items={key for case in fixtures['cases'] for key in case['spec'].get('held',[]) if key}|{key for case in fixtures['cases'] for items in case['spec'].get('items',[]) for key in items}
 fields=['id','effect','power','type','accuracy','pp','chance','target','priority','flags','category']
 for key,m in world['moves'].items():
  database_record()
  p=f'db.moves[{key}]';lines.append('{auto& m='+p+';')
  for field in fields:lines.append(f'm.{field}={int(m.get(field,0))};')
  lines.append(f'm.name={qq(m["name"])};m.source={qq(m.get("source","kanto"))};m.sourceId={m.get("sourceMoveId",m["id"])};}}')
 for key,s in world['species'].items():
  if key not in used_species:continue
  database_record()
  lines.append(f'{{auto& s=db.species[{qq(key)}];s.name={qq(s["name"])};s.base={array(s["baseStats"])};s.types={array(s["types"])};s.abilities={array(s.get("abilities",[0,0]))};')
  for target,source,default in [('catchRate','catchRate',45),('baseExperience','baseExperience',50),('growth','growth',0),('genderRatio','genderRatio',255),('friendship','baseFriendship',70),('weight','weightHectograms',0),('safariFleeRate','safariFleeRate',0),('nationalDex','nationalDex',s.get('dexNumber',-1))]:lines.append(f's.{target}={s.get(source,default)};')
  lines.append('}')
 for key,item in world['items'].items():
  if key not in used_items:continue
  database_record()
  lines.append(f'{{auto& i=db.items[{qq(key)}];i.key={qq(key)};i.name={qq(item["name"])};i.legacy={item.get("sourceId",0)};')
  emit_rule('i.rule',item.get('mechanics',{}),lines);emit_rule('i.held',item.get('mechanics',{}).get('held',{}),lines);lines.append('}')
 lines.append('}');lines.append('Database BuildDatabase(){Database db;'+''.join(name+'(db);' for name in database_parts)+'return db;}')
 case_parts=[]
 for index_case,case in enumerate(fixtures['cases']):
  if index_case%10==0:
   if case_parts:lines.append('}')
   name=f'FillCases{len(case_parts)}';case_parts.append(name);lines.append(f'void {name}(std::vector<TestCase>& out){{')
  s=case['spec'];lines.append('{TestCase t;')
  lines.append(f't.id={qq(s["id"])};t.roomy={str(s.get("roomy",False)).lower()};t.bounded={s.get("bounded",1)};t.scalar={s.get("scalar",.75)};t.kind={qq(s.get("kind","duel"))};t.terrain={qq(s.get("terrain","plain"))};')
  for side,items in enumerate(s.get('items',[{},{}])):
   for key,count in items.items():lines.append(f't.items[{side}][{qq(key)}]={count};')
  for side,ids in enumerate(s.get('caughtSpecies',[[],[]])):
   for key in ids:lines.append(f't.caughtSpecies[{side}].insert({qq(key)});')
  for side,roster in enumerate(case['teams']):
   for index,m in enumerate(roster):
    lines.append('{Creature c;')
    for field,source in [('uid','uid'),('species','species'),('status','status'),('variety','variety')]:lines.append(f'c.{field}={qq(m.get(source,""))};')
    for field,source,default in [('level','level',50),('hp','hp',1),('sleep','sleep',0),('friendship','friendship',70),('nature','nature',0),('abilitySlot','abilitySlot',0),('personality','personality',1)]:lines.append(f'c.{field}={m.get(source,default)};')
    held=s.get('held',['',''])[side] if index==0 else '';lines.append(f'c.held={qq(held)};c.iv={array(m["ivs"])};c.ev={array(m.get("evs",[0]*6))};')
    for slot in m['moves']:lines.append(f'c.moves.push_back(Slot{{{slot["id"]},{slot["pp"]},{slot.get("ppUps",0)}}});')
    lines.append(f't.teams[{side}].push_back(c);}}')
  for slots in s['actions']:
   lines.append('{std::array<Action,2> a;')
   for side,slot in enumerate(slots):
    if isinstance(slot,int):lines.append(f'a[{side}].slot={slot};')
    elif 'kind' in slot:lines.append(f'a[{side}].kind={qq(slot["kind"])};')
    elif 'tera' in slot:lines.append(f'a[{side}].slot={slot["slot"]};a[{side}].tera=true;')
    elif 'switch' in slot:lines.append(f'a[{side}].kind="switch";a[{side}].uid={qq(case["teams"][side][slot["switch"]]["uid"])};a[{side}].index={slot["switch"]};')
    elif 'capture' in slot:lines.append(f'a[{side}].kind="capture";a[{side}].item={qq(slot["capture"])};')
    elif 'item' in slot:lines.append(f'a[{side}].kind="item";a[{side}].item={qq(slot["item"])};a[{side}].index={slot["index"]};a[{side}].slot={slot["slot"]};')
    else:lines.append(f'a[{side}].slot={slot["slot"]};a[{side}].uid={qq(case["teams"][side][slot["uidIndex"]]["uid"])};')
   lines.append('t.actions.push_back(a);}')
  lines.append('out.push_back(t);}')
 if case_parts:lines.append('}')
 lines.append('std::vector<TestCase> BuildCases(){std::vector<TestCase> out;'+''.join(name+'(out);' for name in case_parts)+'return out;}')
 return '\n'.join(lines)

def differences(a,b,path=''):
 if isinstance(a,(int,float)) and not isinstance(a,bool) and isinstance(b,(int,float)) and not isinstance(b,bool):return [] if abs(a-b)<=1e-12 else [(path,a,b)]
 if type(a)!=type(b):return [(path,a,b)]
 if isinstance(a,dict):
  out=[]
  for k in sorted(a.keys()|b.keys()):out+=differences(a.get(k),b.get(k),path+'.'+k)
  return out
 if isinstance(a,list):
  if len(a)!=len(b):return [(path+'.length',len(a),len(b))]
  return sum((differences(x,y,f'{path}[{i}]') for i,(x,y) in enumerate(zip(a,b))),[])
 return [] if a==b else [(path,a,b)]

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--refresh-baseline',type=pathlib.Path);p.add_argument('--report',type=pathlib.Path,default=ROOT/'Docs/native_battle_test_results.json');p.add_argument('--compiler',default='g++');p.add_argument('--filter',default='');p.add_argument('--no-sanitize',action='store_true');args=p.parse_args()
 if args.refresh_baseline:refresh(args.refresh_baseline)
 fixtures=json.loads(FIXTURES.read_text());world_path=ROOT/'SourceAssets/Data/world.json'
 if sha(world_path)!=fixtures['world_sha256']:raise SystemExit('World data hash differs from the original fixture source; review before refresh.')
 world=json.loads(world_path.read_text());fixtures['cases']=[c for c in fixtures['cases'] if args.filter in c['spec']['id']]
 if not fixtures['cases']:raise SystemExit('No behavioral fixtures matched; no validation was performed.')
 with tempfile.TemporaryDirectory(prefix='nxt-native-battle-') as temp:
  temp=pathlib.Path(temp);(temp/'native_battle_cases.inc').write_text(generate_cpp(world,fixtures));binary=temp/'battle_test'
  cmd=[args.compiler,'-std=c++17','-O0','-g','-Wall','-Wextra','-Wpedantic']
  if not args.no_sanitize:cmd+=['-fsanitize=undefined','-fno-sanitize-recover=all']
  cmd+=['-I',str(ROOT/'Source/PokemonNXTRuntime/Public'),'-I',str(temp),str(TESTS/'native_battle_harness.cpp'),str(ROOT/'Source/PokemonNXTRuntime/Private/NXTNativeBattle.cpp'),'-o',str(binary)]
  build=subprocess.run(cmd,text=True,capture_output=True,timeout=180)
  if build.returncode:print(build.stderr);raise SystemExit(build.returncode)
  run=subprocess.run([str(binary)],text=True,capture_output=True,timeout=180)
  if run.stderr:print(run.stderr,file=sys.stderr)
  actual={x['id']:x for x in map(json.loads,run.stdout.splitlines())};failures=[];passed=0
  for case in fixtures['cases']:
   expected=case['expected'];found=actual.get(expected['id']);diff=differences(expected,found)
   if diff:failures.append(dict(id=expected['id'],differences=[dict(path=p,expected=a,actual=b) for p,a,b in diff[:30]]))
   else:passed+=1
  report=dict(status='PASS' if not failures and not run.returncode else 'FAIL',scope='Real portable NXTNativeBattle.cpp against original Python outcomes; no Unreal compile/RPC/UI claim',cases=len(fixtures['cases']),passed=passed,failed=len(failures),native_exit_code=run.returncode,cpp_sha256=sha(ROOT/'Source/PokemonNXTRuntime/Private/NXTNativeBattle.cpp'),header_sha256=sha(ROOT/'Source/PokemonNXTRuntime/Public/NXTNativeBattle.h'),state_snapshots=sum(len(c['expected']['states']) for c in fixtures['cases']),audio_events=sum(len(s['audio']) for c in fixtures['cases'] for s in c['expected']['states']),audio_cues=sorted({e['cue'] for c in fixtures['cases'] for s in c['expected']['states'] for e in s['audio']}),fixture_sha256=sha(FIXTURES),baseline_hashes=fixtures['baseline_hashes'],ubsan=not args.no_sanitize,compile_warnings=build.stderr,failures=failures)
  args.report.parent.mkdir(exist_ok=True,parents=True);args.report.write_text(json.dumps(report,indent=2)+'\n')
  print(f'{passed}/{len(fixtures["cases"])} behavioral fixtures passed; {len(failures)} failed. Report: {args.report}')
  for f in failures[:12]:print(f['id'],f['differences'][:2])
  return 1 if failures or run.returncode else 0
if __name__=='__main__':sys.exit(main())
