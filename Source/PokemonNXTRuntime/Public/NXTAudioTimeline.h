#pragma once
// Pure presentation arithmetic shared by the Unreal audio adapter and portable
// tests against the supplied original Client/app/audio.js. No game state writes.
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>
namespace NXTAudioTimeline {
struct Effect {std::string Clip;double Delay=0,Pan=0,Interval=0;int Repeat=1;};
struct Cry {double Delay=0,Rate=1,NoteOff=-1,ReleaseCoefficient=200,MinimumDelay=0,Gain=1,Interval=.2;int Repeat=1;bool Defender=false,Reverse=false,AfterPrevious=false;};
struct Move {std::vector<Effect> Effects;std::vector<Cry> Cries;};
struct Sound {std::string Clip;double At=0,Pan=0,Rate=1,Gain=1,NoteOff=-1,Release=.01;bool IsCry=false;};
struct Catalog {std::map<std::string,double> Durations;std::map<std::string,std::string> Cries,ReverseCries;};
inline double Clamp(double Value,double Low,double High){return std::max(Low,std::min(High,Value));}
inline double ReleaseSeconds(double Value){const double Factor=Clamp(Value<=1?Value:Value/256,0,255./256);return Factor>0?Clamp(std::log(.001)/std::log(Factor)/60,.01,1.5):.01;}
inline double Beat(const std::string& Cue){return Cue=="move"?.6:Cue=="hit"?.36:Cue=="sendout"||Cue=="cry"?.3:Cue=="battle_start"||Cue=="battle_end"?0:.18;}
inline std::vector<Sound> Schedule(const Catalog& Data,const Move& Definition,const std::string& Attacker,const std::string& Defender,bool Opponent){
 std::vector<Sound> Result;const double Direction=Opponent?-1:1;
 for(std::size_t I=0;I<Definition.Effects.size()&&I<48;++I){const auto& E=Definition.Effects[I];if(!Data.Durations.count(E.Clip)||!std::isfinite(E.Delay)||E.Delay<0||E.Delay>8)continue;
  const int Count=std::max(1,std::min(16,E.Repeat));const double Interval=std::isfinite(E.Interval)?Clamp(E.Interval,1./60,2):1./60;
  for(int R=0;R<Count&&Result.size()<48;++R){const double At=E.Delay+R*Interval;if(At>8)break;Sound S;S.Clip=E.Clip;S.At=At;S.Pan=std::isfinite(E.Pan)?Clamp(E.Pan/64,-1,1)*Direction:0;Result.push_back(S);}}
 double PreviousEnd=0;
 for(std::size_t I=0;I<Definition.Cries.size()&&I<8;++I){const auto& E=Definition.Cries[I];if(!std::isfinite(E.Delay)||E.Delay<0||E.Delay>8)continue;
  const auto& Mapping=E.Reverse?Data.ReverseCries:Data.Cries;auto Found=Mapping.find(E.Defender?Defender:Attacker);if(Found==Mapping.end()||!Data.Durations.count(Found->second))continue;
  const double Rate=Clamp(std::isfinite(E.Rate)&&E.Rate!=0?E.Rate:1,.5,2),NoteOff=std::isfinite(E.NoteOff)&&E.NoteOff>=0?Clamp(E.NoteOff,0,4):-1,Release=ReleaseSeconds(E.ReleaseCoefficient);
  const double Duration=std::min(Data.Durations.at(Found->second)/Rate,NoteOff<0?1e100:NoteOff+Release);
  const double Gap=Clamp(std::isfinite(E.MinimumDelay)?E.MinimumDelay:0,2./60,1),Base=E.AfterPrevious?std::max(E.Delay,PreviousEnd+Gap):E.Delay;
  const double Interval=Clamp(std::isfinite(E.Interval)&&E.Interval!=0?E.Interval:.2,.06,1);const int Count=std::max(1,std::min(4,E.Repeat));
  for(int R=0;R<Count&&Result.size()<48;++R){const double At=Base+R*Interval;if(At>8)break;PreviousEnd=At+Duration;Sound S;S.Clip=Found->second;S.At=At;S.IsCry=true;S.Pan=(E.Defender?.6:-.6)*Direction;S.Rate=Rate;S.NoteOff=NoteOff;S.Release=Release;S.Gain=Clamp(std::isfinite(E.Gain)?E.Gain:1,0,1.5);Result.push_back(S);}}
 double Latest=0;for(const auto& S:Result)Latest=std::max(Latest,S.At);const double Scale=Latest>.4?.4/Latest:1;for(auto& S:Result)S.At*=Scale;return Result;
}
}
