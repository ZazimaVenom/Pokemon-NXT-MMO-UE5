#include "NXTRankingRules.h"
#include <cstdlib>
#include <iostream>
#include <vector>
#include <limits>
namespace R=NXTRankingRules;
int Count=0;
void Check(bool Value,const char* Message){++Count;if(!Value){std::cerr<<Message<<'\n';std::exit(1);}}
int main()
{
 for(int Id=1;Id<=R::MaxRivals;++Id)
 {
  R::Counters C;
  Check(R::Record(C,Id,true,1000+Id),"first win");
  Check(R::Record(C,Id,false,2000+Id),"subsequent loss");
  Check(C.Battles==2&&C.HumanWins==1&&C.BotWins==1&&C.Rivalry==2&&C.LastBattle==2000+Id,"personal identity counters");
 }
 R::Counters C;Check(!R::Record(C,0,true,1)&&!R::Record(C,5001,true,1),"invalid rival IDs");
 Check(!R::Record(C,1,true,-1)&&!R::Record(C,1,true,R::MaximumTimestamp+1),"invalid timestamps");
 Check(C.Battles==0&&C.LastBattle==0,"invalid result must not mutate");
 C.Battles=1;Check(!R::Record(C,1,true,1),"inconsistent loaded counters");
 C={1,1,0,1,100};Check(R::Record(C,1,false,99)&&C.LastBattle==100,"clock rollback keeps last known timestamp");
 const int Max=std::numeric_limits<int>::max();C={Max,Max,0,Max,100};
 Check(R::Record(C,1,true,101)&&R::Valid(C)&&C.HumanWins==Max,"saturated win remains bounded");
 Check(R::Record(C,1,false,102)&&R::Valid(C)&&C.BotWins==1&&C.Battles==Max,"saturated total preserves independent loss counter");
 C={Max,Max,Max,Max,100};Check(R::Record(C,5000,false,101)&&R::Valid(C),"fully saturated valid record");
 Check(!R::Valid({1,-1,2,1,100})&&!R::Valid({1,1,0,0,100}),"negative or divergent counters");
 std::vector<R::Key> Keys={{1000,1,"zoe","human:zoe"},{1200,0,"bob","human:bob"},{1000,2,"zelda","rival:2"},{1000,2,"amy","human:amy"},{1000,2,"amy","rival:1"}};
 std::sort(Keys.begin(),Keys.end(),R::Before);
 Check(Keys[0].StableId=="human:bob"&&Keys[1].StableId=="human:amy"&&Keys[2].StableId=="rival:1"&&Keys[3].StableId=="rival:2"&&Keys[4].StableId=="human:zoe","source mixed rating/wins/name order");
 int Rank=1;for(const auto& K:Keys)if(K.Rating>1000)++Rank;
 Check(Rank==2,"same-rating ties share source competition rank");
 for(int Total=0;Total<=R::MaxHumans+R::MaxRivals;Total+=25)
 {
  Check(R::PageFor(-1,Total)==0,"negative page clamp");
  Check(R::PageFor(Max,Total)==std::max(0,(Total-1)/25),"last page clamp");
 }
 Check(R::PageFor(1,26)==1&&R::PageFor(1,25)==0&&R::PageFor(9,0)==0,"page boundaries");
 Check(!R::Registered(false,1000,0,0)&&R::Registered(true,1000,0,0),"dashboard registration");
 Check(R::Registered(false,1000,1,0)&&R::Registered(false,980,0,1),"old native account progress migration");
 Check(R::AcceptObservation(true,99,10),"restored authoritative account replaces stale cache generation");
 Check(!R::AcceptObservation(false,99,10),"older scan cannot replace a newer committed callback");
 Check(R::AcceptObservation(false,99,99)&&R::AcceptObservation(false,99,100),"current and next durable generation accepted");
 std::cout<<Count<<" ranking counter/order/page/recovery checks passed\n";
}
