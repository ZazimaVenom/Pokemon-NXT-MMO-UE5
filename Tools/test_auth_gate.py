#!/usr/bin/env python3
"""Run the actual portable content/peer-limit policy, without Unreal execution."""
from pathlib import Path
import hashlib
import json
import re
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
compiler=shutil.which('g++') or shutil.which('clang++')
if not compiler:
    raise SystemExit('A C++17 compiler is required.')
with tempfile.TemporaryDirectory() as directory:
    binary=Path(directory)/'auth_gate'
    subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined',
                    '-fno-sanitize-recover=all','-I',str(root/'Source/PokemonNXTRuntime/Public'),
                    str(root/'Tools/tests/test_auth_gate.cpp'),'-o',str(binary)],check=True)
    output=subprocess.check_output([str(binary)],text=True)
    print(output,end='')
count=int(re.match(r'(\d+) ',output).group(1))
files=['Source/PokemonNXTRuntime/Public/NXTAuthPolicy.h','Tools/tests/test_auth_gate.cpp']
report={'status':'PASS','checks':count,'scope':'Actual portable C++ host-console authority policy, content identity validation and bounded per-peer/global token-bucket rules under UBSan; no Unreal network, content stream hash or UHT execution.',
        'sha256':{name:hashlib.sha256((root/name).read_bytes()).hexdigest() for name in files}}
(root/'Docs/auth_gate_test_results.json').write_text(json.dumps(report,indent=2)+'\n')
