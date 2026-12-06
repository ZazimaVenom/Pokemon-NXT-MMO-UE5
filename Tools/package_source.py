#!/usr/bin/env python3
"""Create two full source ZIPs and verify every archived file."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b''):
            h.update(chunk)
    return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plugin', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    root, output = args.plugin.resolve(), args.output.resolve()
    if output == root or root in output.parents:
        raise SystemExit('Output must be outside the plugin folder.')
    output.mkdir(parents=True, exist_ok=True)
    def included(path):
        return path.is_file() and not any(part in {'__pycache__', 'Binaries', 'Intermediate', 'Saved', '.git'} for part in path.relative_to(root).parts) and path.suffix != '.pyc'
    paths = sorted(p for p in root.rglob('*') if included(p) and p.name != 'PACKAGE_CONTENTS.sha256')
    hashes = {p.relative_to(root).as_posix(): digest(p) for p in paths}
    manifest = root / 'PACKAGE_CONTENTS.sha256'
    manifest.write_text(''.join(f'{sha}  {name}\n' for name, sha in hashes.items()), encoding='utf-8')
    paths.append(manifest)
    hashes[manifest.relative_to(root).as_posix()] = digest(manifest)
    parts = [[], []]
    johto = root / 'SourceAssets' / 'Assets' / 'audio' / 'songs' / 'johto'
    for path in paths:
        parts[int(johto in path.parents)].append(path)
    if not all(parts):
        raise RuntimeError('Missing source or Johto music files.')
    seen, reports = set(), []
    for index, group in enumerate(parts, 1):
        archive = output / f'PokemonNXT-UE5.8-v0.5.1-Full-Source-Part{index}.zip'
        with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED, compresslevel=2, allowZip64=True) as z:
            for p in sorted(group):
                z.write(p, (Path('PokemonNXT') / p.relative_to(root)).as_posix())
        with zipfile.ZipFile(archive) as z:
            for name in z.namelist():
                relative = Path(name).relative_to('PokemonNXT').as_posix()
                if relative in seen:
                    raise RuntimeError(f'Duplicate archive entry {name}')
                with z.open(name) as stream:
                    h = hashlib.sha256()
                    for chunk in iter(lambda: stream.read(1024 * 1024), b''):
                        h.update(chunk)
                if h.hexdigest() != hashes[relative]:
                    raise RuntimeError(f'Byte verification failed for {name}')
                seen.add(relative)
        reports.append({'file': archive.name, 'size_bytes': archive.stat().st_size, 'sha256': digest(archive), 'entries': len(group)})
        print(reports[-1], flush=True)
    if seen != set(hashes):
        raise RuntimeError('Full source archive is incomplete.')
    result = {'parts': reports, 'all_entries_verified': True, 'total_entries': len(seen)}
    (output / 'archive_verification.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result), flush=True)


if __name__ == '__main__':
    main()
