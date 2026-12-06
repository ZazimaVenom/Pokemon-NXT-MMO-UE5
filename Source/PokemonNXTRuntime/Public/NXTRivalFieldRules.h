#pragma once
// Bounded portable versions of the standalone's cohort, travel and step rules.
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
namespace NXTRivalFieldRules
{
struct Point {int X=0,Y=0;bool operator==(Point P)const{return X==P.X&&Y==P.Y;}};
inline int Distance(Point A,Point B){return std::max(std::abs(A.X-B.X),std::abs(A.Y-B.Y));}
inline std::uint32_t MapRank(const std::string& Map,int Id)
{std::uint32_t Salt=0;for(std::size_t I=0;I<Map.size();++I)Salt+=std::uint32_t(I+1)*static_cast<unsigned char>(Map[I]);return std::uint32_t(Id)*1103515245u+Salt*2654435761u;}
struct Resident {int Id=0;Point Tile;};
inline std::vector<int> Cohort(const std::string& Map,const std::vector<Resident>& Residents,const std::vector<int>& Previous,int Limit)
{
 Limit=std::clamp(Limit,0,32);std::vector<int> Result;
 auto Find=[&](int Id)->const Resident*{for(const auto& R:Residents)if(R.Id==Id)return &R;return nullptr;};
 for(int Id:Previous)if(int(Result.size())<Limit&&Find(Id)&&std::find(Result.begin(),Result.end(),Id)==Result.end())Result.push_back(Id);
 while(int(Result.size())<Limit)
 {
  const Resident* Best=nullptr;int BestDistance=-1;
  for(const auto& R:Residents)
  {
   if(R.Id<1||R.Id>5000||std::find(Result.begin(),Result.end(),R.Id)!=Result.end())continue;
   int D=Result.empty()?0:2147483647;for(int Id:Result)D=std::min(D,Distance(R.Tile,Find(Id)->Tile));
   if(!Best||D>BestDistance||(D==BestDistance&&(MapRank(Map,R.Id)<MapRank(Map,Best->Id)||(MapRank(Map,R.Id)==MapRank(Map,Best->Id)&&R.Id<Best->Id)))){Best=&R;BestDistance=D;}
  }
  if(!Best)break;
  Result.push_back(Best->Id);
 }
 return Result;
}
inline std::uint32_t SpacingTie(Point P,int Id)
{return (std::uint32_t(P.X)*73856093u^std::uint32_t(P.Y)*19349663u^std::uint32_t(Id)*83492791u)&65535u;}
inline Point SpacedPoint(const std::vector<Point>& Points,const std::vector<Point>& Anchors,Point Current,int Id,int Spacing)
{
 Spacing=std::clamp(Spacing,2,64);auto Separation=[&](Point P){int D=Anchors.empty()?Spacing:2147483647;for(Point A:Anchors)D=std::min(D,Distance(P,A));return D;};
 if(std::find(Points.begin(),Points.end(),Current)!=Points.end()&&Separation(Current)>=Spacing)return Current;
 Point Best=Current;int BestDistance=-1;std::uint32_t BestTie=0;
 for(Point P:Points){const int D=Separation(P);const auto Tie=SpacingTie(P,Id);if(D>BestDistance||(D==BestDistance&&Tie<BestTie)){Best=P;BestDistance=D;BestTie=Tie;}}
 return Best;
}
inline int StepWeight(bool CurrentTraining,bool NextTraining,bool SameHeading,int AnchorDistance,int Radius)
{Radius=std::clamp(Radius,2,128);int Weight=CurrentTraining&&NextTraining?4:1;if(SameHeading)Weight+=2;if(AnchorDistance<=std::max(2,Radius/2))Weight+=2;else if(AnchorDistance>=Radius-1)Weight=std::max(1,Weight-1);return Weight;}
inline int ResidentFloor(int Configured,int TrainingPoints)
{return std::min(std::clamp(Configured,1,32),std::max(2,std::max(0,TrainingPoints)/8));}
struct TravelSettings
{
 int Minimum=180,Maximum=540,LossRetreats=2,SafeMargin=4,ProgressMargin=4,WinTarget=4,MinimumDwell=240,RetreatDwell=60,Floor=6,DepartureSeconds=90;
};
inline TravelSettings Clamp(TravelSettings S)
{S.Minimum=std::clamp(S.Minimum,60,86400);S.Maximum=std::clamp(S.Maximum,S.Minimum,86400);S.LossRetreats=std::clamp(S.LossRetreats,1,100);S.SafeMargin=std::clamp(S.SafeMargin,1,50);S.ProgressMargin=std::clamp(S.ProgressMargin,1,50);S.WinTarget=std::clamp(S.WinTarget,1,1000);S.MinimumDwell=std::clamp(S.MinimumDwell,60,86400);S.RetreatDwell=std::clamp(S.RetreatDwell,15,S.MinimumDwell);S.Floor=std::clamp(S.Floor,1,32);S.DepartureSeconds=std::clamp(S.DepartureSeconds,30,3600);return S;}
enum class TravelReason {None,Repair,Unsafe,Retreat,Progress,Routine};
inline TravelReason Reason(bool ValidMap,double Level,double Q90,int Losses,int Wins,double Now,double Entered,double NextTravel,TravelSettings Input)
{
 const auto S=Clamp(Input);if(!ValidMap)return TravelReason::Repair;
 if(Q90>Level+S.SafeMargin+std::min(6,int(Level/20.)))return TravelReason::Unsafe;
 const double Dwell=std::max(0.,Now-Entered);
 if(Losses>=S.LossRetreats)return Dwell>=S.RetreatDwell?TravelReason::Retreat:TravelReason::None;
 if(Q90+S.ProgressMargin<=Level&&(Wins>=S.WinTarget||Level-Q90>=8)&&Dwell>=S.MinimumDwell)return TravelReason::Progress;
 return Now>=NextTravel&&Dwell>=S.MinimumDwell?TravelReason::Routine:TravelReason::None;
}
inline bool MayDepart(TravelReason Reason,int Residents,int Floor)
{return Reason!=TravelReason::None&&(Reason==TravelReason::Repair||Reason==TravelReason::Unsafe||Residents>Floor);}
inline int TravelDelay(int Id,int Count,TravelSettings Input)
{const auto S=Clamp(Input);const std::uint64_t Salt=std::uint64_t(std::max(0,Id))*97u+std::uint64_t(std::max(0,Count))*53u;return S.Minimum+int(Salt % std::uint64_t(S.Maximum-S.Minimum+1));}
inline int ActivityPage(int Requested,int Count){return std::clamp(Requested,0,std::max(0,(std::clamp(Count,0,256)-1)/25));}
}
