#pragma once
#include <algorithm>
#include <cmath>

// Shared by the live client mixer and the portable boundary tests.
namespace NXTLocalAudioRules
{
inline float Level(float Value,float Fallback)
{
 return std::isfinite(Value)?std::clamp(Value,0.f,1.f):std::clamp(Fallback,0.f,1.f);
}
inline float MasterGain(float Master,bool Muted,bool MuteUnfocused,bool Foreground)
{
 return Muted||(MuteUnfocused&&!Foreground)?0.f:Level(Master,0.f);
}
inline float ChannelGain(float Master,float Channel,bool Muted,bool MuteUnfocused,bool Foreground)
{
 return MasterGain(Master,Muted,MuteUnfocused,Foreground)*Level(Channel,0.f);
}
}
