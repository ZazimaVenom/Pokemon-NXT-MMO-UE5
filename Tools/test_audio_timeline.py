#!/usr/bin/env python3
"""Compile shipped timeline scheduler and compare original JS-generated plans.
Never claims Unreal component playback, panning DSP, cooking or rendered audio.
"""
import argparse,hashlib,json,math,pathlib,subprocess,tempfile,sys
ROOT=pathlib.Path(__file__).resolve().parents[1]
FIXTURE=ROOT/'Tools/tests/audio_timeline_reference.json'
CATALOG=ROOT/'SourceAssets/Data/audio_catalog.json'
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def refresh(baseline):
 script=baseline/'Client/app/audio.js';beats=baseline/'Client/app/battle_timing.js'
 runner=r'''import fs from 'node:fs';
const [sourcePath,beatPath,catalogPath]=process.argv.slice(2);
const source=fs.readFileSync(sourcePath,'utf8').replace("import {battleBeat} from './battle_timing.js';",fs.readFileSync(beatPath,'utf8').replaceAll('export ',''));
const {GameAudio}=await import('data:text/javascript;base64,'+Buffer.from(source).toString('base64'));
const catalog=JSON.parse(fs.readFileSync(catalogPath,'utf8')),cases=[];
for(const [region,moves] of Object.entries(catalog.moveSounds))for(const [move,definition] of Object.entries(moves))for(const opponent of [false,true]){
 const audio=new GameAudio();audio._catalog=catalog;audio._region=region;audio._battle={you:{species:'fr_25'},opponent:{species:'fr_150'}};audio._battleID='fixture';audio._epoch=0;audio._moveSerial=1;audio._drainSerial=0;audio._now=()=>0;
 let at=0;const expected=[];audio._queueLater=(fn,ms)=>{at=ms/1000;fn();};audio._effect=(clip,o)=>{expected.push({clip,at,pan:o.pan??0,rate:o.rate??1,gain:o.volume??1,noteOff:o.noteOff??-1,release:o.release??.01,isCry:o.channel==='cries'});};
 const attacker=opponent?'fr_150':'fr_25',defender=opponent?'fr_25':'fr_150';
 audio._scheduleMove(definition,{event:{cue:'move',source:region,move,species:attacker,side:opponent?'opponent':'you'},scope:'battle',epoch:0,battleID:'fixture'},0);
 cases.push({id:region+'/'+move+'/'+(opponent?'opponent':'you'),region,move,opponent,attacker,defender,expected});
}
console.log(JSON.stringify(cases));'''
 with tempfile.TemporaryDirectory() as tmp:
  run=pathlib.Path(tmp)/'reference.mjs';run.write_text(runner)
  result=subprocess.run(['node',str(run),str(script),str(beats),str(CATALOG)],capture_output=True,text=True,check=True,timeout=60)
 fixture={'reference':'Executed original GameAudio._scheduleMove; mocked audio device/timers capture requested playback plan','source_hashes':{'audio.js':sha(script),'battle_timing.js':sha(beats)},'catalog_sha256':sha(CATALOG),'cases':json.loads(result.stdout)}
 FIXTURE.write_text(json.dumps(fixture,separators=(',',':'))+'\n');print('Refreshed',len(fixture['cases']),'original audio plans')
def quote(s):return json.dumps(s,ensure_ascii=False)
def number(value,default):
 return value if isinstance(value,(int,float)) and math.isfinite(value) else default
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--refresh-baseline',type=pathlib.Path);args=p.parse_args()
 if args.refresh_baseline:refresh(args.refresh_baseline)
 f=json.loads(FIXTURE.read_text());catalog=json.loads(CATALOG.read_text());assert sha(CATALOG)==f['catalog_sha256'],'Catalog differs from frozen original reference'
 rows=[]
 rows.append(str(len(catalog['clips'])))
 for k,v in catalog['clips'].items():rows.append(f'{quote(k)} {v.get("duration") or 1}')
 for kind in ('cries','reverseCries'):
  rows.append(str(len(catalog[kind])))
  for k,v in catalog[kind].items():rows.append(f'{quote(k)} {quote(v)}')
 rows.append(str(len(f['cases'])))
 for case in f['cases']:
  m=catalog['moveSounds'][case['region']][case['move']];rows.append(f'{quote(case["id"])} {int(case["opponent"])} {quote(case["attacker"])} {quote(case["defender"])} {len(m.get("events",[]))} {len(m.get("cries",[]))}')
  for e in m.get('events',[]):rows.append(f'{quote(e.get("clip",""))} {number(e.get("delaySeconds"),0)} {number(e.get("pan"),0)} {number(e.get("intervalSeconds"),1/60)} {int(e.get("repeat") or 1)}')
  for c in m.get('cries',[]):rows.append(' '.join(map(str,[number(c.get('delaySeconds'),0),number(c.get('playbackRate',c.get('rate')),1),number(c.get('noteOffSeconds'),-1),number(c.get('releaseCoefficient'),200),number(c.get('minimumStartDelaySeconds'),0),number(c.get('gain',c.get('volume')),1),number(c.get('intervalSeconds'),.2),int(c.get('repeat') or 1),int(c.get('side')=='defender'),int(bool(c.get('reverse'))),int(bool(c.get('afterPreviousCry')))])))
 with tempfile.TemporaryDirectory(prefix='nxt-audio-') as t:
  t=pathlib.Path(t);binary=t/'timeline';build=subprocess.run(['g++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(ROOT/'Source/PokemonNXTRuntime/Public'),str(ROOT/'Tools/tests/audio_timeline_harness.cpp'),'-o',str(binary)],text=True,capture_output=True,timeout=90)
  if build.returncode:print(build.stderr);return build.returncode
  result=subprocess.run([str(binary)],input='\n'.join(rows)+'\n',text=True,capture_output=True,timeout=30)
  if result.returncode:print(result.stderr);return result.returncode
  actual={r['id']:r['sounds'] for r in map(json.loads,result.stdout.splitlines())};failures=[]
  for c in f['cases']:
   got=actual.get(c['id']);want=c['expected']
   if got is None or len(got)!=len(want):failures.append({'id':c['id'],'expected':want,'actual':got});continue
   for i,(a,b) in enumerate(zip(want,got)):
    bad={k:[a[k],b.get(k)] for k in a if (abs(a[k]-b.get(k,1e100))>1e-9 if isinstance(a[k],(int,float)) and not isinstance(a[k],bool) else a[k]!=b.get(k))}
    if bad:failures.append({'id':c['id'],'index':i,'differences':bad});break
  report={'status':'FAIL' if failures else 'PASS','scope':'Compiled actual portable scheduling arithmetic against executed original JS; no Unreal playback/DSP/cook claim','cases':len(f['cases']),'passed':len(f['cases'])-len(failures),'scheduled_sounds':sum(len(c['expected']) for c in f['cases']),'ubsan':True,'header_sha256':sha(ROOT/'Source/PokemonNXTRuntime/Public/NXTAudioTimeline.h'),'fixture_sha256':sha(FIXTURE),'original_source_hashes':f['source_hashes'],'failures':failures}
  (ROOT/'Docs/audio_timeline_test_results.json').write_text(json.dumps(report,indent=2)+'\n');print(f"{report['passed']}/{report['cases']} original move audio plans matched; {report['scheduled_sounds']} scheduled sounds.")
  for failure in failures[:5]:print(failure)
  return bool(failures)
if __name__=='__main__':sys.exit(main())
