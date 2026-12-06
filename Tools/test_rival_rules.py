#!/usr/bin/env python3
"""Compile actual portable rival rules: scheduler, ranking, global budget, JSON framing.
This does not execute Unreal save APIs, rival tick orchestration, or a server soak.
"""
import hashlib,json,pathlib,subprocess,tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='nxt-rival-rules-') as directory:
 binary=pathlib.Path(directory)/'rivals'
 source=ROOT/'Tools/tests/test_rival_rules.cpp';header=ROOT/'Source/PokemonNXTRuntime/Public/NXTRivalRules.h'
 command=['g++','-std=c++17','-O1','-g','-Wall','-Wextra','-Wpedantic','-fsanitize=undefined','-fno-sanitize-recover=all','-I',str(header.parent),str(source),'-o',str(binary)]
 build=subprocess.run(command,capture_output=True,text=True,timeout=60)
 if build.returncode:raise SystemExit(build.stderr)
 run=subprocess.run([str(binary)],capture_output=True,text=True,timeout=60)
 result={'status':'PASS' if run.returncode==0 else 'FAIL','scope':__doc__,'header_sha256':hashlib.sha256(header.read_bytes()).hexdigest(),'compile_warnings':build.stderr,'stdout':run.stdout,'stderr':run.stderr,'ubsan':True}
 if run.returncode==0:result.update(json.loads(run.stdout))
 report=ROOT/'Docs/rival_rules_test_results.json';report.write_text(json.dumps(result,indent=2)+'\n');print(run.stdout or run.stderr);print(report)
 raise SystemExit(run.returncode)
