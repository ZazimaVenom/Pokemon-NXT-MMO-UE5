#include "NXTRivalRules.h"
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <limits>
using namespace NXTRivalRules;
static int checks=0;
static void Check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
static StreamResult Parse(const std::string& file,std::size_t chunk,std::vector<std::string>& records,bool accept=true){std::size_t at=0;return ReadRecordStream([&](char* dest,std::size_t capacity){const auto n=std::min(std::min(chunk,capacity),file.size()-at);std::memcpy(dest,file.data()+at,n);at+=n;return n;},[&](const std::string& record){if(!accept)return false;records.push_back(record);return true;});}
int main(){try{
 FairCursor cursor;std::vector<int> visits(5000);for(int tick=0;tick<100;++tick)cursor.Visit(5000,50,[&](std::size_t i){Check(i<visits.size(),"scheduler produced out of bounds index");++visits[i];});
 for(auto n:visits)Check(n==1,"5000 rivals must each receive one visit per full 100 tick round");
 cursor.Position=4999;std::vector<std::size_t> wrap;cursor.Visit(5000,3,[&](std::size_t i){wrap.push_back(i);});Check(wrap==std::vector<std::size_t>{4999,0,1},"round must wrap without starving last rival");
 cursor.Visit(3,100,[&](std::size_t i){Check(i<3,"population reduction produced stale index");});Check(cursor.Position<3,"cursor must normalize after population reduction");cursor.Visit(0,100,[&](std::size_t){Check(false,"empty population callback");});Check(cursor.Position==0,"empty population cursor");
 std::size_t called=0;cursor.Visit(100,0,[&](std::size_t){++called;});Check(called==0,"zero budget changed simulation");cursor.Visit(6000,6000,[&](std::size_t i){Check(i<5000,"hard population cap violated");++called;});Check(called==5000,"population cap visit count");
 // A human or wild battle must not consume one of the finite ranked slots.
 {std::vector<RankedCandidate> due;for(std::size_t id=1;id<=5000;++id)due.push_back({id,double(id),id<=24});
  auto selected=SelectRankedDue(due,5000,24);Check(selected.size()==24&&selected.front()==25&&selected.back()==48,"oldest busy24 starved the ready ranked population");
  for(auto id:selected){due[id-1].Due=6000;}
  selected=SelectRankedDue(due,5000,24);Check(selected.front()==49&&selected.back()==72,"ranked round did not advance after completed work");
  Check(SelectRankedDue(due,5000,0).empty(),"zero ranked budget dispatched work");
  for(auto& c:due){c.Busy=false;c.Due=0;}Check(SelectRankedDue(due,1,6000).size()==5000,"ranked selection hard population bound");}
 {const auto nan=std::numeric_limits<double>::quiet_NaN();const std::vector<RankedCandidate> due={{3,0,false},{1,0,false},{2,0,false},{0,-1,false},{5001,-1,false},{4,20,false},{5,nan,false},{2,-5,false},{6,0,true}};
  Check(SelectRankedDue(due,10,10)==std::vector<std::size_t>{1,2,3},"ranked order, duplicate, invalid, busy or future eligibility failed");
  Check(SelectRankedDue(due,nan,10).empty(),"nonfinite current time accepted ranked dispatch");}
 // Expected Elo values computed from the original Python elo(), frozen independently.
 struct E{int a,b,win,expected;};const E eloCases[]={{1000,1000,1,1012},{1000,1000,0,988},{850,1200,1,871},{850,1200,0,847},{2000,1000,1,2000},{2000,1000,0,1976},{0,500,0,0},{0,500,1,23},{1500,1550,1,1514},{1500,1550,0,1490},{9999,10000,1,10000}};
 for(const auto& e:eloCases)Check(Elo(e.a,e.b,e.win)==e.expected,"Elo differs from baseline or upper bound policy");
 Check(Elo(1000,1000,true,32)==1016&&Elo(1000,1000,false,32)==984&&Elo(1000,1300,true,32)==1027&&Elo(1000,1300,false,32)==995,"human K32 Elo must match frozen baseline results");
 Check(Elo(std::numeric_limits<int>::min(),std::numeric_limits<int>::max(),true)==24&&Elo(std::numeric_limits<int>::max(),std::numeric_limits<int>::min(),false)==9976,"malformed Elo inputs overflowed before clamping");
 Check(RoundEven(2.5)==2&&RoundEven(3.5)==4&&RoundEven(-2.5)==-2&&RoundEven(-3.5)==-4,"bankers rounding must match Python round");
 Check(std::string(Tier(1099))=="Bronze"&&std::string(Tier(1100))=="Silver"&&std::string(Tier(1299))=="Silver"&&std::string(Tier(1300))=="Gold"&&std::string(Tier(1550))=="Platinum"&&std::string(Tier(1800))=="Master"&&std::string(Tier(2100))=="Champion","rank tier boundaries");
 Check(RankedWinChance(100,100)==.5,"equal strengths must have equal win chance");Check(RankedWinChance(1000,0)>.999&&RankedWinChance(0,1000)<.001,"stronger party ranking direction");Check(std::abs(RankedWinChance(500,620)+RankedWinChance(620,500)-1)<1e-12,"rank probability symmetry");
 Check(CanReserveCapture(5000,1),"minimum starter population should permit capture");Check(CanReserveCapture(599999,119,0),"last global creature slot must be usable");Check(!CanReserveCapture(599999,119,1),"concurrent reservation must consume last slot");Check(!CanReserveCapture(600000,1),"global storage cap violated");Check(!CanReserveCapture(5000,120),"individual storage cap violated");Check(!CanReserveCapture(std::numeric_limits<std::size_t>::max(),1),"overflow input allowed capture");
 const std::string first=R"({"id":1,"name":"comma,bracket] brace} quote\"slash\\","party":[{"species":"fr_1"}]})";
 const std::string second=R"({"id":2,"nested":{"a":[1,{"b":true}]}})";
 const std::string file="{\"schema\":2,\"records\":["+first+","+second+"]}";
 for(std::size_t chunk:std::vector<std::size_t>{1,2,3,7,63,65535,65536}){std::vector<std::string> records;auto r=Parse(file,chunk,records);Check(r.Ok&&r.Records==2&&r.Bytes==file.size(),"valid records did not survive reader chunk boundaries");Check(records==std::vector<std::string>{first,second},"stream splitter altered JSON record bytes");Check(r.Envelope=="{\"schema\":2,\"records\":[]}","envelope did not preserve schema exactly");}
 {std::vector<std::string> records;auto r=Parse("{\"schema\":2,\"records\":[]}",1,records);Check(r.Ok&&r.Records==0&&records.empty(),"zero rivals valid empty save");}
 for(const auto& invalid:std::vector<std::string>{"","{}","{\"records\":[","{\"records\":[{\"x\":\"unterminated","{\"records\":[{},]}","{\"records\":[{} {}]}","{\"records\":[17]}"}){std::vector<std::string> records;Check(!Parse(invalid,1,records).Ok,"invalid stream framing accepted");}
 {std::vector<std::string> records;auto r=Parse(file,5,records,false);Check(!r.Ok&&r.Records==0,"schema validator rejection ignored");}
 {std::vector<std::string> records;std::string deep="{\"records\":[{";for(int i=0;i<33;++i)deep+="\"a\":{";deep+="}";for(int i=0;i<33;++i)deep+="}";deep+="]}";Check(!Parse(deep,7,records).Ok,"JSON depth limit bypassed");}
 {std::vector<std::string> records;std::string huge="{\"records\":[{\"s\":\""+std::string(MaxRecordBytes,'a')+"\"}]}";Check(!Parse(huge,65536,records).Ok,"oversized record accepted");}
 {std::vector<std::string> records;std::string full="{\"schema\":2,\"records\":[";for(int i=0;i<5001;++i){if(i)full+=',';full+="{}";}full+="]}";auto r=Parse(full,11,records);Check(!r.Ok&&r.Records==5000,"population5001 allowed or wrong boundary");}
 {auto r=ReadRecordStream([](char*,std::size_t capacity){return capacity+1;},[](const std::string&){return true;});Check(!r.Ok&&r.Bytes==0,"reader returning too many bytes bypassed buffer bound");}
 {std::size_t reads=0;const std::string prefix="{\"records\":[";
  auto r=ReadRecordStream([&](char* dest,std::size_t capacity){std::memset(dest,' ',capacity);if(reads++==0)std::memcpy(dest,prefix.data(),prefix.size());return capacity;},[](const std::string&){return true;});
  Check(!r.Ok&&r.Bytes==MaxSnapshotBytes&&reads<=MaxSnapshotBytes/65536+1,"unbounded whitespace bypassed the stream byte budget");}
 // Size bound independent of session duration, including an extreme complete roster budget.
 Check(RivalsPerShard*(MaxMetadataBytes+2)+RivalsPerShard*MaxOwnedPerRival*(MaxCreatureBytes+1)+256<MaxShardBytes,"worst allowed complete shard state must fit per-file cap");
 Check(MaxDetailedCreatures==MaxPopulation*MaxOwnedPerRival,"global limit must allow every rival full120ownership");
 Check(ShardCount(0)==0&&ShardCount(1)==1&&ShardCount(100)==1&&ShardCount(101)==2&&ShardCount(5000)==50&&ShardCount(6000)==50,"shard count boundaries");
 for(std::size_t committed=1;committed<=100;++committed)
 {
  Check(ValidCommittedShardPrefix(committed,committed),"exact committed shard rejected");
  Check(ValidCommittedShardPrefix(100,committed),"intact expansion suffix prevented committed prefix recovery");
  Check(!ValidCommittedShardPrefix(committed-1,committed),"missing committed rival accepted during crash recovery");
  Check(!ValidCommittedShardPrefix(101,committed),"oversized shard accepted during crash recovery");
 }
 Check(!ValidCommittedShardPrefix(0,0)&&!ValidCommittedShardPrefix(100,101)&&!ValidCommittedShardPrefix(std::numeric_limits<std::size_t>::max(),1),"invalid committed prefix boundaries accepted");
 Check(ShardForId(0)==MaxShards&&ShardForId(1)==0&&ShardForId(100)==0&&ShardForId(101)==1&&ShardForId(5000)==49&&ShardForId(5001)==MaxShards&&ShardForId(std::numeric_limits<std::size_t>::max())==MaxShards,"stable shard identity boundaries");
 std::vector<int> shardPopulation(MaxShards);for(std::size_t id=1;id<=5000;++id)++shardPopulation[ShardForId(id)];for(int n:shardPopulation)Check(n==100,"5000identities must partition exactly100perfile");
 std::cout<<"{\"checks\":"<<checks<<",\"status\":\"PASS\"}\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<'\n';return 1;}}
