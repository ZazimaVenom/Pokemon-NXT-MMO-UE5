#!/usr/bin/env python3
"""Execute the actual portable ranking/counter policies, without Unreal."""
from pathlib import Path
import hashlib
import json
import platform
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
compiler = shutil.which('g++') or shutil.which('clang++')
if not compiler:
    raise SystemExit('A C++17 compiler is required.')
source = root / 'Tools/tests/test_ranking_rules.cpp'
header = root / 'Source/PokemonNXTRuntime/Public/NXTRankingRules.h'
with tempfile.TemporaryDirectory() as temp:
    executable = Path(temp) / 'rankings'
    subprocess.run([compiler, '-std=c++17', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=undefined', '-fno-sanitize-recover=all',
                    '-I', str(header.parent), str(source), '-o', str(executable)], check=True)
    result = subprocess.check_output([str(executable)], text=True).strip()
    print(result)
report = {'status': 'PASS', 'cases': int(result.split()[0]), 'scope':
          'Actual portable C++ ranking, counters, page and cache-observation policy under UBSan; no Unreal execution.',
          'platform': platform.system(), 'sha256': {
              str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
              for path in (header, source)}}
(root / 'Docs/ranking_rules_test_results.json').write_text(json.dumps(report, indent=2) + '\n')
