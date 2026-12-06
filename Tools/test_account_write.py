#!/usr/bin/env python3
"""Compile the production account-write outcome policy with simulated storage.

This checks native C++ control flow, not Unreal serialization or actual disk I/O.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
compiler = shutil.which('g++') or shutil.which('clang++')
if not compiler:
    raise SystemExit('A C++17 compiler is required for the account-write fault tests.')
with tempfile.TemporaryDirectory() as temporary:
    executable = Path(temporary) / 'account_write_tests'
    subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror', '-I',
                    str(root / 'Source/PokemonNXTRuntime/Public'),
                    str(root / 'Tools/tests/test_account_write.cpp'), '-o', str(executable)], check=True)
    subprocess.run([str(executable)], check=True)
