#!/usr/bin/env python3
"""Compile and run shared C++ journal intent and completion failure policies.
Exercises the exact production decision helpers using simulated storage. It does
not compile Unreal or test native .sav serialization / real disk fault handling.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import sys
root=Path(__file__).resolve().parents[1]
compiler=shutil.which('g++') or shutil.which('clang++')
if not compiler:
    raise SystemExit('A C++17 compiler is required for the journal fault tests.')
with tempfile.TemporaryDirectory() as temporary:
    executable=Path(temporary)/'trade_journal_tests'
    subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-I',str(root/'Source/PokemonNXTRuntime/Private'),'-I',str(root/'Source/PokemonNXTRuntime/Public'),str(root/'Tools/tests/test_trade_journal.cpp'),'-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True)
