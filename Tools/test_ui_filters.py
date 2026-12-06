#!/usr/bin/env python3
"""Run actual portable UI classification/sort/discovery rules against source fixtures.

The pocket fixtures were produced by executing the standalone itemPocket function
in Node, including all 428 published items. No Unreal/UMG execution is claimed.
"""
from pathlib import Path
import hashlib
import json
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
REFERENCE = ROOT / 'Tools/tests/ui_filter_reference.json'


def main():
    reference = json.loads(REFERENCE.read_text())
    rows = []
    for c in reference['pocket_cases']:
        rows.append('assert(NXTUIRules::BagPocket(%d,%s,%s,%s)==%d);' %
                    (c['native'], json.dumps(c['alias']), str(c['key']).lower(),
                     json.dumps(c['effect']), c['expected']))
    source = '''#include "NXTUIRules.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
int main(){
''' + '\n'.join(rows) + r'''
 struct Row{int pocket,source,quantity;std::string name,key;};
 const std::vector<Row> input={{5,50,2,"Berry","b"},{1,8,999,"Zinc","z"},{1,7,1,"Antidote","a"},{2,1,8,"Key","k"},{1,8,2,"Ether","e"}};
 int sorts=0;
 for(int mode=0;mode<3;++mode){auto sorted=input;std::stable_sort(sorted.begin(),sorted.end(),[&](const auto& a,const auto& b){return NXTUIRules::BagBefore(mode,a.pocket,b.pocket,a.source,b.source,a.quantity,b.quantity,a.name.compare(b.name),a.key.compare(b.key));});std::string keys;for(const auto& row:sorted)keys+=row.key;
  // Quantity order is Z(999), K(8), B(2), E(2), A(1); name resolves equal units.
  const std::string golden=mode==0?"aezkb":mode==1?"abekz":"zkbea";assert(keys==golden);++sorts;
  for(const auto& a:input){assert(!NXTUIRules::BagBefore(mode,a.pocket,a.pocket,a.source,a.source,a.quantity,a.quantity,0,0));}
 }
 int discovery=0;
 for(bool seen:{false,true})for(bool caught:{false,true})for(int filter=0;filter<3;++filter){
  const bool expected=(seen||caught)&&(filter!=1||caught)&&(filter!=2||!caught);
  assert(NXTUIRules::DexVisible(seen,caught,filter,0,0,0)==expected);++discovery;
 }
 // Every source variety bit, including varieties seen only versus caught.
 for(int bit=0;bit<6;++bit){const unsigned mask=1u<<bit;
  assert(NXTUIRules::DexVisible(true,false,0,mask,0,bit+1));
  assert(NXTUIRules::DexVisible(true,false,2,mask,0,bit+1));
  assert(NXTUIRules::DexVisible(false,true,1,0,mask,bit+1));
  assert(!NXTUIRules::DexVisible(true,false,1,mask,0,bit+1));
  assert(!NXTUIRules::DexVisible(true,true,2,mask,mask,bit+1));
  assert(!NXTUIRules::DexVisible(false,false,0,mask,mask,bit+1));
  for(int other=0;other<6;++other)if(other!=bit)assert(!NXTUIRules::DexVisible(true,false,0,mask,0,other+1));
  discovery+=11;
 }
 assert(!NXTUIRules::DexVisible(true,true,0,63,63,-1));
 assert(!NXTUIRules::DexVisible(true,true,0,63,63,7));discovery+=2;
 std::cout<<"{\"sort_modes\":"<<sorts<<",\"discovery_cases\":"<<discovery<<"}";
}
'''
    with tempfile.TemporaryDirectory(prefix='nxt-ui-filters-') as directory:
        path = Path(directory)
        (path / 'test.cpp').write_text(source)
        subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=undefined', '-fno-sanitize-recover=all', '-I',
                        str(ROOT / 'Source/PokemonNXTRuntime/Public'), str(path / 'test.cpp'),
                        '-o', str(path / 'test')], check=True)
        result = json.loads(subprocess.check_output([str(path / 'test')], text=True))
    result.update(passed=True, baseline_pocket_cases=len(rows),
                  scope='Actual portable C++ UI rules; source-derived pocket fixtures; no UMG/Unreal execution',
                  source_sha256=hashlib.sha256((ROOT / 'Source/PokemonNXTRuntime/Public/NXTUIRules.h').read_bytes()).hexdigest(),
                  reference_sha256=hashlib.sha256(REFERENCE.read_bytes()).hexdigest())
    (ROOT / 'Docs/ui_filter_test_results.json').write_text(json.dumps(result, indent=2) + '\n')
    print(json.dumps(result))


if __name__ == '__main__':
    main()
