#pragma once
#include <cstdint>

/** Portable tile rules used by the authoritative field service. Keeping the
 * full behavior integer is required: the supplied maps contain 9-bit values. */
namespace NXTWorldRules
{
inline constexpr bool IsWater(std::int32_t Behavior)
{
 return Behavior==16||Behavior==17||Behavior==18||Behavior==19||Behavior==21||Behavior==26||Behavior==27;
}
inline constexpr bool CanEnter(std::int32_t Collision,std::int32_t Behavior,std::int32_t Elevation,
 std::int32_t FromElevation,std::int32_t FromBehavior,bool Surf,bool CollisionOverride,bool ObjectBlocked)
{
 if(ObjectBlocked||(Collision!=0&&!CollisionOverride)||(!Surf&&IsWater(Behavior)))return false;
 if(Surf&&(Behavior==19||(Behavior>=56&&Behavior<=59)))return false;
 if(FromElevation<0||Elevation==0||Elevation==15||FromElevation==0||FromElevation==15||Elevation==FromElevation)return true;
 return Surf&&((Elevation==1&&FromElevation==3)||(Elevation==3&&FromElevation==1))&&(IsWater(Behavior)!=IsWater(FromBehavior));
}
}
