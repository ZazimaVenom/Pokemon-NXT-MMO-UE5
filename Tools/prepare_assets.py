#!/usr/bin/env python3
"""Deterministically stage the supplied NXT assets without changing source bytes.
This is a build-time utility. Neither Python nor the original server is required
by the packaged Unreal runtime. No ROM is required or copied.
"""
from __future__ import annotations
import argparse, hashlib, json, re, shutil, struct
from pathlib import Path


def component(s: str) -> str:
    return re.sub(r'[^A-Za-z0-9_]', '_', s)


def asset_path(relative: str) -> str:
    path = Path(relative)
    parts = [component(p) for p in path.parts[:-1]] + ['A_' + component(path.stem)]
    return '/Game/PokemonNXT/Imported/' + '/'.join(parts)


def rectangles(collision, width, height):
    """Run-merge nonzero authored collision tiles; exact union, no simplification."""
    active, out = {}, []
    for y in range(height):
        runs, x = [], 0
        while x < width:
            if not collision[y * width + x]:
                x += 1
                continue
            start = x
            while x < width and collision[y * width + x]:
                x += 1
            runs.append((start, x - start))
        following = {}
        for key in runs:
            if key in active:
                r = active.pop(key)
                r[3] += 1
            else:
                r = [key[0], y, key[1], 1]
            following[key] = r
        out.extend(active.values())
        active = following
    out.extend(active.values())
    return out


def prepare(source: Path, plugin: Path):
    assets = source / 'Client/app/assets'
    data = source / 'Server/data'
    world = json.loads((data / 'world.json').read_text(encoding='utf-8'))
    target = plugin / 'SourceAssets/Assets'
    target.mkdir(parents=True, exist_ok=True)
    source_data = plugin / 'SourceAssets/Data'
    content_data = plugin / 'Content/Data'
    source_data.mkdir(parents=True, exist_ok=True)
    content_data.mkdir(parents=True, exist_ok=True)
    for entry in sorted(data.glob('*.json')):
        shutil.copy2(entry, source_data / entry.name)
        shutil.copy2(entry, content_data / entry.name)
    for destination in (source_data, content_data):
        shutil.copy2(assets / 'audio/catalog.json', destination / 'audio_catalog.json')
    from prepare_field_rules import export as export_field_rules
    export_field_rules(source, plugin)
    records, names = [], {}
    for f in sorted(p for p in assets.rglob('*') if p.is_file()):
        rel = f.relative_to(assets).as_posix()
        dest = target / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(f, dest)
        record = {'source': rel, 'bytes': f.stat().st_size, 'sha256': hashlib.sha256(f.read_bytes()).hexdigest()}
        if f.suffix.lower() in ('.png', '.wav', '.ogg'):
            record['package'] = asset_path(rel)
            lower = record['package'].lower()
            if lower in names:
                raise ValueError(f'Unreal name collision: {rel}, {names[lower]}')
            names[lower] = rel
        if f.suffix.lower() == '.png':
            with f.open('rb') as stream:
                header = stream.read(24)
            assert header[:8] == b'\x89PNG\r\n\x1a\n', rel
            record['width'], record['height'] = struct.unpack('>II', header[16:24])
        records.append(record)
    map_rows = []
    keys = sorted(world['maps'])
    # Fixed 256-tile cells; largest supplied map is 240 x 190. 32 columns.
    for index, key in enumerate(keys):
        m = world['maps'][key]
        w, h = m['width'], m['height']
        assert 0 < w <= 240 and 0 < h <= 240, key
        assert len(m['collision']) == w*h, key
        ground = m.get('ground') or m['image']
        assert (assets / ground).is_file(), ground
        if m.get('overlay'):
            assert (assets / m['overlay']).is_file(), m['overlay']
        map_rows.append({'id': key, 'cell': [index % 32, index // 32], 'width': w, 'height': h,
                         'ground': ground, 'overlay': m.get('overlay'),
                         'solidRectangles': rectangles(m['collision'], w, h)})
    manifest = {'format': 1, 'sourceVersion': world['version'], 'layout': {'columns': 32, 'cellTiles': 256},
                'counts': {'maps': len(keys), 'species': len(world['species']), 'moves': len(world['moves']),
                           'items': len(world['items']), 'sourceAssets': len(records)},
                'assets': records, 'maps': map_rows}
    text = json.dumps(manifest, ensure_ascii=False, separators=(',', ':'))
    (source_data / 'import_manifest.json').write_text(text, encoding='utf-8')
    (content_data / 'import_manifest.json').write_text(text, encoding='utf-8')
    (plugin / 'Docs/ASSET_COUNTS.json').write_text(json.dumps(manifest['counts'], indent=2)+'\n')
    return manifest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('--plugin', type=Path, default=Path(__file__).resolve().parents[1])
    args = parser.parse_args()
    result = prepare(args.baseline.resolve(), args.plugin.resolve())
    print(json.dumps(result['counts'], indent=2))
