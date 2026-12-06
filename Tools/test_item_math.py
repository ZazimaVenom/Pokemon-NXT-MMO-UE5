#!/usr/bin/env python3
"""Compile the shipped item arithmetic; compare independent 0.6.12 expectations.

Refresh fixtures with --refresh-baseline ORIGINAL_ROOT. This executes only the
original content/items/growth classes, never its server. Ordinary tests need
only Python and a C++17 compiler. This does not replace an Unreal build test.
"""
from __future__ import annotations
import argparse,collections,copy,hashlib,json,pathlib,random,shutil,subprocess,sys,tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
FIXTURE=ROOT/'Tools/tests/item_math_reference.json'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def refresh(baseline):
 sys.path.insert(0,str(baseline/'Server'))
 from nxt.content import Content
 from nxt.security import RequestError
 c=Content(baseline/'Server/data/world.json');c.rng=random.Random(61240);i=c.item_system;rows=[]
 # Every source move's PP against the source's exact upgrade semantics.
 for mid in sorted(map(int,c.moves)):
  for up in [-1,0,1,2,3,4]:rows.append(['pp',[c.moves[str(mid)]['pp'],up],c.pp_max({'id':mid,'ppUps':up})])
 # Positive/negative friendship deltas run the original held/Luxury modifiers.
 for current in [0,1,70,99,100,199,200,250,254,255]:
  for amount in [-20,-10,-5,0,1,2,3,5,10]:
   for bell in [0,1]:
    for luxury in [0,1]:
     mon=c.new_mon('fr_4',40);mon.update(friendship=current,heldItemId=184 if bell else 0,heldItemSource='kanto',captureBall='luxuryball' if luxury else 'pokeball');i.increase_friendship(mon,amount)
     rows.append(['friendship',[current,amount,bell,luxury],mon['friendship']])
 vitamin_keys={v['mechanics']['stat']:k for k,v in c.items.items() if v.get('mechanics',{}).get('effect')=='vitamin'}
 evsets=[[0]*6,[99,0,0,0,0,0],[100]*5+[0],[255,254,0,0,0,0],[85]*6,[252,252,4,0,0,0],[255,255,0,0,0,0]]
 for evs in evsets:
  for stat in range(6):
   mon=c.new_mon('fr_4',40);mon['evs']=evs[:];mon['hp']=c.stats(mon)[0];mon['heldItemId']=0
   try:changed,_=i.apply_mon(vitamin_keys[stat],mon,{});gain=changed['evs'][stat]-evs[stat]
   except RequestError:gain=0
   rows.append(['vitamin',evs+[stat],gain])
 # Awarding EVs calls ItemSystem.award_experience with an isolated source yield.
 enemy='__fixture_enemy';c.species[enemy]=copy.deepcopy(c.species['fr_4'])
 original_held=i.held
 for evs in evsets:
  for stat in range(6):
   for value in [0,1,2,3,4,7]:
    for multiplier in [1,2,4]:
     mon=c.new_mon('fr_4',40);mon['evs']=evs[:];mon['hp']=c.stats(mon)[0]
     c.species[enemy]['evYield']=[value if n==stat else 0 for n in range(6)]
     i.held=lambda _,m=multiplier:{'evMultiplier':m}
     i.award_experience(mon,enemy,1)
     rows.append(['effort',evs+[stat,value,multiplier],mon['evs'][stat]-evs[stat]])
 i.held=original_held
 # Original Growth.evolve supplies the approved cross-curve fraction migration.
 source,target='__fixture_source','__fixture_target'
 c.species[source]=copy.deepcopy(c.species['fr_4']);c.species[target]=copy.deepcopy(c.species['fr_4'])
 c.species[source]['learnset']=[];c.species[target]['learnset']=[]
 c.data['adventureRom']['evolutions'][source]=[dict(method='level',level=1,target=target,migrateGrowth=True)]
 for old in range(6):
  for new in range(6):
   if old==new:continue
   c.species[source]['growth']=old;c.species[target]['growth']=new
   for level in [1,5,15,16,36,50,68,98,99,100]:
    low,high=c.xp(level,old),c.xp(min(100,level+1),old);newlow,newhigh=c.xp(level,new),c.xp(min(100,level+1),new)
    for exp in sorted({low,low+max(0,(high-low)//2),max(low,high-1)}):
     mon=c.new_mon('fr_4',level);mon.update(species=source,exp=exp,heldItemId=0)
     state={'creatures':[mon],'items':{}};changed=c.growth.evolve(state,mon['uid'],target)['creatures'][0]
     rows.append(['migrate',[exp,low,high,newlow,newhigh],changed['exp']])
 # Original level-up and evolution preserve missing HP, including fainted state.
 for species in ['fr_1','fr_4','fr_7','fr_25','fr_132','fr_292','fr_150']:
  for level in [1,5,30,50,99]:
   template=c.new_mon(species,level);oldhp=c.stats(template)[0]
   for hp in sorted({0,1,max(1,oldhp//2),oldhp}):
    mon=copy.deepcopy(template);mon['hp']=hp;c.gain_xp(mon,c.xp(level+1,c.species[species]['growth'])-mon['exp']);newhp=c.stats(mon)[0]
    rows.append(['hp',[hp,oldhp,newhp],mon['hp']])
 data={'source_sha256':{f:sha(baseline/'Server/nxt'/f) for f in ['content.py','items.py','growth.py']},'scope':'Expected values executed from supplied original Python classes; no native implementation is used to generate expectations.','cases':rows}
 FIXTURE.parent.mkdir(parents=True,exist_ok=True);FIXTURE.write_text(json.dumps(data,separators=(',',':'))+'\n')

DRIVER=r'''
#include "NXTItemMath.h"
#include <iostream>
#include <string>
int main(){std::string op;while(std::cin>>op){int a,b,c,d,e,x,y;std::array<int,6> ev{};
 if(op=="pp"){std::cin>>a>>b;std::cout<<NXTItemMath::PPMaximum(a,b);}
 else if(op=="friendship"){std::cin>>a>>b>>c>>d;std::cout<<NXTItemMath::Friendship(a,b,c!=0,d!=0);}
 else if(op=="vitamin"){for(auto& v:ev)std::cin>>v;std::cin>>a;std::cout<<NXTItemMath::VitaminGain(ev,a);}
 else if(op=="effort"){for(auto& v:ev)std::cin>>v;std::cin>>a>>x>>y;std::cout<<NXTItemMath::EffortGain(ev,a,x,y);}
 else if(op=="migrate"){std::cin>>a>>b>>c>>d>>e;std::cout<<NXTItemMath::MigrateExperience(a,b,c,d,e);}
 else if(op=="hp"){std::cin>>a>>b>>c;std::cout<<NXTItemMath::PreservedHP(a,b,c);}
 else {return 2;}
 if(!std::cin){return 3;}
 std::cout<<'\n';}return 0;}
'''
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--refresh-baseline',type=pathlib.Path);p.add_argument('--baseline',type=pathlib.Path);p.add_argument('--compiler');args=p.parse_args()
 if args.refresh_baseline:refresh(args.refresh_baseline.resolve())
 fixture=json.loads(FIXTURE.read_text());header=ROOT/'Source/PokemonNXTRuntime/Public/NXTItemMath.h'
 if args.baseline:
  for name,digest in fixture['source_sha256'].items():
   if sha(args.baseline/'Server/nxt'/name)!=digest:raise SystemExit('Baseline source mismatch: '+name)
 compiler=args.compiler or shutil.which('g++') or shutil.which('clang++')
 if not compiler:raise SystemExit('C++17 compiler required; no test run.')
 cases=fixture['cases'];commands=''.join(op+' '+' '.join(map(str,values))+'\n' for op,values,expected in cases)
 with tempfile.TemporaryDirectory(prefix='nxt_items_') as tmp:
  work=pathlib.Path(tmp);(work/'driver.cpp').write_text(DRIVER)
  subprocess.run([compiler,'-std=c++17','-O2','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(header.parent),str(work/'driver.cpp'),'-o',str(work/'driver')],check=True,capture_output=True,text=True)
  output=subprocess.run([str(work/'driver')],input=commands,check=True,capture_output=True,text=True,timeout=30).stdout.splitlines()
 if len(output)!=len(cases):raise SystemExit('Incorrect result count.')
 failures=[dict(index=n,operation=op,args=values,expected=expected,actual=actual) for n,((op,values,expected),actual) in enumerate(zip(cases,output)) if int(actual)!=expected]
 report={'test':'Native item arithmetic compiled from shipped header','status':'failed' if failures else 'passed','scope':'Arithmetic only; Unreal adapter, UHT, network, UI and packaged runtime are not tested by this script.','compiler':subprocess.check_output([compiler,'--version'],text=True).splitlines()[0],'undefined_behavior_sanitizer':True,'case_counts':dict(collections.Counter(row[0] for row in cases)),'total_cases':len(cases),'reference_sha256':sha(FIXTURE),'header_sha256':sha(header),'baseline_source_sha256':fixture['source_sha256'],'failures':failures[:20]}
 dest=ROOT/'Docs/item_math_test_results.json';dest.parent.mkdir(parents=True,exist_ok=True);dest.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2));return bool(failures)
if __name__=='__main__':raise SystemExit(main())
