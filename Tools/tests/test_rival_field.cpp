#include "NXTRivalFieldRules.h"
#include <cassert>
#include <iostream>
using namespace NXTRivalFieldRules;
int main()
{
 char Kind;int Cases=0;
 while(std::cin>>Kind)
 {
  ++Cases;
  if(Kind=='C')
  {
   std::string Map;int N,Limit,Old;std::cin>>Map>>N>>Limit>>Old;std::vector<Resident> Residents(N);for(auto& R:Residents)std::cin>>R.Id>>R.Tile.X>>R.Tile.Y;
   std::vector<int> Previous(Old);for(auto& V:Previous)std::cin>>V;int Count;std::cin>>Count;std::vector<int> Expected(Count);for(auto& V:Expected)std::cin>>V;
   assert(Cohort(Map,Residents,Previous,Limit)==Expected);
  }
  else if(Kind=='S')
  {
   int N,A,Id,Spacing;Point Current,Expected;std::cin>>N>>A>>Current.X>>Current.Y>>Id>>Spacing;std::vector<Point> Points(N),Anchors(A);for(auto& P:Points)std::cin>>P.X>>P.Y;for(auto& P:Anchors)std::cin>>P.X>>P.Y;std::cin>>Expected.X>>Expected.Y;
   assert(SpacedPoint(Points,Anchors,Current,Id,Spacing)==Expected);
  }
  else if(Kind=='W'){bool Current,Next,Heading;int D,R,Expected;std::cin>>Current>>Next>>Heading>>D>>R>>Expected;assert(StepWeight(Current,Next,Heading,D,R)==Expected);}
  else if(Kind=='T')
  {
   bool Valid;double Level,Q90,Now,Entered,Due;int Losses,Wins,Expected;TravelSettings S;
   std::cin>>Valid>>Level>>Q90>>Losses>>Wins>>Now>>Entered>>Due>>S.LossRetreats>>S.SafeMargin>>S.ProgressMargin>>S.WinTarget>>S.MinimumDwell>>S.RetreatDwell>>Expected;
   assert(int(Reason(Valid,Level,Q90,Losses,Wins,Now,Entered,Due,S))==Expected);
  }
  else if(Kind=='F'){int Config,N,Expected;std::cin>>Config>>N>>Expected;assert(ResidentFloor(Config,N)==Expected);}
  else if(Kind=='D'){int Why,N,Floor;bool Expected;std::cin>>Why>>N>>Floor>>Expected;assert(MayDepart(TravelReason(Why),N,Floor)==Expected);}
  else if(Kind=='L'){int Id,Count,Expected;TravelSettings S;std::cin>>Id>>Count>>S.Minimum>>S.Maximum>>Expected;assert(TravelDelay(Id,Count,S)==Expected);}
  else assert(false);
  assert(!std::cin.fail());
 }
 for(int Count=0;Count<=256;++Count)for(int Page=-5;Page<=15;++Page)
 {const int P=ActivityPage(Page,Count);assert(P>=0&&P<=10);assert(Count==0||P*25<Count);++Cases;}
 const auto Bad=Clamp({-1,-2,0,0,0,0,0,99999,0,0});assert(Bad.Minimum==60&&Bad.Maximum==60&&Bad.RetreatDwell==60&&Bad.Floor==1);
 const std::vector<Resident> Duplicate={{1,{0,0}},{1,{1,1}},{2,{4,4}}};assert(Cohort("test",Duplicate,{1,1,99999},32)==std::vector<int>({1,2}));
 std::cout<<"{\"cases\":"<<Cases+2<<",\"passed\":true}"<<std::endl;
}
