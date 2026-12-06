#!/usr/bin/env python3
"""Compile and execute the actual native extension queue/policy, without Unreal."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
compiler=shutil.which('g++') or shutil.which('clang++')
if not compiler:raise SystemExit('A C++17 compiler is required.')
with tempfile.TemporaryDirectory() as directory:
    executable=Path(directory)/'extension_rules'
    subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined',
                    '-fno-sanitize-recover=all','-I',str(root/'Source/PokemonNXTRuntime/Public'),
                    str(root/'Tools/tests/test_extension_rules.cpp'),'-o',str(executable)],check=True)
    result=subprocess.check_output([str(executable)],text=True).strip()
    print(result)
files=['Source/PokemonNXTRuntime/Public/NXTExtensionRules.h','Tools/tests/test_extension_rules.cpp']
report={'status':'PASS','checks':int(result.split()[0]),
        'scope':'Actual portable C++ authority/mask/bounds rules and production queue: detached copies, FIFO, overflow, causal depth across ticks, nonrecursive dispatch and teardown cancellation under UBSan; no UHT, Blueprint loading or Unreal callback execution.',
        'sha256':{name:hashlib.sha256((root/name).read_bytes()).hexdigest() for name in files}}
(root/'Docs/extension_rules_test_results.json').write_text(json.dumps(report,indent=2)+'\n')
