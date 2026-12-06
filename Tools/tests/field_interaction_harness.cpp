#include "NXTFieldInteractionRules.h"
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>
int main(int argc,char** argv)
{
 if(argc!=2)return 2;
 std::ifstream input(argv[1]);int count=0;using namespace NXTFieldInteractionRules;
 Point player,ahead;int elevation,finder,size;
 while(input>>player.X>>player.Y>>ahead.X>>ahead.Y>>elevation>>finder>>size)
 {
  if(size<0||size>1024)return 3;
  std::vector<HiddenCandidate> rows(size);
  for(auto& row:rows)if(!(input>>row.Tile.X>>row.Tile.Y>>row.Elevation>>row.Collected>>row.RequiresItemfinder>>row.UnderfootOnly))return 4;
  int expected;if(!(input>>expected))return 5;int actual=-1,best=2;
  for(int i=0;i<size;++i){const int rank=HiddenPriority(player,ahead,elevation,rows[i],finder!=0);if(rank>=0&&rank<best){actual=i;best=rank;if(!best)break;}}
  if(actual!=expected){std::cerr<<"Reference mismatch at case "<<count<<": "<<actual<<" != "<<expected<<'\n';return 6;}++count;
 }
 HiddenCandidate distant{{std::numeric_limits<std::int32_t>::max(),std::numeric_limits<std::int32_t>::min()},0,false,false,false};
 if(HiddenPriority({0,0},{1,0},0,distant,false)!=-1)return 7;
 ++count;std::cout<<"{\"checks\":"<<count<<"}\n";return 0;
}
