#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>

// Portable rules shared by the native implementation and executable tests.
namespace NXTRankingRules
{
constexpr int MaxRivals=5000;
constexpr int MaxHumans=100000;
constexpr int PageSize=25;
constexpr std::int64_t MaximumTimestamp=253402300799LL;
struct Counters
{
 std::int32_t Battles=0,HumanWins=0,BotWins=0,Rivalry=0;
 std::int64_t LastBattle=0;
};
inline bool Valid(const Counters& V)
{
 const auto Total=std::min<std::int64_t>(std::numeric_limits<std::int32_t>::max(),std::int64_t(V.HumanWins)+V.BotWins);
 return V.Battles>=0&&V.HumanWins>=0&&V.BotWins>=0&&V.Rivalry==V.Battles&&V.Battles==Total
  &&V.LastBattle>=0&&V.LastBattle<=MaximumTimestamp;
}
inline bool Record(Counters& V,int RivalId,bool HumanWon,std::int64_t Timestamp)
{
 if(RivalId<1||RivalId>MaxRivals||Timestamp<0||Timestamp>MaximumTimestamp||!Valid(V))return false;
 if(V.Battles<std::numeric_limits<std::int32_t>::max())++V.Battles;
 auto& Wins=HumanWon?V.HumanWins:V.BotWins;
 if(Wins<std::numeric_limits<std::int32_t>::max())++Wins;
 V.Rivalry=V.Battles;V.LastBattle=std::max(V.LastBattle,Timestamp);
 return true;
}
struct Key
{
 int Rating=1000,Wins=0;
 std::string FoldedName,StableId;
};
inline bool Before(const Key& A,const Key& B)
{
 if(A.Rating!=B.Rating)return A.Rating>B.Rating;
 if(A.Wins!=B.Wins)return A.Wins>B.Wins;
 if(A.FoldedName!=B.FoldedName)return A.FoldedName<B.FoldedName;
 return A.StableId<B.StableId;
}
inline int PageFor(int Requested,int Total)
{
 return std::clamp(Requested,0,std::max(0,(std::max(0,Total)-1)/PageSize));
}
inline bool Registered(bool Explicit,int Rating,int Wins,int Losses)
{
 // Existing native accounts with competitive progress migrate without a reset.
 return Explicit||Rating!=1000||Wins>0||Losses>0;
}
inline bool AcceptObservation(bool Unverified,std::int64_t Existing,std::int64_t Incoming)
{return Unverified||Incoming>=Existing;}
}
