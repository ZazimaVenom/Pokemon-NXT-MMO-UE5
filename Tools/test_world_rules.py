#!/usr/bin/env python3
"""Compile actual native tile rules and compare immutable original-server results.
Covers authored adjacent elevations,9-bit behaviors,Surf,cleared trees and blockers.
Does not execute Unreal actor replication,component rendering or the JSON adapter.
"""
import base64,hashlib,json,os,shutil,struct,subprocess,tempfile,zlib
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
fixture=json.loads((ROOT/'Tools/tests/world_rules_reference.json').read_text())
payload=zlib.decompress(base64.b85decode(fixture['data']))
assert hashlib.sha256(payload).hexdigest()==fixture['fixture_sha256']
rows=list(struct.iter_unpack('<9i',payload));assert len(rows)==fixture['cases']
compiler=os.environ.get('CXX') or shutil.which('g++') or shutil.which('clang++')
if not compiler:raise SystemExit('A C++17 compiler is required; no tests were run.')
header=ROOT/'Source/PokemonNXTRuntime/Public/NXTWorldRules.h'
with tempfile.TemporaryDirectory(prefix='nxt-world-rules-') as directory:
    binary=Path(directory)/'world-rules'
    build=subprocess.run([compiler,'-std=c++17','-O1','-Wall','-Wextra','-Wpedantic','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(header.parent),str(ROOT/'Tools/tests/world_rules_harness.cpp'),'-o',str(binary)],capture_output=True,text=True,timeout=60)
    if build.returncode:raise SystemExit(build.stderr)
    run=subprocess.run([str(binary)],input=''.join(' '.join(map(str,row))+'\n' for row in rows),capture_output=True,text=True,timeout=60)
    report={'status':'PASS' if run.returncode==0 else 'FAIL','cases':len(rows),'header_sha256':hashlib.sha256(header.read_bytes()).hexdigest(),'source_sha256':fixture['source_sha256'],'fixture_sha256':fixture['fixture_sha256'],'ubsan':True,'compile_warnings':build.stderr,'stdout':run.stdout,'stderr':run.stderr,'scope':__doc__}
    (ROOT/'Docs/world_rules_test_results.json').write_text(json.dumps(report,indent=2)+'\n');print(run.stdout or run.stderr)
    raise SystemExit(run.returncode)
