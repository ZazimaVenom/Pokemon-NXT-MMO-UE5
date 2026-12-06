#!/usr/bin/env python3
"""Compile the shipped portable UI rules and exercise selection/viewport regressions.

This does not run UMG or Unreal. It verifies the identity lookup, rendered-view
guard and layout math used by NXTMainWidget, including a storage page changing
while a search input keeps the old action controls alive.
"""
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#include "NXTUIRules.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>
int main() {
 using NXTUIRules::TargetIndex;
 const std::string saved="stored-42";
 assert(TargetIndex(std::vector<std::string>{"party-a",saved},saved,true)==1);
 assert(TargetIndex(std::vector<std::string>{"party-a"},saved,true)==-1);
 assert(TargetIndex(std::vector<std::string>{"party-a","party-b",saved},saved,true)==2);
 assert(TargetIndex(std::vector<std::string>{saved,"party-a"},saved,true)==0);
 assert(TargetIndex(std::vector<std::string>{"party-b","party-a"},std::string("party-a"),true)==1);
 assert(TargetIndex(std::vector<std::string>{"party-b","party-a"},std::string("party-a"),false)==0);
 assert(TargetIndex(std::vector<std::string>{},saved,true)==-1);
 assert(TargetIndex(std::vector<std::string>{},std::string(),false)==-1);
 assert(TargetIndex(std::vector<std::string>{"party-a","party-b"},saved,true)==-1);
 assert(TargetIndex(std::vector<std::string>{"party-a","party-b"},std::string("party-b"),true)==1);
 // Regression: a deferred refresh leaves a button pointing to slot 0 after
 // the owner update reorders the party. It must never act on the new slot 0.
 using NXTUIRules::ViewIsCurrent;
 std::vector<std::string> party={"party-a","party-b"};
 const auto intended=party[0];int renderedSlot=0;std::string affected;
 party={"party-b","party-a"};
 if(ViewIsCurrent(10,11,4,5))affected=party[renderedSlot];
 assert(affected.empty()&&party[renderedSlot]!=intended);
 renderedSlot=TargetIndex(party,intended,true);
 if(ViewIsCurrent(11,11,5,5))affected=party[renderedSlot];
 assert(affected==intended);
 // A replacement storage page changes its generation without changing the
 // owner revision. Old absolute-slot controls must also be rejected.
 std::vector<int> absoluteSlots={12,58};const int intendedStorage=58;
 renderedSlot=1;affected.clear();absoluteSlots={41,72};
 if(ViewIsCurrent(11,11,5,6))affected=std::to_string(absoluteSlots[renderedSlot]);
 assert(affected.empty()&&absoluteSlots[renderedSlot]!=intendedStorage);
 // Owner updates clear storage before its next page arrives. The previously
 // selected identity must remain unavailable after the guard forces rebuild.
 assert(!ViewIsCurrent(11,12,6,7));
 assert(TargetIndex(std::vector<std::string>{"party-a"},saved,true)==-1);
 // The two comparisons are independent: unchanged storage cannot authorize
 // an outdated party button, and equal owner revisions cannot authorize an
 // old storage page. Fresh matching snapshots are allowed.
 assert(!ViewIsCurrent(11,12,7,7));
 assert(ViewIsCurrent(12,12,7,7));
 // A continuously changing owner view must not trap navigation/exit controls.
 for(const char* action:{"panel","battle_page","disconnect","zoom_in","zoom_out"})assert(!NXTUIRules::RequiresCurrentView(action));
 for(const char* action:{"item","swap_storage_selected","trade_confirm","move","give","sell_selected"})assert(NXTUIRules::RequiresCurrentView(action));
 using NXTUIRules::BattleSelection;
 auto all=[](int){return true;};
 assert(BattleSelection(-1,4,0,0,all)==0);
 assert(BattleSelection(0,4,1,0,all)==1);
 assert(BattleSelection(1,4,0,1,all)==3);
 assert(BattleSelection(0,4,0,-1,all)==2);
 assert(BattleSelection(3,5,0,1,all)==4);
 assert(BattleSelection(2,5,0,1,[](int i){return i==0||i==2;})==0);
 assert(BattleSelection(-1,4,0,0,[](int i){return i==3;})==3);
 assert(BattleSelection(1,4,0,-1,[](int){return false;})==-1);
 assert(BattleSelection(-1,0,0,0,all)==-1);
 const auto desktop=NXTUIRules::Fit(1920.,1080.,48.);
 assert(desktop.CardWidth==540.&&desktop.CardHeight==820.);
 int layouts=0;
 for(double w:{320.,480.,640.,800.,1024.,1280.,1920.,2560.,3840.})
 for(double h:{240.,360.,480.,600.,720.,1080.,1440.,2160.})
 for(double footer:{0.,48.,96.,144.,192.}) {
  auto a=NXTUIRules::Fit(w,h,footer);
  assert(a.MenuWidth>0&&a.MenuWidth<=760&&a.MenuWidth<=w);
  assert(a.MenuHeight>0&&a.MenuHeight<=760&&a.MenuHeight<=h);
  assert(a.WrapWidth>0&&a.WrapWidth<=w);
  assert(a.CardWidth>0&&a.CardWidth<=540&&a.CardWidth<=w);
  assert(a.CardHeight>0&&a.CardHeight<=820&&a.CardHeight<=h);
  const double right=w+a.CardX,left=right-a.CardWidth,center=h*.5+a.CardY;
  assert(left>=-1e-8&&right<=w+1e-8);
  assert(center-a.CardHeight*.5>=-1e-8&&center+a.CardHeight*.5<=h+1e-8);
  // On desktop viewports the card also stays clear of both the header and HUD.
  if(h>=480) {
   assert(center-a.CardHeight*.5>=112.-1e-8);
   assert(center+a.CardHeight*.5<=h-std::max(80.,footer+40.)+1e-8);
  }
  ++layouts;
 }
 std::cout<<"{\"target_regressions\":10,\"stale_view_regressions\":6,\"navigation_regressions\":11,\"battle_grid_cases\":9,\"viewport_cases\":"<<layouts<<"}";
}
'''

def main():
    with tempfile.TemporaryDirectory(prefix="nxt-ui-rules-") as directory:
        path = Path(directory)
        (path / "test.cpp").write_text(SOURCE)
        subprocess.run([
            "g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=undefined", "-fno-sanitize-recover=all",
            "-I", str(ROOT / "Source/PokemonNXTRuntime/Public"),
            str(path / "test.cpp"), "-o", str(path / "test"),
        ], check=True)
        result = json.loads(subprocess.check_output([str(path / "test")], text=True))
    result.update(passed=True, scope="Shipped portable UI rules; UMG/Unreal not executed")
    (ROOT / "Docs/ui_rules_test_results.json").write_text(json.dumps(result, indent=2)+"\n")
    print(json.dumps(result))

if __name__ == "__main__":
    main()
