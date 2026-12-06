#!/usr/bin/env python3
"""Compile the portable statements from the actual UE layout test alongside Slate's global Rect declaration."""
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ROOT / 'Source/PokemonNXTRuntime'


def main():
    test = (RUNTIME / 'Private/Tests/NXTPresentationLayoutTests.cpp').read_text(encoding='utf-8')
    run_test = test.index('bool FNXTPresentationLayoutTest::RunTest(')
    start = test.index('{', run_test) + 1
    # The remaining statements depend on Unreal's JSON subsystem.
    stop = test.index('const auto Bounds=UNXTWorldData::LoadData', start)
    body = test[start:stop]
    if body.count('TestTrue(') + body.count('TestFalse(') + body.count('TestEqual(') != 6:
        raise RuntimeError('Review the expected layout assertions for this regression test.')
    source = r'''
// SlateRenderer.h exposes this forward declaration through UE headers.
struct Rect;
#include "NXTNameplateRules.h"
#include "NXTUIRules.h"
#include "NXTBattleFraming.h"
#include <cstdlib>
#include <iostream>
#define TEXT(s) s
static void TestTrue(const char* name, bool value) {
    if (!value) {std::cerr << name << std::endl; std::exit(1);}
}
static void TestFalse(const char* name, bool value) {TestTrue(name, !value);}
static void TestEqual(const char* name, int actual, int expected) {TestTrue(name, actual == expected);}
int main() {
''' + body + '\nreturn 0;\n}\n'
    with TemporaryDirectory() as directory:
        path = Path(directory)
        unit = path / 'layout_regression.cpp'
        unit.write_text(source, encoding='utf-8')
        exe = path / ('test.exe' if os.name == 'nt' else 'test')
        subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++20', '-Wall', '-Wextra', '-Werror',
                        '-I', str(RUNTIME / 'Public'), '-I', str(RUNTIME / 'Private'),
                        str(unit), '-o', str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print('PASS: 6 layout assertions compiled and ran with global Rect declared. Portable C++ only.')


if __name__ == '__main__':
    main()
