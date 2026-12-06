#pragma once
#include <algorithm>
#include <cmath>
#include <string>

// Presentation only: values derive from committed battle events. These rules
// never decide damage, turns, capture, HP or any authoritative state.
namespace NXTBattleVisualRules
{
struct Pose {double X=0,Y=0,Scale=1,Opacity=1,Brightness=1;};
inline double Unit(double V){return std::isfinite(V)?std::clamp(V,0.,1.):0.;}
inline double Lerp(double A,double B,double T){return A+(B-A)*Unit(T);}
inline Pose Evaluate(const std::string& Cue,double Age,bool Player,bool ReducedMotion)
{
 Pose P;if(ReducedMotion||!std::isfinite(Age)||Age<0)return P;
 if(Cue=="move"&&Age>=.44&&Age<.68)
 {const double T=(Age-.44)/.24,A=T<=.65?T/.65:(1-T)/.35;P.X=(Player?54.:-54.)*A;P.Y=(Player?-22.:22.)*A;}
 else if(Cue=="hit"&&Age<.26)
 {const double T=Age/.26;if(T<.2){P.X=Lerp(0,-7,T/.2);P.Brightness=Lerp(1,2.2,T/.2);}else if(T<.45){P.X=Lerp(-7,6,(T-.2)/.25);P.Brightness=Lerp(2.2,1,(T-.2)/.25);}else if(T<.7)P.X=Lerp(6,-3,(T-.45)/.25);else P.X=Lerp(-3,0,(T-.7)/.3);}
 else if(Cue=="faint"){const double T=Unit(Age/.24);P.Opacity=Lerp(1,.3,T);P.Y=14*T;}
 else if(Cue=="sendout"&&Age<.25){const double T=Unit(Age/.25);P.Opacity=T;P.Scale=Lerp(.8,1,T);}
 return P;
}
inline double PopupOpacity(double Age,bool ReducedMotion)
{if(!std::isfinite(Age)||Age<0||Age>=.85)return 0;if(ReducedMotion)return 1;return Age<.1476?Unit(Age/.1476):Age>.656?Unit((.82-Age)/.164):1;}
}
