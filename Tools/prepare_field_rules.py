#!/usr/bin/env python3
"""Export the supplied baseline's approved gift rules for the native runtime.
Development only. Packaged hosts never import or execute Python modules.
"""
import argparse
import json
from pathlib import Path
import sys
import types


def export(baseline: Path, plugin: Path):
    sys.dont_write_bytecode = True
    sys.path.insert(0,str(baseline/'Server'))
    from nxt import kanto_gifts
    world = json.loads((baseline/'Server/data/world.json').read_text())
    content = types.SimpleNamespace(data=world,items=world['items'],species=world['species'],maps=world['maps'])
    result = {'format':1,'sourceVersion':world['version'],'gifts':kanto_gifts.definitions(content)}
    payload=json.dumps(result,ensure_ascii=True,separators=(',',':'))
    for directory in ('Content/Data','SourceAssets/Data'):
        target=plugin/directory/'field_rules.json'
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_text(payload)
    return len(result['gifts'])

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('baseline',type=Path)
    p.add_argument('--plugin',type=Path,default=Path(__file__).resolve().parents[1])
    a=p.parse_args()
    print('Exported',export(a.baseline.resolve(),a.plugin.resolve()),'approved source gifts')
