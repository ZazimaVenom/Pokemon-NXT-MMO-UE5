#pragma once
#include <algorithm>

// Unit system matches the 1280 x 448 field. Bounds are the exclusive right
// and bottom edges of the non-transparent source pixels (Pillow getbbox).
namespace NXTBattleFraming
{
struct Rect { double X,Y,W,H; };
inline Rect Place(bool Player,bool Mirror,double L,double T,double R,double B,double Width,double Height)
{
 if(!(L>=0&&T>=0&&L<R&&T<B&&R<=Width&&B<=Height&&Width<=2048&&Height<=2048))
  return Player?Rect{148,118,320,320}:Rect{836,0,240,240};
 const double Scale=std::min((Player?244.:204.)/(B-T),(Player?348.:268.)/(R-L));
 const double Step=std::min(Player?6.:5.,Scale);
 const double Center=Mirror?Width-(L+R)*.5:(L+R)*.5;
 return {(Player?308.:956.)-Center*Step,(Player?416.:220.)-B*Step,Width*Step,Height*Step};
}
}
