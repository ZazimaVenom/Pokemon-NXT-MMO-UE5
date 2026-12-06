#include "NXTAudioTimeline.h"
#include <iostream>
#include <iomanip>
using namespace NXTAudioTimeline;
int main(){Catalog c;std::size_t n;std::cin>>n;for(std::size_t i=0;i<n;++i){std::string k;double d;std::cin>>std::quoted(k)>>d;c.Durations[k]=d;}
 for(auto* map:{&c.Cries,&c.ReverseCries}){std::cin>>n;for(std::size_t i=0;i<n;++i){std::string k,v;std::cin>>std::quoted(k)>>std::quoted(v);(*map)[k]=v;}}
 std::cin>>n;for(std::size_t i=0;i<n;++i){std::string id,attacker,defender;bool opponent;std::size_t effects,cries;std::cin>>std::quoted(id)>>opponent>>std::quoted(attacker)>>std::quoted(defender)>>effects>>cries;Move m;
  for(std::size_t j=0;j<effects;++j){Effect e;std::cin>>std::quoted(e.Clip)>>e.Delay>>e.Pan>>e.Interval>>e.Repeat;m.Effects.push_back(e);}
  for(std::size_t j=0;j<cries;++j){Cry e;std::cin>>e.Delay>>e.Rate>>e.NoteOff>>e.ReleaseCoefficient>>e.MinimumDelay>>e.Gain>>e.Interval>>e.Repeat>>e.Defender>>e.Reverse>>e.AfterPrevious;m.Cries.push_back(e);}
  if(!std::cin){return 2;}
  const auto plan=Schedule(c,m,attacker,defender,opponent);std::cout<<"{\"id\":"<<std::quoted(id)<<",\"sounds\":[";bool first=true;
  for(const auto& s:plan){if(!first)std::cout<<',';first=false;std::cout<<"{\"clip\":"<<std::quoted(s.Clip)<<",\"at\":"<<std::setprecision(17)<<s.At<<",\"pan\":"<<s.Pan<<",\"rate\":"<<s.Rate<<",\"gain\":"<<s.Gain<<",\"noteOff\":"<<s.NoteOff<<",\"release\":"<<s.Release<<",\"isCry\":"<<(s.IsCry?"true":"false")<<'}';}std::cout<<"]}\n";
 }
}
