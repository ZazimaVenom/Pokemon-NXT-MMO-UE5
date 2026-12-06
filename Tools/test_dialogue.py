#!/usr/bin/env python3
"""Execute the shipped dialogue renderer against frozen original-source results.

Normal runs need only the plugin and GCC. --refresh-baseline PATH regenerates
fixtures by executing the original dialogue.py, never the native renderer.
This tests portable substitutions, not Unreal RPC/UI or JSON-adapter execution.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
from types import SimpleNamespace

ROOT=Path(__file__).resolve().parents[1]
FIXTURE=ROOT/'Tools/tests/dialogue_reference.json'

def refresh(baseline):
    source=baseline/'Server/nxt/dialogue.py'
    spec=importlib.util.spec_from_file_location('original_nxt_dialogue',source)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    world=json.loads((baseline/'Server/data/world.json').read_text())
    content=SimpleNamespace(data=world,species=world['species'])
    profiles=[('ShadowStar',[]),('Zoë_{RIVAL}',['fr_25','fr_1','fr_4','fr_7','fr_152','fr_155'])]
    cases=[]
    def append(mid,nid,entry,name,party):
        state={'party':[str(i) for i in range(len(party))], 'creatures':[{'uid':str(i),'species':s} for i,s in enumerate(party)]}
        text=entry['message'];folded=text.casefold()
        expected=module.render(content,state,name,mid,nid)
        cases.append({'map':mid,'source':entry.get('sourceRegion',mid.split('_',1)[0]),'player':name,'party':[world['species'][s]['name'] for s in party],'trade':('trade' in folded or 'looking for the pokémon' in folded or 'looking for the pokemon' in folded),'message':text,'expected':expected})
    for key,entry in sorted(world['npcDialogue']['entries'].items()):
        mid,nid=key.rsplit(':',1)
        for name,party in profiles:append(mid,int(nid),entry,name,party)
    for i,text in enumerate(['{PLAYER} {RIVAL} {KUN} {VERSION} {EVIL_TEAM} {EVIL_LEADER} {LEGENDARY} {EVIL_TEAM2} {EVIL_LEADER2} {LEGENDARY2}', '{NUMBER} {STRING} {STR_VAR_1} {STR_VAR_2} {STR_VAR_3}', 'trade {STR_VAR_1}', 'Looking for the Pokémon {STR_VAR_1}', 'LOOKING FOR THE POKEMON {STR_VAR_1}', '{LEAD_SPECIES} {PARTY_MON} {PARTY_MON_1} {PARTY_MON_2} {PARTY_MON_3} {PARTY_MON_4} {PARTY_MON_5} {PARTY_MON_6}', '{UNKNOWN} {PARTY_MON_0} {PARTY_MON_7} {lower} {} {{PLAYER}} {BROKEN']):
        for region in ['kanto','johto']:
            mid=region+'_fixture';entry={'message':text,'sourceRegion':region};content.data['npcDialogue']['entries'][f'{mid}:{i}']=entry
            for name,party in profiles:append(mid,i,entry,name,party)
    for mid,region in [('kanto_fixture','johto'),('other_fixture','other'),('kanto','kanto')]:
        entry={'message':'Hello {PLAYER}','sourceRegion':region};content.data['npcDialogue']['entries'][f'{mid}:99']=entry;append(mid,99,entry,'Trainer',[])
    result={'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'content_sha256':hashlib.sha256((baseline/'Server/data/world.json').read_bytes()).hexdigest(),'cases':cases}
    FIXTURE.write_text(json.dumps(result,ensure_ascii=False,separators=(',',':'))+'\n')

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--refresh-baseline',type=Path);args=parser.parse_args()
    if args.refresh_baseline:refresh(args.refresh_baseline.resolve())
    fixture=json.loads(FIXTURE.read_text());hextext=lambda value:value.encode().hex()
    with tempfile.TemporaryDirectory(prefix='nxt-dialogue-') as directory:
        temp=Path(directory);lines=[]
        for case in fixture['cases']:
            party=(case['party']+['']*6)[:6]
            values=[hextext(case['map']),hextext(case['source']),hextext(case['player']),'1' if case['trade'] else '0',*(hextext(p) for p in party),hextext(case['message']),'1' if case['expected'] is not None else '0',hextext(case['expected'] or '')]
            # std::getline keeps leading/middle empty fields; use a harmless
            # encoded placeholder only for absent expected data on rejected rows.
            if not values[-1]:values[-1]='20'
            lines.append('\t'.join(values))
        (temp/'cases.tsv').write_text('\n'.join(lines)+'\n')
        subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(ROOT/'Source/PokemonNXTRuntime/Public'),str(ROOT/'Tools/tests/dialogue_harness.cpp'),'-o',str(temp/'dialogue')],check=True)
        result=json.loads(subprocess.check_output([str(temp/'dialogue'),str(temp/'cases.tsv')],text=True))
    result.update({'status':'PASS','scope':'Actual portable dialogue substitution rules compared with original standalone render() outputs; Unreal adapter/RPC/UI not executed.','reference_cases':len(fixture['cases']),'sha256':{rel:hashlib.sha256((ROOT/rel).read_bytes()).hexdigest() for rel in ['Source/PokemonNXTRuntime/Public/NXTDialogueRules.h','Tools/tests/dialogue_harness.cpp','Tools/tests/dialogue_reference.json']}})
    (ROOT/'Docs/dialogue_test_results.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
if __name__=='__main__':main()
