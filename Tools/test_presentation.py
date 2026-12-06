#!/usr/bin/env python3
"""Run portable presentation checks and validate the released sprite catalog.

This checks unchanged source pixels, the C++ framing and nameplate algorithms
and UI rules. Use ValidateUnreal.ps1 and RebuildPlugin.cmd for engine checks.
Requires Python, Pillow and g++ with UBSan.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import hashlib
import json
import subprocess
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
PUBLIC = ROOT / 'Source/PokemonNXTRuntime/Public'
DATA = ROOT / 'Content/Data'
TOOLS = ROOT / 'Tools'


def run(args):
    proc = subprocess.run(args, cwd=ROOT, check=True, capture_output=True, text=True)
    print(proc.stdout.strip())
    return proc.stdout.strip()


def main():
    manifest = json.loads((DATA / 'import_manifest.json').read_text(encoding='utf-8'))
    world = json.loads((DATA / 'world.json').read_text(encoding='utf-8'))
    bounds = json.loads((DATA / 'battle_sprite_bounds.json').read_text(encoding='utf-8'))
    pngs = {r['source']: r for r in manifest['assets'] if r['source'].lower().endswith('.png')}
    assert len(pngs) == 15312
    assert all(row.get('package') for row in pngs.values())
    expected = {'items/kanto/4.png'}
    missing_art = []
    for key, spec in world['species'].items():
        for form in (spec, *spec.get('varieties', {}).values()):
            for slot in ('front', 'back', 'backShiny'):
                if form.get(slot):
                    expected.add(form[slot])
        if not bounds.get(spec['front']) and not bounds.get(spec['back']):
            missing_art.append(key)
    assert expected == set(bounds)
    assert bounds['items/kanto/4.png']
    assert all(r['ground'] in pngs and (not r.get('overlay') or r['overlay'] in pngs) for r in manifest['maps'])
    for path, entry in pngs.items():
        source = ROOT / 'SourceAssets/Assets' / path
        assert hashlib.sha256(source.read_bytes()).hexdigest() == entry['sha256'], path
        with Image.open(source) as im:
            im.load()
            assert im.mode == 'RGBA' and im.size == (entry['width'], entry['height']), path
            alpha = im.getchannel('A')
            assert not any(alpha.histogram()[1:-1]), path
            if path in bounds:
                rect = alpha.getbbox()
                assert bounds[path] == ([*rect, *im.size] if rect else []), path
    print(len(pngs), 'PNGs and', len(bounds), 'art bounds checked')
    with TemporaryDirectory() as tmp:
        exe = Path(tmp) / 'nameplates'
        subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=undefined',
                        '-fno-sanitize-recover=all', '-I', str(PUBLIC),
                        str(TOOLS / 'tests/test_nameplate_layout.cpp'), '-o', str(exe)], check=True)
        names = run([str(exe)])
    reports = {}
    for test in ('test_slate_layout_compile', 'test_battle_framing', 'test_ui_rules', 'test_battle_visual', 'test_rival_visual',
                 'test_progression_ui', 'test_ui_filters', 'check_native_contracts'):
        summary = run([sys.executable, str(TOOLS / (test + '.py'))])
        reports[test] = json.loads(summary) if summary.startswith('{') else summary
    result = dict(status='PASS', scope='Source artwork and portable layout logic only',
                  pngs_checked=len(pngs), art_bounds_checked=len(bounds), fallback_species=sorted(missing_art),
                  label_layout=names, reports=reports, unreal_build_executed=False,
                  unreal_rendering_executed=False, frame_time_measured=False)
    (ROOT / 'Docs/PRESENTATION_TESTS_0_5_1.json').write_text(json.dumps(result, indent=2)+'\n', encoding='utf-8')


if __name__ == '__main__':
    main()
