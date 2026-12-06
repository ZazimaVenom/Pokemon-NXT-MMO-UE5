#pragma once
// Portable rules shared by the Unreal subsystem and executable C++ tests.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace NXTRivalRules
{
constexpr std::size_t MaxPopulation=5000;
constexpr std::size_t MaxOwnedPerRival=120;
constexpr std::size_t MaxDetailedCreatures=MaxPopulation*MaxOwnedPerRival;
constexpr std::size_t MaxCreatureBytes=2048;
constexpr std::size_t MaxMetadataBytes=1024;
constexpr std::size_t MaxRecordBytes=MaxMetadataBytes+MaxOwnedPerRival*(MaxCreatureBytes+1);
constexpr std::size_t MaxSnapshotBytes=32u*1024u*1024u;
constexpr std::size_t RivalsPerShard=100;
constexpr std::size_t MaxShards=(MaxPopulation+RivalsPerShard-1)/RivalsPerShard;
constexpr std::size_t MaxShardBytes=25u*1024u*1024u;
static_assert(RivalsPerShard*(MaxMetadataBytes+2)+RivalsPerShard*MaxOwnedPerRival*(MaxCreatureBytes+1)+256<MaxShardBytes,"A complete 100-rival shard must fit its file bound");
inline std::size_t ShardForId(std::size_t Id){return Id>=1&&Id<=MaxPopulation? (Id-1)/RivalsPerShard:MaxShards;}
inline std::size_t ShardCount(std::size_t Population){return (std::min(Population,MaxPopulation)+RivalsPerShard-1)/RivalsPerShard;}
// The index is the population commit point. After interrupted expansion/shrink,
// the last referenced shard may still contain additional ordered records. The
// caller must validate every record/ID before retaining this committed prefix.
inline bool ValidCommittedShardPrefix(std::size_t Actual,std::size_t Expected)
{
 return Expected>=1&&Expected<=RivalsPerShard&&Actual>=Expected&&Actual<=RivalsPerShard;
}
struct FairCursor
{
 std::size_t Position=0;
 template<class Callback> void Visit(std::size_t Population,std::size_t Budget,Callback&& Fn)
 {
  Population=std::min(Population,MaxPopulation);
  if(!Population){Position=0;return;}
  Position%=Population;
  const auto Count=std::min(Budget,Population);
  for(std::size_t I=0;I<Count;++I){const auto Index=Position;Position=(Position+1)%Population;Fn(Index);}
 }
};
struct RankedCandidate {std::size_t Id=0;double Due=0;bool Busy=false;};
inline std::vector<std::size_t> SelectRankedDue(const std::vector<RankedCandidate>& Candidates,double Now,std::size_t Budget)
{
 std::vector<RankedCandidate> Due;
 if(!std::isfinite(Now)||!Budget)return {};
 // Filter before limiting the batch: a busy oldest rival must never reserve a
 // scheduler slot and starve later eligible rivals. Duplicate identities cannot
 // consume multiple slots even if a caller supplies malformed input.
 std::vector<bool> Seen(MaxPopulation+1,false);
 for(const auto& C:Candidates)
  if(C.Id>=1&&C.Id<=MaxPopulation&&!Seen[C.Id]&&!C.Busy&&std::isfinite(C.Due)&&C.Due<=Now)
  {Seen[C.Id]=true;Due.push_back(C);}
 std::sort(Due.begin(),Due.end(),[](const RankedCandidate& A,const RankedCandidate& B){return A.Due!=B.Due?A.Due<B.Due:A.Id<B.Id;});
 const auto Count=std::min(std::min(Budget,MaxPopulation),Due.size());
 std::vector<std::size_t> Result;Result.reserve(Count);
 for(std::size_t I=0;I<Count;++I)Result.push_back(Due[I].Id);
 return Result;
}
inline int RoundEven(double V)
{
 const double Low=std::floor(V),Fraction=V-Low;
 if(Fraction<.5)return int(Low);
 if(Fraction>.5)return int(Low+1);
 return std::fmod(Low,2.)==0 ? int(Low):int(Low+1);
}
inline int Elo(int Rating,int Opponent,bool Won,int K=24)
{
 Rating=std::clamp(Rating,0,10000);Opponent=std::clamp(Opponent,0,10000);K=std::clamp(K,0,10000);
 const double Expected=1./(1.+std::pow(10.,(double(Opponent)-double(Rating))/400.));
 return std::clamp(RoundEven(Rating+double(K)*((Won?1.:0.)-Expected)),0,10000);
}
inline double RankedWinChance(double StrengthA,double StrengthB)
{
 return 1./(1.+std::exp(std::clamp((StrengthB-StrengthA)/110.,-8.,8.)));
}
inline double TrainingPersonality(int Id){return .30+((Id*13)%60)/100.;}
inline double CapturePersonality(int Id){return .15+((Id*31)%55)/100.;}
inline int RankedExperience(int Id,bool Won){return std::max(8,int((Won?20:9)*(1.+TrainingPersonality(Id))));}
inline int ActivitySeconds(int Id){return 45+(Id*19)%180;}
inline const char* Tier(int Rating)
{
 if(Rating>=2100)return "Champion";
 if(Rating>=1800)return "Master";
 if(Rating>=1550)return "Platinum";
 if(Rating>=1300)return "Gold";
 if(Rating>=1100)return "Silver";
 return "Bronze";
}
inline bool CanReserveCapture(std::size_t GlobalOwned,std::size_t RivalOwned,std::size_t Reserved=0)
{
 return RivalOwned<MaxOwnedPerRival && GlobalOwned<MaxDetailedCreatures && Reserved<MaxDetailedCreatures-GlobalOwned;
}
struct StreamResult {bool Ok=false;std::size_t Bytes=0,Records=0;std::string Envelope,Error;};
// Read receives (buffer,capacity), returns bytes read. Consume receives one record.
// At most one bounded record plus a 64KiB IO buffer exists, independent of file size.
template<class Reader,class Consumer> StreamResult ReadRecordStream(Reader&& Read,Consumer&& Consume)
{
 StreamResult Result;std::vector<char> Buffer(65536);std::size_t At=0,Count=0;
 auto Next=[&](char& C)->bool
 {
  if(At==Count)
  {
   Count=Read(Buffer.data(),Buffer.size());At=0;
   if(Count>Buffer.size()){Result.Error="Reader exceeded buffer capacity";return false;}
   if(!Count)return false;
  }
  // Enforce the bound on whitespace and the trailer too, before indexing a byte.
  if(Result.Bytes>=MaxSnapshotBytes){Result.Error="Snapshot exceeds 32 MiB";return false;}
  C=Buffer[At++];++Result.Bytes;return true;
 };
 auto White=[](char C){return C==' '||C=='\n'||C=='\r'||C=='\t';};
 char C=0;std::string Prefix;
 bool Found=false;
 while(Next(C))
 {
  if(Result.Bytes>MaxSnapshotBytes){Result.Error="Snapshot exceeds 32 MiB";return Result;}
  Prefix+=C;if(Prefix.size()>512){Result.Error="Invalid snapshot header";return Result;}
  if(C=='['){Found=true;break;}
 }
 if(!Found){Result.Error="Missing records array";return Result;}
 bool NeedComma=false,AfterComma=false;
 for(;;)
 {
  do {if(!Next(C)){Result.Error="Truncated records array";return Result;}}while(White(C));
  if(Result.Bytes>MaxSnapshotBytes){Result.Error="Snapshot exceeds 32 MiB";return Result;}
  if(C==']')
  {
   if(AfterComma){Result.Error="Trailing record comma";return Result;}
   break;
  }
  if(NeedComma)
  {
   if(C!=','){Result.Error="Missing record separator";return Result;}
   NeedComma=false;AfterComma=true;continue;
  }
  if(C!='{' || Result.Records>=MaxPopulation){Result.Error="Invalid record or population";return Result;}
  std::string Record(1,C);int Depth=1;bool InString=false,Escape=false;
  while(Depth)
  {
   if(!Next(C)){Result.Error="Truncated record";return Result;}
   if(Result.Bytes>MaxSnapshotBytes || Record.size()>=MaxRecordBytes){Result.Error="Record or file exceeds limit";return Result;}
   Record+=C;
   if(InString){if(Escape)Escape=false;else if(C=='\\')Escape=true;else if(C=='\"')InString=false;continue;}
   if(C=='\"')InString=true;
   else if(C=='{'||C=='['){if(++Depth>32){Result.Error="Excessive JSON nesting";return Result;}}
   else if(C=='}'||C==']')--Depth;
  }
  if(!Consume(Record)){Result.Error="Record validation failed";return Result;}
  ++Result.Records;NeedComma=true;AfterComma=false;
 }
 std::string Suffix;
 while(Next(C))
 {
  if(Result.Bytes>MaxSnapshotBytes || Suffix.size()>512){Result.Error="Invalid snapshot trailer";return Result;}
  Suffix+=C;
 }
 if(!Result.Error.empty())return Result;
 Result.Envelope=Prefix+"]"+Suffix;Result.Ok=true;return Result;
}
}
