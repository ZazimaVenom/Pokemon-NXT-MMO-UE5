#!/usr/bin/env python3
"""Offline, reviewed recovery of a missing rival current.json; never edits shards.

The index's last committed count is not encoded in the shards. Inspect first,
then create a plan with an explicitly chosen count. Applying that plan acquires
the host's OS lease, validates every present shard and its content references,
checks fingerprints again, and exclusively installs the missing index.
"""
from __future__ import annotations
import argparse
import contextlib
import ctypes
import hashlib
import json
import os
from pathlib import Path
import stat
import sys

from validate_rival_save import (MAX_BYTES, MAX_SHARD_BYTES, integer, read_bounded,
                                require, strict_json, validate)

MAX_PLAN_BYTES = 32768
DEFAULT_CATALOG = Path(__file__).resolve().parents[1] / 'Content/Data/world.json'
NOTE = ('The last committed count cannot be inferred from shards. Extra records '
        'may be uncommitted expansion or remnants of a shrink. The selected count '
        'is an operator decision; recovery preserves all shard bytes.')

def regular(path: Path) -> None:
    require(stat.S_ISREG(path.lstat().st_mode), f'Expected a regular file, not a link: {path.name}')

def directory(path: Path) -> Path:
    # Refuse a link at the supplied directory. Parent components are resolved so
    # a plan is bound to the actual directory inspected, not a working directory.
    require(stat.S_ISDIR(path.lstat().st_mode), 'Save directory must be a real directory')
    return path.resolve()

@contextlib.contextmanager
def host_lease(root: Path):
    """Use the same flock/CreateFile sharing policy as NXTRivalSubsystem."""
    path = root / 'current.json.lock'
    if path.exists() or path.is_symlink():
        regular(path)
    if os.name == 'nt':
        from ctypes import wintypes
        kernel = ctypes.WinDLL('kernel32', use_last_error=True)
        create = kernel.CreateFileW
        create.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                           wintypes.LPVOID, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
        create.restype = wintypes.HANDLE
        close = kernel.CloseHandle
        close.argtypes = [wintypes.HANDLE]
        close.restype = wintypes.BOOL
        handle = create(str(path), 0xC0000000, 0, None, 4, 0x80, None)
        if handle == wintypes.HANDLE(-1).value:
            raise OSError(ctypes.get_last_error(), 'Cannot obtain rival host lease; stop the host first')
        try:
            yield
        finally:
            close(handle)
    else:
        import fcntl
        fd = os.open(path, os.O_RDWR | os.O_CREAT | getattr(os, 'O_NOFOLLOW', 0), 0o600)
        try:
            require(stat.S_ISREG(os.fstat(fd).st_mode), 'Lease must be a regular file')
            try:
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError as error:
                raise ValueError('Cannot obtain rival host lease; stop the host first') from error
            yield
        finally:
            os.close(fd)

def missing_index(root: Path) -> None:
    require(not os.path.lexists(root / 'current.json'),
            'current.json already exists; recovery never overwrites an existing index or legacy save')

def catalog_ids(path: Path) -> tuple[set[str], set[str], dict]:
    regular(path)
    raw = read_bounded(path, MAX_BYTES)
    data = strict_json(raw)
    require(type(data) is dict and type(data.get('maps')) is dict and
            type(data.get('species')) is dict, 'Invalid world catalog')
    return set(data['maps']), set(data['species']), {
        'path': str(path.resolve()), 'bytes': len(raw), 'sha256': hashlib.sha256(raw).hexdigest()}

def inspect_unlocked(root: Path, catalog: Path, count: int | None) -> dict:
    missing_index(root)
    maps, species, catalog_info = catalog_ids(catalog)
    entries = []
    contiguous = total = total_creatures = committed_creatures = 0
    prefix_open = True
    for number in range(50):
        path = root / f'rivals_{number:02d}.json'
        if not os.path.lexists(path):
            prefix_open = False
            continue
        regular(path)
        raw = read_bounded(path, MAX_SHARD_BYTES)
        result = validate(raw)  # Validates the complete tail too, never a corrupt prefix.
        envelope = strict_json(raw)
        require(set(envelope) == {'schema', 'first', 'records'} and envelope['schema'] == 2,
                f'{path.name}: expected schema-2 shard')
        require(envelope['first'] == number * 100 + 1 and 1 <= result['records'] <= 100,
                f'{path.name}: invalid shard range')
        for record in envelope['records']:
            require(record['map'] in maps, f'{path.name}: unknown map {record["map"]}')
            for creature in record['party'] + record['storage']:
                require(creature[1] in species, f'{path.name}: unknown species {creature[1]}')
        selected = max(0, min(result['records'], (count or 0) - number * 100))
        committed_creatures += sum(len(r['party']) + len(r['storage'])
                                   for r in envelope['records'][:selected])
        entries.append({'file': path.name, 'first': envelope['first'],
                        'records': result['records'], 'creatures': result['creatures'],
                        'bytes': len(raw), 'sha256': hashlib.sha256(raw).hexdigest()})
        total += result['records']
        total_creatures += result['creatures']
        if prefix_open:
            contiguous += result['records']
            prefix_open = result['records'] == 100
        # Only the catalog and one bounded shard remain in memory each iteration.
        del raw, envelope
    require(entries, 'No current shards found; there is no missing-index population to recover')
    if count is not None:
        require(integer(count, 1, 5000), 'Recovery count must be explicitly chosen in 1..5000; zero would reset data')
        require(count <= contiguous, 'Chosen count requires missing committed records or a missing shard')
    return {'recovery_plan_schema': 1, 'save_directory': str(root), 'catalog': catalog_info,
            'selected_count': count, 'maximum_contiguous_records': contiguous,
            'present_records': total, 'present_creatures': total_creatures,
            'selected_creatures': committed_creatures if count is not None else None,
            'unselected_records_preserved': total-count if count is not None else None,
            'shards': entries, 'note': NOTE}

def inspect(root: Path, catalog: Path = DEFAULT_CATALOG, count: int | None = None) -> dict:
    root = directory(root)
    with host_lease(root):
        return inspect_unlocked(root, catalog, count)

def flush_directory(root: Path) -> None:
    if os.name != 'nt':
        fd = os.open(root, os.O_RDONLY | getattr(os, 'O_DIRECTORY', 0))
        try:
            os.fsync(fd)
        finally:
            os.close(fd)

def install_missing_index(root: Path, raw: bytes) -> None:
    """Publish a fully flushed file atomically, without replacing any destination."""
    # One fixed repair temporary, never a growing series of interrupted repairs.
    temp = root / 'current.json.recovery.tmp'
    fd = os.open(temp, os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, 'O_NOFOLLOW', 0), 0o600)
    published = False
    try:
        with os.fdopen(fd, 'wb') as handle:
            handle.write(raw)
            handle.flush()
            os.fsync(handle.fileno())
        if os.name == 'nt':
            from ctypes import wintypes
            kernel = ctypes.WinDLL('kernel32', use_last_error=True)
            move = kernel.MoveFileExW
            move.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, wintypes.DWORD]
            move.restype = wintypes.BOOL
            # WRITE_THROUGH, deliberately without REPLACE_EXISTING.
            if not move(str(temp), str(root / 'current.json'), 0x8):
                raise OSError(ctypes.get_last_error(), 'Cannot exclusively publish recovered index')
        else:
            # link is an atomic no-clobber operation on the same filesystem.
            os.link(temp, root / 'current.json')
            published = True
            temp.unlink()
        published = True
        flush_directory(root)
    except OSError as error:
        if published:
            raise OSError('Index is visible but directory durability was not confirmed; inspect it before retrying') from error
        raise
    finally:
        if temp.exists():
            temp.unlink()

def apply_plan(root: Path, plan: dict) -> dict:
    root = directory(root)
    require(type(plan) is dict and type(plan.get('catalog')) is dict, 'Invalid recovery plan')
    require(integer(plan.get('selected_count'), 1, 5000), 'Plan requires an explicit nonzero count')
    require(type(plan['catalog'].get('path')) is str, 'Plan requires its inspected catalog')
    with host_lease(root):
        checked = inspect_unlocked(root, Path(plan['catalog']['path']), plan['selected_count'])
        require(plan == checked, 'Recovery plan no longer matches: directory, catalog, shards or selected count changed; inspect again')
        count = checked['selected_count']
        raw = (json.dumps({'schema': 3, 'count': count, 'shardSize': 100,
                           'shards': (count + 99)//100}, separators=(',', ':'))+'\n').encode()
        install_missing_index(root, raw)
        return {'status': 'index_restored', 'count': count, 'shards_rewritten': 0,
                'unselected_records_preserved': checked['unselected_records_preserved']}

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    review = commands.add_parser('inspect', help='Read and validate all present shards; no save data is changed')
    review.add_argument('directory', type=Path)
    review.add_argument('--catalog', type=Path, default=DEFAULT_CATALOG)
    review.add_argument('--count', type=int, help='Explicit population selection; never inferred from shard tails')
    review.add_argument('--plan', type=Path, help='Write this reviewed plan to a new file (requires --count)')
    apply = commands.add_parser('apply', help='Revalidate and exclusively restore a missing index from a reviewed plan')
    apply.add_argument('directory', type=Path)
    apply.add_argument('--plan', type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.command == 'inspect':
            require(not args.plan or args.count is not None, '--plan requires an explicit --count')
            report = inspect(args.directory, args.catalog, args.count)
            if args.plan:
                require(directory(args.directory) not in args.plan.resolve().parents,
                        'Store the review plan outside the live rival save directory')
                with args.plan.open('x', encoding='utf-8') as handle:
                    json.dump(report, handle, indent=2)
                    handle.write('\n')
        else:
            regular(args.plan)
            report = apply_plan(args.directory, strict_json(read_bounded(args.plan, MAX_PLAN_BYTES)))
        print(json.dumps(report, indent=2))
        return 0
    except (OSError, ValueError, TypeError, KeyError) as error:
        print(f'Recovery refused: {error}', file=sys.stderr)
        return 2

if __name__ == '__main__':
    raise SystemExit(main())
