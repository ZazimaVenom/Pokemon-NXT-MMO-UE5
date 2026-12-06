#!/usr/bin/env python3
"""Execute the live screenshot pixel policy; does not render or execute Unreal."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
compiler=shutil.which('g++') or shutil.which('clang++')
if not compiler: raise SystemExit('A C++17 compiler is required.')
with tempfile.TemporaryDirectory() as directory:
    binary=Path(directory)/'scene_validation'
    subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined',
        '-fno-sanitize-recover=all','-I',str(root/'Source/PokemonNXTRuntime/Private'),
        str(root/'Tools/tests/test_scene_validation.cpp'),'-o',str(binary)],check=True)
    result=subprocess.run([str(binary)],check=True,capture_output=True,text=True)
    print(result.stdout,end='')
files=['Source/PokemonNXTRuntime/Private/NXTSceneValidation.h','Tools/tests/test_scene_validation.cpp']
report={'status':'PASS','checks':9,'ubsan':True,
    'scope':__doc__+' Checks reject black, uniform sky, grayscale placeholder, tiny avatar on black and undersized images; accepts varied colored terrain. No actual UE screenshot was produced here.',
    'sha256':{name:hashlib.sha256((root/name).read_bytes()).hexdigest() for name in files}}
(root/'Docs/scene_validation_test_results.json').write_text(json.dumps(report,indent=2)+'\n')
