#!/usr/bin/env python3
"""Execute shipped learnset/EXP UI rules against standalone-derived fixtures.

Ordinary runs need only GCC and the committed fixture. To regenerate the fixture,
pass --source PATH/TO/Client/app/app.js; Node evaluates the original standalone
label expression and next-move predicate against published learnsets. This does
not run Unreal, UMG or the standalone renderer.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
REFERENCE = ROOT / 'Tools/tests/progression_ui_reference.json'
HEADER = ROOT / 'Source/PokemonNXTRuntime/Public/NXTUIRules.h'
LABELS = {'Known': 'Known', 'Pending choice': 'Pending', 'Upcoming': 'Upcoming',
          'Move Reminder': 'Reminder', 'Reached': 'Reached'}


def regenerate(source):
    original = source.read_text()
    section = original.split('function appendLearnset(body,mon){', 1)[1].split('\nfunction ', 1)[0]
    label = re.search(r'const label=(.*?);rows.append', section).group(1)
    predicate = re.search(r'const next=entries.find\(m=>(.*?)\);', section).group(1)
    cases = [{'known': known, 'pending': pending, 'reminder': reminder,
              'level': level, 'move_level': at}
             for known, pending, reminder in itertools.product((False, True), repeat=3)
             for level in (1, 50, 100) for at in (1, 50, 100)]
    catalog_path = ROOT / 'SourceAssets/Data/learnsets.json'
    catalog = json.loads(catalog_path.read_text())['speciesOverrides']
    scenarios = []
    for species in ('fr_1', 'fr_25', 'fr_129', 'fr_152', 'fr_235'):
        entries = [{'level': level, 'move': move} for level, move in catalog[species]['learnset']]
        for level in (1, 15, 50, 100):
            future = [row['move'] for row in entries if row['level'] > level]
            scenarios.append({'species': species, 'level': level, 'entries': entries,
                              'known': future[:1], 'pending': future[1:4]})
    # A future move already known wins over a queued choice. All queued IDs,
    # including choices after index zero, must suppress the next-move preview.
    scenarios.append({'species': 'synthetic-queue', 'level': 10,
                      'entries': [{'level': 15, 'move': 1}, {'level': 15, 'move': 2},
                                  {'level': 18, 'move': 3}, {'level': 20, 'move': 4},
                                  {'level': 20, 'move': 4}],
                      'known': [1], 'pending': [1, 2, 3]})
    program = '''const input=JSON.parse(require('fs').readFileSync(0,'utf8'));
for(const c of input.cases){const known=new Set(c.known?[7]:[]),pending=new Set(c.pending?[7]:[]),eligible=new Set(c.reminder?[7]:[]),entry={move:7,level:c.move_level},mon={level:c.level};c.expected=LABEL;}
for(const s of input.scenarios){const entries=[...s.entries].sort((a,b)=>a.level-b.level),known=new Set(s.known),pending=new Set(s.pending),mon={level:s.level};s.next=(entries.find(m=>PREDICATE)||{}).move||0;}
process.stdout.write(JSON.stringify(input));'''.replace('LABEL', label).replace('PREDICATE', predicate)
    result = json.loads(subprocess.check_output(['node', '-e', program], input=json.dumps({'cases': cases, 'scenarios': scenarios}), text=True))
    result.update(source='Standalone v0.6.12 Client/app/app.js appendLearnset',
                  source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),
                  learnsets_sha256=hashlib.sha256(catalog_path.read_bytes()).hexdigest(),
                  source_label_expression=label, source_next_predicate=predicate)
    REFERENCE.write_text(json.dumps(result, indent=2) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path)
    args = parser.parse_args()
    if args.source:
        regenerate(args.source)
    reference = json.loads(REFERENCE.read_text())
    rows = []
    for c in reference['cases']:
        rows.append('assert(MoveStatus(%s,%s,%d,%d,%s)==LearnsetStatus::%s);' %
                    (str(c['known']).lower(), str(c['pending']).lower(), c['move_level'],
                     c['level'], str(c['reminder']).lower(), LABELS[c['expected']]))
    for c in reference['scenarios']:
        entries = ','.join('{%d,%d}' % (row['level'], row['move']) for row in c['entries'])
        known = ','.join(map(str, c['known']))
        pending = ','.join(map(str, c['pending']))
        rows.append('{std::vector<Row> rows={%s};std::vector<int> known={%s},pending={%s};'
                    'std::stable_sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.level<b.level;});'
                    'int next=0;for(const auto& row:rows){const auto status=MoveStatus(Has(known,row.move),Has(pending,row.move),row.level,%d,false);'
                    'if(status==LearnsetStatus::Upcoming){next=row.move;break;}}assert(next==%d);}' %
                    (entries, known, pending, c['level'], c['next']))
    source = '''#include "NXTUIRules.h"
#include <cassert>
#include <cmath>
#include <vector>
struct Row{int level,move;};
bool Has(const std::vector<int>& rows,int value){return std::find(rows.begin(),rows.end(),value)!=rows.end();}
int main(){using namespace NXTUIRules;
''' + '\n'.join(rows) + '''
// EXP progress uses the current growth-curve interval, with cumulative totals.
assert(ExperienceProgress(1000,1000,1331,10)==0.);
assert(ExperienceProgress(1331,1000,1331,10)==1.);
assert(std::abs(ExperienceProgress(1165,1000,1330,10)-.5)<1e-12);
assert(ExperienceProgress(999,1000,1331,10)==0.);
assert(ExperienceProgress(9000,1000,1331,10)==1.);
assert(ExperienceProgress(1000,1000,1000,10)==0.);
assert(ExperienceProgress(1000,1000,900,10)==0.);
assert(ExperienceProgress(1000000,1000000,1000000,100)==1.);
}
'''
    with tempfile.TemporaryDirectory(prefix='nxt-ui-progression-') as directory:
        path = Path(directory)
        (path / 'test.cpp').write_text(source)
        subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=undefined', '-fno-sanitize-recover=all', '-I',
                        str(HEADER.parent), str(path / 'test.cpp'), '-o', str(path / 'test')], check=True)
        subprocess.run([str(path / 'test')], check=True)
    result = dict(passed=True, standalone_status_cases=len(reference['cases']),
                  source_learnset_next_move_cases=len(reference['scenarios']), experience_cases=8,
                  source_sha256=hashlib.sha256(HEADER.read_bytes()).hexdigest(),
                  reference_sha256=hashlib.sha256(REFERENCE.read_bytes()).hexdigest(),
                  scope='Shipped portable C++ UI rules, original JavaScript-derived fixtures; no UMG/Unreal execution')
    (ROOT / 'Docs/progression_ui_test_results.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result))


if __name__ == '__main__':
    main()
