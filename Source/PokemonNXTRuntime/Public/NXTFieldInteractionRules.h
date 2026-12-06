#pragma once
#include <cstdint>

// Source adventure.hidden_at selection policy, independent of Unreal types.
// The caller supplies the host's validated position and current-map candidates.
namespace NXTFieldInteractionRules
{
struct Point { std::int32_t X=0,Y=0; };
struct HiddenCandidate
{
 Point Tile;
 std::int32_t Elevation=0;
 bool Collected=false,RequiresItemfinder=false,UnderfootOnly=false;
};
inline bool Same(Point A,Point B){return A.X==B.X&&A.Y==B.Y;}
// Lower rank wins; an ineligible or distant pickup has no rank.
inline int HiddenPriority(Point Player,Point Ahead,std::int32_t Elevation,const HiddenCandidate& Pickup,bool Itemfinder)
{
 if(Pickup.Collected||(Pickup.RequiresItemfinder&&!Itemfinder))return -1;
 const bool Underfoot=Same(Pickup.Tile,Player);
 if(!Underfoot&&(!Same(Pickup.Tile,Ahead)||Pickup.UnderfootOnly))return -1;
 if(Pickup.Elevation!=0&&Pickup.Elevation!=Elevation)return -1;
 return Underfoot?0:1;
}
}
