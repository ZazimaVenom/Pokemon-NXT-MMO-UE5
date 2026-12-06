#!/usr/bin/env python3
"""Check distributable source/data integrity. This does NOT compile or run Unreal.

Run after extracting both full source ZIPs into the same location.
    python Tools/verify_package.py --report Docs/STATIC_VERIFICATION.json
Every asset digest is checked by default. --quick skips only asset hashes.
"""
from __future__ import annotations
import argparse
import collections
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import struct
import sys


class Audit:
    def __init__(self):
        self.errors = []
        self.warnings = []
        self.counts = collections.Counter()

    def require(self, value, message):
        if not value:
            self.errors.append(message)
        return bool(value)

    def load(self, path):
        try:
            return json.loads(path.read_text(encoding='utf-8'))
        except (OSError, ValueError) as exc:
            self.errors.append(f'{path.name}: {exc}')
            return None


def safe_asset_path(value):
    p = PurePosixPath(value)
    return (not p.is_absolute() and bool(p.parts) and '..' not in p.parts
            and '\\' not in value and ':' not in value)


def asset_references(value, location='world'):
    if isinstance(value, dict):
        for key, child in value.items():
            yield from asset_references(child, f'{location}.{key}')
    elif isinstance(value, list):
        for i, child in enumerate(value):
            yield from asset_references(child, f'{location}[{i}]')
    elif isinstance(value, str) and value.lower().endswith(('.png', '.wav', '.ogg')):
        if not value.startswith(('https://', 'http://')):
            yield location, value


def verify_assets(audit, root, manifest, quick):
    asset_root = root / 'SourceAssets/Assets'
    sources, packages = set(), set()
    for record in manifest.get('assets', []):
        rel = record.get('source', '')
        if not audit.require(isinstance(rel, str) and safe_asset_path(rel), f'Unsafe asset path: {rel!r}'):
            continue
        audit.require(rel not in sources, f'Duplicate manifest asset: {rel}')
        sources.add(rel)
        p = asset_root / rel
        if not audit.require(p.is_file(), f'Missing source asset: {rel}'):
            continue
        audit.require(p.stat().st_size == record.get('bytes'), f'Asset byte count differs: {rel}')
        if not quick:
            digest = hashlib.sha256(p.read_bytes()).hexdigest()
            audit.require(digest == record.get('sha256'), f'Asset SHA-256 differs: {rel}')
        package = record.get('package')
        if package:
            audit.require(bool(re.fullmatch(r'/Game/PokemonNXT/Imported/[A-Za-z0-9_/]+', package)),
                          f'Invalid Unreal package name: {package}')
            audit.require(package.lower() not in packages, f'Case-insensitive package collision: {package}')
            packages.add(package.lower())
        if p.suffix.lower() == '.png':
            with p.open('rb') as stream:
                header = stream.read(24)
            valid = len(header) == 24 and header[:8] == b'\x89PNG\r\n\x1a\n'
            if audit.require(valid, f'Invalid PNG header: {rel}'):
                width, height = struct.unpack('>II', header[16:24])
                audit.require(width > 0 and height > 0, f'Empty PNG: {rel}')
                audit.require([width, height] == [record.get('width'), record.get('height')],
                              f'PNG dimensions differ from manifest: {rel}')
        audit.counts['assets_checked'] += 1
        audit.counts['asset_bytes'] += p.stat().st_size
    actual = {p.relative_to(asset_root).as_posix() for p in asset_root.rglob('*') if p.is_file()}
    audit.require(actual == sources, 'Source asset tree differs from manifest; missing or unlisted files exist')
    audit.counts['importable_packages'] = len(packages)


def verify_world(audit, root, world, manifest):
    maps = world.get('maps', {})
    audit.require(len(maps) == 959, f'Expected 959 source maps, found {len(maps)}')
    audit.require(len(world.get('species', {})) == 877, 'Species profile count is not 877')
    audit.require(len(world.get('moves', {})) == 361, 'Move count is not 361')
    audit.require(len(world.get('items', {})) == 428, 'Item count is not 428')
    rows = manifest.get('maps', [])
    imported = {r.get('id'): r for r in rows}
    audit.require(len(imported) == len(rows), 'Duplicate map import rows')
    audit.require(set(imported) == set(maps), 'Import manifest does not cover the exact source map set')
    cells = set()
    cell_size = manifest.get('layout', {}).get('cellTiles', 0)
    for key, m in maps.items():
        width, height = m.get('width'), m.get('height')
        if not audit.require(type(width) is int and type(height) is int and width > 0 and height > 0,
                             f'{key}: invalid dimensions'):
            continue
        count = width * height
        for field in ('collision', 'behavior', 'elevation'):
            values = m.get(field, [])
            audit.require(len(values) == count, f'{key}: {field} has {len(values)} values for {count} tiles')
            # Sigma metatile behaviors contain reviewed 9-bit values (e.g. 259,
            # 432, 511); do not truncate these to a byte during conversion.
            upper = {'collision': 3, 'behavior': 511, 'elevation': 15}[field]
            audit.require(all(type(x) is int and 0 <= x <= upper for x in values), f'{key}: invalid {field} values')
        row = imported.get(key)
        if not row:
            continue
        audit.require([row.get('width'), row.get('height')] == [width, height], f'{key}: imported dimensions changed')
        cell = tuple(row.get('cell', []))
        audit.require(len(cell) == 2 and all(type(x) is int and x >= 0 for x in cell), f'{key}: invalid atlas cell')
        audit.require(cell not in cells, f'{key}: duplicate atlas cell')
        cells.add(cell)
        audit.require(width < cell_size and height < cell_size, f'{key}: exceeds atlas cell')
        # Independent coverage oracle: rasterize final rectangles, then compare
        # their union against the original authored mask; no merger is reused.
        coverage = bytearray(count)
        for rect in row.get('solidRectangles', []):
            if not audit.require(isinstance(rect, list) and len(rect) == 4 and all(type(v) is int for v in rect),
                                 f'{key}: malformed collision rectangle'):
                continue
            x, y, rw, rh = rect
            if not audit.require(0 <= x < width and 0 <= y < height and rw > 0 and rh > 0 and x+rw <= width and y+rh <= height,
                                 f'{key}: out-of-bounds rectangle {rect}'):
                continue
            for yy in range(y, y+rh):
                for xx in range(x, x+rw):
                    offset = yy*width+xx
                    audit.require(not coverage[offset], f'{key}: overlapping rectangles at {xx},{yy}')
                    coverage[offset] = 1
        original = bytes(bool(v) for v in m.get('collision', []))
        audit.require(coverage == original, f'{key}: rectangle coverage differs from authored collision')
        audit.counts['maps_checked'] += 1
        audit.counts['tiles_checked'] += count
        audit.counts['solid_tiles_checked'] += sum(coverage)
        audit.counts['playable_maps'] += bool(m.get('playable'))
        audit.counts['collision_rectangles'] += len(row.get('solidRectangles', []))
    for home, key in world.get('homes', {}).items():
        audit.require(key in maps and maps[key].get('playable'), f'{home}: invalid home map {key}')
    for starter in world.get('starters', []):
        audit.require(starter in world.get('species', {}), f'Unknown starter {starter}')
    policy = world.get('varietyPolicy', {})
    definitions = policy.get('definitions', {})
    audit.require(sum(v.get('weight', 0) for v in definitions.values()) == policy.get('rollDenominator'),
                  'Variety weights do not match denominator')
    audit.require(set(definitions) == {'normal','ancient','metallic','shiny','mystic','shadow'}, 'Variety identity set differs')
    for location, rel in asset_references(world):
        audit.require(safe_asset_path(rel) and (root/'SourceAssets/Assets'/rel).is_file(),
                      f'{location}: missing or unsafe asset reference {rel}')
        audit.counts['catalog_asset_references_checked'] += 1
    for name in ('world.json', 'import_manifest.json'):
        a, b = root/'SourceAssets/Data'/name, root/'Content/Data'/name
        audit.require(a.is_file() and b.is_file() and a.read_bytes() == b.read_bytes(),
                      f'SourceAssets/Data/{name} and staged Content/Data/{name} differ')


def verify_sources(audit, root):
    descriptor = audit.load(root/'PokemonNXT.uplugin')
    if descriptor:
        audit.require(descriptor.get('CanContainContent') is True, 'Plugin must contain content')
        audit.require(str(descriptor.get('EngineVersion', '')).startswith('5.8.'), 'Plugin descriptor does not target UE5.8')
        mods = descriptor.get('Modules', [])
        runtime = 'PokemonNXTRuntime'
        audit.require(any(m.get('Type') == 'Runtime' and m.get('Name') == runtime for m in mods), 'Missing PokemonNXTRuntime descriptor')
        cpp = root/'Source'/runtime/'Private'/(runtime+'.cpp')
        audit.require(cpp.is_file() and bool(re.search(r'IMPLEMENT_MODULE\s*\(\s*FPokemonNXTRuntimeModule\s*,\s*PokemonNXTRuntime\s*\)', cpp.read_text(encoding='utf-8'))), 'Missing runtime registration')
        templates = root/'Tools/Templates/Host'
        for filename, token in (('GameHost.Build.cs.in', '"PokemonNXTRuntime"'), ('GameHost.cpp.in','IMPLEMENT_PRIMARY_GAME_MODULE'), ('Target.cs.in', 'ExtraModuleNames.Add("@MODULE@")')):
            template = templates/filename
            audit.require(template.is_file() and token in template.read_text(encoding='utf-8'), f'Incomplete game host template {filename}')
        for filename in ('PackageWindows.cmd', 'RebuildPlugin.cmd', 'Tools/EnsureGameTarget.ps1', 'Tools/WindowsGameBuild.ps1', 'Tools/PackageGame.ps1', 'Source/PokemonNXTRuntime/Private/NXTPackageProbe.cpp'):
            audit.require((root/filename).is_file(), f'Missing Windows source build component {filename}')
        audit.require(any(m.get('Type') == 'Editor' for m in mods), 'Missing Editor module')
        for module in mods:
            name = module.get('Name', '')
            build = root/'Source'/name/(name+'.Build.cs')
            audit.require(build.is_file(), f'Missing module rules: {name}')
            sources = list((root/'Source'/name).rglob('*.cpp'))
            audit.require(bool(sources), f'No C++ sources in {name}')
    for p in (root/'Source').rglob('*.h'):
        text = p.read_text(encoding='utf-8')
        includes = re.findall(r'^\s*#\s*include\s+[<"]([^">]+)[">]', text, re.M)
        reflected = re.search(r'\b(UCLASS|USTRUCT|UENUM)\s*\(', text)
        if reflected:
            audit.require(includes and includes[-1] == p.stem+'.generated.h',
                          f'{p.name}: reflected header must end its includes with matching generated header')
        audit.counts['headers_checked'] += 1
    # Prevent accidental distribution of host identities or private key material.
    forbidden = []
    for p in root.rglob('*'):
        if p.is_file() and p.suffix.lower() in ('.sav', '.pfx', '.p12', '.key'):
            forbidden.append(p.relative_to(root).as_posix())
    audit.require(not forbidden, 'Private runtime persistence/key files included: '+', '.join(forbidden))
    audit.warnings.extend([
        'Static checks do not establish UHT/C++ compilation, editor import, cooking, runtime correctness, or security.',
        'Native UE5.8 multi-process and six-hour capacity/soak acceptance remains unexecuted unless separately recorded.',
        'Imported source collision parity does not prove per-character event, Surf, elevation, warp or NPC blocking parity.'
    ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plugin', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--report', type=Path)
    parser.add_argument('--quick', action='store_true')
    args = parser.parse_args()
    root = args.plugin.resolve()
    audit = Audit()
    world = audit.load(root/'Content/Data/world.json')
    manifest = audit.load(root/'Content/Data/import_manifest.json')
    if world and manifest:
        verify_assets(audit, root, manifest, args.quick)
        verify_world(audit, root, world, manifest)
    verify_sources(audit, root)
    source_hash = hashlib.sha256()
    for p in sorted(root.rglob('*')):
        if p.is_file() and p.suffix in ('.h', '.cpp', '.cs', '.uplugin', '.ini', '.ps1', '.py', '.in', '.cmd'):
            source_hash.update(p.relative_to(root).as_posix().encode('utf-8')+b'\0'+p.read_bytes()+b'\0')
    result = {'kind':'static_source_and_data_integrity', 'passed':not audit.errors,
              'source_revision_sha256':source_hash.hexdigest(),
              'asset_hashes_checked':not args.quick, 'counts':dict(audit.counts),
              'errors':audit.errors, 'warnings':audit.warnings,
              'unreal_compile_executed':False, 'unreal_runtime_executed':False}
    output = json.dumps(result, indent=2)+'\n'
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(output, encoding='utf-8')
    print(output, end='')
    return 0 if result['passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
