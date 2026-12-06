#!/usr/bin/env python3
"""Check actual native visual transforms against standalone timing/keyframes.
This does not render UMG or execute network-driven widget lifecycle.
"""
from pathlib import Path
import hashlib,json,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
header=root/'Source/PokemonNXTRuntime/Public/NXTBattleVisualRules.h'
with tempfile.TemporaryDirectory(prefix='nxt-battle-visual-') as temp:
    exe=Path(temp)/'rules'
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(header.parent),str(root/'Tools/tests/test_battle_visual.cpp'),'-o',str(exe)],check=True)
    result=subprocess.run([str(exe)],check=True,text=True,capture_output=True)
    print(result.stdout,end='')
    report={'status':'PASS','scope':'Actual portable battle presentation transforms/bounds with source keyframe expectations; no UMG rendering or native network widget lifecycle','checks':int(result.stdout.split()[0]),'ubsan':True,'header_sha256':hashlib.sha256(header.read_bytes()).hexdigest()}
    (root/'Docs/battle_visual_test_results.json').write_text(json.dumps(report,indent=2)+'\n')
