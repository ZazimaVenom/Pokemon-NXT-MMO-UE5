#pragma once
#include <algorithm>
#include <cmath>

// Source renderer timings in seconds. These rules present committed host
// coordinates; they do not move or simulate an owned creature.
namespace NXTRivalVisualRules
{
constexpr double Pi=3.14159265358979323846;
inline double Time(double Value){return std::isfinite(Value)?std::clamp(Value,0.,1000000000.):0.;}
inline double Duration(double StepSeconds)
{return std::isfinite(StepSeconds)?std::clamp(StepSeconds,.065,.14):.14;}
inline double Interpolation(double Age,double StepSeconds,bool Reduced)
{return Reduced?1.:std::clamp(Time(Age)/Duration(StepSeconds),0.,1.);}
inline bool Moving(double Age,double StepSeconds,bool PositionChanged,bool Busy,bool Reduced)
{return PositionChanged&&!Busy&&!Reduced&&std::isfinite(Age)&&Age>=0&&Age<std::max(.175,Duration(StepSeconds));}
inline int TrainerFrame(int Direction,int Frames,double Seconds,bool Walk)
{
 Direction=std::clamp(Direction,0,3);Frames=std::max(1,Frames);
 const int Base=Direction==1?1:Direction>=2?2:0;
 const int Phase=int(std::fmod(std::floor(Time(Seconds)*1000./120.),2.));
 const int Frame=Walk?(Direction==1?5:Direction>=2?7:3)+Phase:Base;
 return std::clamp(Frame,0,Frames-1);
}
inline int FollowerFrame(double Seconds,bool Reduced)
{return Reduced?0:int(std::fmod(std::floor(Time(Seconds)*1000./260.),2.));}
struct Star {double X=0,Y=0,Size=0,Opacity=0;bool Visible=false;};
inline Star Sparkle(int Index,double Seconds,bool Reduced)
{
 Star S;if(Index<0||Index>=4||(Reduced&&Index>=2))return S;
 // Standalone rival IDs are "ai:<id>", so Number(id)||0 gives seed 0.
 const double Phase=Reduced?.25+Index*.5:std::fmod(Time(Seconds)/1.8+Index*.25,1.);
 const double Angle=Index*Pi*.5;
 S.Visible=true;S.X=std::cos(Angle)*9.;S.Y=-(10.+std::sin(Angle)*6.+(Reduced?0.:Phase*5.));
 S.Opacity=Reduced?.9:.22+.78*std::pow(std::sin(Pi*Phase),2.);
 S.Size=(.7+S.Opacity*.8)*3.;return S;
}
}
