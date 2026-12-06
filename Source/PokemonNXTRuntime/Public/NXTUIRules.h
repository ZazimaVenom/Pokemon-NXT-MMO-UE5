#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>

namespace NXTUIRules
{
enum class LearnsetStatus { Known, Pending, Upcoming, Reminder, Reached };
inline LearnsetStatus MoveStatus(bool Known,bool Pending,int MoveLevel,int CreatureLevel,bool Reminder)
{
 if(Known)return LearnsetStatus::Known;
 if(Pending)return LearnsetStatus::Pending;
 if(MoveLevel>CreatureLevel)return LearnsetStatus::Upcoming;
 return Reminder?LearnsetStatus::Reminder:LearnsetStatus::Reached;
}
inline double ExperienceProgress(std::int64_t Experience,std::int64_t LevelStart,std::int64_t NextLevel,int Level)
{
 if(Level>=100)return 1.;
 if(NextLevel<=LevelStart)return 0.;
 return std::clamp(double(Experience-LevelStart)/double(NextLevel-LevelStart),0.,1.);
}
// Deferred editing keeps old positional controls alive. Their rendered owner
// view and storage page must both still match before an action is dispatched.
inline bool ViewIsCurrent(std::int32_t RenderedRevision,std::int32_t CurrentRevision,std::uint64_t RenderedStorage,std::uint64_t CurrentStorage)
{
 return RenderedRevision==CurrentRevision&&RenderedStorage==CurrentStorage;
}
// Local navigation does not use party/storage indices. A stale server snapshot
// must never prevent closing a panel, changing the camera or leaving the game.
inline bool RequiresCurrentView(std::string_view Action)
{
 return Action!="panel"&&Action!="battle_page"&&Action!="disconnect"&&Action!="zoom_in"&&Action!="zoom_out";
}
// An unavailable previous selection must stay unavailable until its page returns
// or the trainer explicitly chooses a new creature.
template<class Range,class Key>
int TargetIndex(const Range& Ids,const Key& Previous,bool HasPrevious)
{
 int Index=0;for(const auto& Id:Ids){if(!HasPrevious||Id==Previous)return Index;++Index;}return -1;
}
// Pocket aliases and precedence match the standalone itemPocket function.
inline int BagPocket(int NativePocket,std::string_view Pocket,bool Key,std::string_view Effect)
{
 if(Key||NativePocket==2||Pocket=="key-items"||Pocket=="key")return 2;
 if(NativePocket==3||Pocket=="poke-balls"||Pocket=="balls"||Effect=="capture")return 3;
 if(NativePocket==4||Pocket=="tm-hm"||Pocket=="machines"||Effect=="machine")return 4;
 if(NativePocket==5||Pocket=="berries")return 5;
 return 1;
}
inline bool BagBefore(int Sort,int PocketA,int PocketB,int SourceA,int SourceB,int QuantityA,int QuantityB,int NameOrder,int KeyOrder)
{
 if(Sort==2&&QuantityA!=QuantityB)return QuantityA>QuantityB;
 if(Sort==0){if(PocketA!=PocketB)return PocketA<PocketB;if(SourceA!=SourceB)return SourceA<SourceB;}
 return NameOrder!=0?NameOrder<0:KeyOrder<0;
}
inline bool DexVisible(bool Seen,bool Caught,int Filter,unsigned SeenMask,unsigned CaughtMask,int Variety)
{
 if(!(Seen||Caught)||(Filter==1&&!Caught)||(Filter==2&&Caught))return false;
 if(Variety<0||Variety>6)return false;
 if(Variety==0)return true;
 const unsigned Bit=1u<<(Variety-1);
 return Filter==1?(CaughtMask&Bit)!=0:Filter==2?((SeenMask&Bit)!=0&&(CaughtMask&Bit)==0):((SeenMask|CaughtMask)&Bit)!=0;
}
// Two-column command grid. Prefer the requested row/column, then scan for
// an enabled alternative. An empty or locked grid has no selection.
template<class Predicate>
inline int BattleSelection(int Current,int Count,int DX,int DY,Predicate Enabled)
{
 if(Count<=0)return -1;
 if(Current>=0&&Current<Count)
 {
  if(DY!=0)
  {
   const int Rows=(Count+1)/2;
   for(int Step=1;Step<Rows;++Step)
   {
    const int Row=(Current/2+(DY<0?-Step:Step)+Rows)%Rows;
    const int Same=Row*2+Current%2;
    if(Same<Count&&Enabled(Same))return Same;
    const int Other=Same^1;
    if(Other<Count&&Enabled(Other))return Other;
   }
  }
  if(DX!=0)
  {
   const int Across=Current^1;
   if(Across<Count&&Enabled(Across))return Across;
  }
  if(Enabled(Current))return Current;
 }
 for(int I=0;I<Count;++I)if(Enabled(I))return I;
 return -1;
}
struct Layout
{
 double MenuWidth,MenuHeight,WrapWidth,CardWidth,CardHeight,CardX,CardY;
};
inline Layout Fit(double Width,double Height,double ActionsHeight)
{
 Width=std::max(1.0,Width);Height=std::max(1.0,Height);
 const double Margin=std::min({24.0,Width*.05,Height*.05});
 const double Top=std::min(112.0,Height*.25);
 const double Footer=std::min(std::max(80.0,ActionsHeight+40.0),std::max(0.0,Height-Top-1.0));
 const double Space=std::max(1.0,Height-Top-Footer);
 return {std::min(760.0,std::max(1.0,Width-2*Margin)),std::min(760.0,std::max(1.0,Height-2*Margin)),std::max(1.0,Width-2*Margin),std::min(540.0,std::max(1.0,Width-2*Margin)),std::min(820.0,Space),-Margin,Top+Space*.5-Height*.5};
}
}
