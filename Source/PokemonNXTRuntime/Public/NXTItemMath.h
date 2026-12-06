#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
namespace NXTItemMath {
inline int PPMaximum(int Base,int Upgrades) { return std::max(0,Base)+std::max(0,Base)*std::clamp(Upgrades,0,3)/5; }
inline int VitaminGain(const std::array<int,6>& EV,int Stat) { if(Stat<0||Stat>5)return 0;int Sum=0;for(int V:EV)Sum+=std::clamp(V,0,255);return std::max(0,std::min({10,100-EV[Stat],510-Sum})); }
inline int EffortGain(const std::array<int,6>& EV,int Stat,int Yield,int Multiplier) {if(Stat<0||Stat>5)return 0;int Sum=0;for(int V:EV)Sum+=std::clamp(V,0,255);return std::max(0,std::min({std::max(0,Yield)*std::clamp(Multiplier,1,16),255-EV[Stat],510-Sum}));}
inline int Friendship(int Current,int Amount,bool SootheBell,bool LuxuryBall) {if(Amount>0&&SootheBell)Amount=Amount*3/2;if(Amount>0&&LuxuryBall)++Amount;return std::clamp(Current+Amount,0,255);}
inline int MigrateExperience(int Experience,int OldFloor,int OldNext,int NewFloor,int NewNext) {const int OldSpan=std::max(1,OldNext-OldFloor),NewSpan=std::max(0,NewNext-NewFloor);return NewFloor+static_cast<int>(static_cast<std::int64_t>(std::clamp(Experience-OldFloor,0,OldSpan-1))*NewSpan/OldSpan);}
inline int PreservedHP(int HP,int OldMax,int NewMax) {return HP>0?std::clamp(HP+NewMax-OldMax,1,std::max(1,NewMax)):0;}
}
