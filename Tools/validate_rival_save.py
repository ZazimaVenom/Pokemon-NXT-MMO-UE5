#!/usr/bin/env python3
"""Inspect a native host's current.json without modifying it.

This verifies data bounds; it does not establish that Unreal C++ compiled or ran.
Use the native PokemonNXT.Rivals.Persistence automation test for codec coverage.
"""
from __future__ import annotations
import argparse
import json
from pathlib import Path

MAX_BYTES = 32 * 1024 * 1024
MAX_RECORD = 1024 + 120 * 2049
MAX_CREATURE = 2048
GLOBAL_CREATURE_LIMIT = 600000
MAX_SHARD_BYTES = 25 * 1024 * 1024
COMPACT_FIELDS = ("id species variety level xp hp maxHp moves pp ivs evs nature friendship sleep pending status held ppups personality ability ot ball heldSource heldId mail condition pendingSources pendingLevels").split()
VARIETIES = {'normal', 'shiny', 'ancient', 'metallic', 'mystic', 'shadow'}
RECORD_KEYS = {'id', 'name', 'region', 'map', 'x', 'y', 'rating', 'wins', 'losses',
               'seed', 'travel', 'nextTravel', 'nextAction', 'direction', 'money', 'balls', 'party'}
CREATURE_KEYS = {'id', 'species', 'variety', 'level', 'xp', 'hp', 'maxHp', 'status', 'held', 'moves', 'pp',
                 'nature', 'friendship', 'sleep', 'ivs', 'evs', 'pending'}

def require(test: bool, message: str) -> None:
    if not test:
        raise ValueError(message)

def integer(value: object, low: int, high: int) -> bool:
    return type(value) is int and low <= value <= high

def text(value: object, maximum: int, empty: bool = False) -> bool:
    return isinstance(value, str) and (empty or bool(value)) and len(value) <= maximum and all(32 <= ord(c) <= 126 for c in value)

def strict_json(raw: bytes) -> object:
    """Do not silently collapse duplicate keys in a damaged save or repair plan."""
    def unique(pairs):
        result = {}
        for key, value in pairs:
            require(key not in result, f'Duplicate JSON key: {key}')
            result[key] = value
        return result
    def nonfinite(value):
        raise ValueError(f'Non-finite JSON number: {value}')
    return json.loads(raw, object_pairs_hook=unique, parse_constant=nonfinite)

def read_bounded(path: Path, maximum: int) -> bytes:
    # Limit the read itself as well as stat: a file can grow between the calls.
    require(path.stat().st_size <= maximum, f'{path.name} exceeds its byte limit')
    with path.open('rb') as handle:
        raw = handle.read(maximum + 1)
    require(len(raw) <= maximum, f'{path.name} exceeds its byte limit')
    return raw

def validate(raw: bytes) -> dict:
    require(len(raw) <= MAX_BYTES, 'Snapshot exceeds 32 MiB')
    root = strict_json(raw)
    require(type(root) is dict and set(root) in ({'schema', 'records'}, {'schema', 'first', 'records'}), 'Unexpected root fields')
    require(type(root['schema']) is int and root['schema'] in (1, 2) and type(root['records']) is list, 'Unsupported schema')
    schema = root['schema']
    owned_count = 0
    records = root['records']
    first = root.get('first', 1)
    require(integer(first, 1, 5000), 'Invalid first rival ID')
    if 'first' in root:
        require(root['schema'] == 2 and len(records) <= 100 and len(raw) <= MAX_SHARD_BYTES, 'Shard exceeds bounds')
    require(len(records) <= 5000, 'Population exceeds 5000')
    for index, r in enumerate(records, first):
        expected = RECORD_KEYS if schema == 1 else RECORD_KEYS | {'storage', 'potions', 'nextRanked', 'nextField', 'entered', 'mapWins', 'wildLosses'}
        require(type(r) is dict and set(r) == expected, f'Unexpected fields in record {index}')
        require(len(json.dumps(r, separators=(',', ':'), ensure_ascii=False).encode()) <= MAX_RECORD, 'Record exceeds bounded current-state allowance')
        require(type(r['id']) is int and r['id'] == index and r['name'] == f'NXTBot{index:04d}', 'Invalid ordered identity')
        require(r['region'] in {'Kanto', 'Johto'} and text(r['map'], 64), 'Invalid map/region')
        for key, maximum in [('x',65535),('y',65535),('rating',10000),('wins',2**31-1),('losses',2**31-1),('travel',2**31-1),('money',2**31-1),('seed',2**32-1),('direction',3),('balls',999)]:
            require(integer(r[key], 0, maximum), f'Invalid {key}')
        for key in (('nextTravel', 'nextAction') if schema == 1 else ('nextTravel', 'nextAction', 'nextRanked', 'nextField', 'entered')):
            require(type(r[key]) in (int, float) and 0 <= r[key] <= 1e12, f'Invalid {key}')
        require(type(r['party']) is list and 1 <= len(r['party']) <= 6, 'Party must contain 1..6 creatures')
        ids = set()
        collection = r['party']
        if schema == 2:
            require(type(r['storage']) is list and len(r['party']) + len(r['storage']) <= 120, 'Collection exceeds 120')
            require(integer(r['potions'], 0, 999) and integer(r['mapWins'], 0, 2**31-1) and integer(r['wildLosses'], 0, 2**31-1), 'Invalid field counters')
            metadata = dict(r, party=[], storage=[])
            require(len(json.dumps(metadata, separators=(',', ':')).encode()) <= 1024, 'Metadata exceeds reservation')
            collection = r['party'] + r['storage']
        owned_count += len(collection)
        for c in collection:
            if schema == 2:
                require(type(c) is list and len(c) == len(COMPACT_FIELDS), 'Invalid compact creature tuple')
                require(len(json.dumps(c, separators=(',', ':'), ensure_ascii=False).encode()) <= MAX_CREATURE, 'Creature exceeds byte reservation')
                c = dict(zip(COMPACT_FIELDS, c))
                require(type(c['ppups']) is list and len(c['ppups']) <= 4 and all(integer(v,0,3) for v in c['ppups']), 'Invalid PP Ups')
                require(integer(c['personality'],0,2**32-1) and integer(c['ability'],0,1), 'Invalid personality/ability')
                require(text(c['ot'],64,True) and text(c['ball'],64,True) and text(c['heldSource'],32,True) and text(c['mail'],512,True), 'Invalid current item provenance')
                require(integer(c['heldId'],0,65535), 'Invalid held item identity')
                require(type(c['condition']) is list and len(c['condition']) <= 6 and all(integer(v,0,255) for v in c['condition']), 'Invalid condition')
                require(type(c['pendingSources']) is list and len(c['pendingSources']) <= 100 and all(text(v,32,True) for v in c['pendingSources']), 'Invalid pending move sources')
                require(type(c['pendingLevels']) is list and len(c['pendingLevels']) <= 100 and all(integer(v,0,100) for v in c['pendingLevels']), 'Invalid pending move levels')
                c = {k:v for k,v in c.items() if k in CREATURE_KEYS}

            require(type(c) is dict and set(c) == CREATURE_KEYS, 'Unexpected creature fields')
            require(text(c['id'],64) and c['id'] not in ids, 'Invalid/duplicate creature identity')
            ids.add(c['id'])
            require(text(c['species'],64) and c['variety'] in VARIETIES, 'Invalid species/variety')
            require(text(c['status'],24,True) and text(c['held'],64,True), 'Invalid status/held item')
            require(integer(c['level'],1,100) and integer(c['xp'],0,2**31-1), 'Invalid level/experience')
            require(integer(c['maxHp'],1,9999) and integer(c['hp'],0,c['maxHp']), 'Invalid HP')
            require(type(c['moves']) is list and type(c['pp']) is list and len(c['moves']) == len(c['pp']) <= 4, 'Invalid move arrays')
            require(all(integer(v,1,65535) for v in c['moves']) and all(integer(v,0,99) for v in c['pp']), 'Invalid move/PP')
            require(integer(c['nature'],0,24) and integer(c['friendship'],0,255) and integer(c['sleep'],0,10), 'Invalid nature/friendship/sleep')
            require(type(c['ivs']) is list and len(c['ivs']) == 6 and all(integer(v,0,31) for v in c['ivs']), 'Invalid IVs')
            require(type(c['evs']) is list and len(c['evs']) == 6 and all(integer(v,0,255) for v in c['evs']) and sum(c['evs']) <= 510, 'Invalid EVs')
            require(type(c['pending']) is list and len(c['pending']) <= 100 and all(integer(v,1,65535) for v in c['pending']), 'Invalid pending moves')
    return {'schema': schema, 'records': len(records), 'creatures': owned_count, 'bytes': len(raw), 'history_fields': 0, 'collection_capacity_remaining': max(0, GLOBAL_CREATURE_LIMIT-owned_count)}

def validate_path(path: Path) -> dict:
    raw = read_bounded(path, MAX_BYTES)
    index = strict_json(raw)
    if type(index) is not dict or index.get('schema') != 3:
        return validate(raw)
    require(set(index) == {'schema', 'count', 'shardSize', 'shards'} and len(raw) <= 1024, 'Invalid index')
    require(integer(index['count'], 0, 5000) and index['shardSize'] == 100, 'Invalid shard population')
    require(integer(index['shards'], 0, 50) and index['shards'] == (index['count']+99)//100, 'Invalid shard count')
    records = creatures = ignored = 0
    total_bytes = len(raw)
    largest_shard = 0
    for number in range(index['shards']):
        shard = path.parent / f'rivals_{number:02d}.json'
        data = read_bounded(shard, MAX_SHARD_BYTES)
        size = len(data)
        result = validate(data)
        envelope = strict_json(data)
        require(envelope.get('first') == number*100+1, 'Shard starts at wrong rival')
        expected = min(100, index['count']-number*100)
        require(expected <= result['records'] <= 100, 'Shard is missing committed rival records')
        # All ordered IDs, including any uncommitted tail, were validated above.
        # The small index commits population changes; interrupted expansion and
        # shrink can leave an intact extra suffix in its last referenced shard.
        committed = envelope['records'][:expected]
        records += expected
        creatures += sum(len(r['party']) + len(r['storage']) for r in committed)
        ignored += result['records'] - expected
        total_bytes += size
        largest_shard = max(largest_shard, size)
    require(records == index['count'] and creatures <= 600000, 'Invalid aggregate population')
    return {'schema': 3, 'records': records, 'creatures': creatures, 'shards': index['shards'],
            'bytes': total_bytes, 'largest_shard_bytes': largest_shard, 'history_fields': 0,
            'uncommitted_records_ignored': ignored}

def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('file', type=Path)
    args = parser.parse_args()
    print(json.dumps(validate_path(args.file), indent=2))

if __name__ == '__main__':
    main()
