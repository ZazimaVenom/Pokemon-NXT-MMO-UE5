#!/usr/bin/env python3
"""Run actual shared administrative policy code; does not execute Unreal I/O."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
compiler = shutil.which('g++') or shutil.which('clang++')
if not compiler:
    raise SystemExit('A C++17 compiler is required.')
with tempfile.TemporaryDirectory() as directory:
    executable = Path(directory) / 'host_controls'
    subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=undefined',
                    '-fno-sanitize-recover=all', '-I', str(root / 'Source/PokemonNXTRuntime/Public'),
                    str(root / 'Tools/tests/test_host_controls.cpp'), '-o', str(executable)], check=True)
    output = subprocess.check_output([str(executable)], text=True).strip()
    print(output)
    count = int(output.split()[0])
files = ['Source/PokemonNXTRuntime/Public/NXTHostControlPolicy.h',
         'Source/PokemonNXTRuntime/Public/NXTAccountWritePolicy.h',
         'Tools/tests/test_host_controls.cpp']
report = {'status': 'PASS', 'checks': count,
          'scope': 'Actual shared C++ moderation, generation/revision guards, batch two-slot replay and intent-outcome policies under GCC/UBSan; no Unreal or native disk-fault execution.',
          'sha256': {name: hashlib.sha256((root/name).read_bytes()).hexdigest() for name in files}}
(root/'Docs/host_controls_test_results.json').write_text(json.dumps(report, indent=2)+'\n')
