#!/usr/bin/env python3
"""Compile the actual native console parser/registry with failure and boundary cases.
Does not execute Unreal administration or SaveGame mutations.
"""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
compiler=shutil.which('g++') or shutil.which('clang++')
if not compiler: raise SystemExit('A C++17 compiler is required.')
with tempfile.TemporaryDirectory() as folder:
    exe=Path(folder)/'admin_rules'
    subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=undefined','-fno-sanitize-recover=undefined','-I',str(root/'Source/PokemonNXTRuntime/Public'),str(root/'Tools/tests/test_admin_rules.cpp'),'-o',str(exe)],check=True)
    result=subprocess.check_output([str(exe)],text=True)
    print(result.strip())
report={'status':'PASS','scope':'Production portable admin parser, registry and numeric bounds with GCC/UBSan. Unreal commands and native saves NOT RUN.','checks':int(result.split()[0]),'canonical_commands':81,'aliases':21,'sha256':{p:hashlib.sha256((root/p).read_bytes()).hexdigest() for p in ['Source/PokemonNXTRuntime/Public/NXTAdminRules.h','Tools/tests/test_admin_rules.cpp']}}
(root/'Docs/admin_rules_test_results.json').write_text(json.dumps(report,indent=2)+'\n')
