#!/usr/bin/env python3
"""Compile the shipped OpenSSL isolation header against system OpenSSL.

Requires a C++17 compiler and OpenSSL development headers/library. This checks
the actual include wrapper, macro restoration and SHA-256 call, not Unreal,
UHT, or the bundled Windows OpenSSL ABI.
"""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import tempfile


def main():
    root = Path(__file__).resolve().parents[1]
    compiler = shutil.which('g++') or shutil.which('clang++')
    if not compiler:
        raise SystemExit('A C++17 compiler and OpenSSL development files are required.')
    fixture = root / 'Tools/tests/test_openssl_headers.cpp'
    wrapper = root / 'Source/PokemonNXTRuntime/Private/NXTOpenSSL.h'
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        broken = work / 'unwrapped.cpp'
        broken.write_text('namespace UI {}\n#include <openssl/evp.h>\nint main(){return 0;}\n')
        collision = subprocess.run([compiler, '-std=c++17', '-c', str(broken), '-o', str(work / 'unwrapped.o')], capture_output=True, text=True)
        if collision.returncode == 0 or 'UI' not in collision.stderr or 'openssl/' not in collision.stderr:
            raise SystemExit('Expected the real system OpenSSL UI namespace collision; reproduction failed.')
        for restore in (0, 1):
            binary = work / ('wrapped_' + str(restore))
            subprocess.run([compiler, '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=undefined', '-fno-sanitize-recover=all',
                            '-DTEST_RESTORE=' + str(restore), '-I', str(wrapper.parent),
                            str(fixture), '-lcrypto', '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
    files = [wrapper, fixture, root / 'Tools/test_openssl_headers.py']
    report = {
        'status': 'PASS',
        'unwrapped_collision_reproduced': True,
        'wrapped_compile_and_execution_cases': 2,
        'caller_macro_state_preserved': True,
        'sha256_known_answer_passed': True,
        'scope': 'Actual shipped OpenSSL include wrapper with system headers/library and a synthetic UI namespace under C++17/UBSan. No Unreal, UHT or bundled Windows OpenSSL execution.',
        'sha256': {p.relative_to(root).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in files},
    }
    (root / 'Docs/openssl_headers_test_results.json').write_text(json.dumps(report, indent=2) + '\n')
    print('PASS: reproduced unwrapped collision; both wrapped compiler/runtime cases and SHA-256 known answer passed.')


if __name__ == '__main__':
    main()
