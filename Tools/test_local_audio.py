#!/usr/bin/env python3
"""Compile actual local mixer rules; does not run Unreal audio or preferences I/O."""
from pathlib import Path
import hashlib,json,subprocess,tempfile
root=Path(__file__).resolve().parents[1]
header=root/'Source/PokemonNXTRuntime/Public/NXTLocalAudioRules.h'
with tempfile.TemporaryDirectory(prefix='nxt-local-audio-') as temp:
    exe=Path(temp)/'rules'
    subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(header.parent),str(root/'Tools/tests/test_local_audio.cpp'),'-o',str(exe)],check=True)
    result=subprocess.run([str(exe)],check=True,text=True,capture_output=True)
    print(result.stdout,end='')
    report={'status':'PASS','scope':'Actual portable local mixer gain rules; no Unreal audio playback or client preference filesystem execution','cases':int(result.stdout.split()[0]),'ubsan':True,'header_sha256':hashlib.sha256(header.read_bytes()).hexdigest()}
    (root/'Docs/local_audio_test_results.json').write_text(json.dumps(report,indent=2)+'\n')
