#pragma once
#include <algorithm>
#include <cmath>

namespace NXTNameplateRules
{
struct Rect
{
 double X,Y,W,H;
 bool Touches(const Rect& B,double Gap=3.) const
 {
  return X<B.X+B.W+Gap&&X+W+Gap>B.X&&Y<B.Y+B.H+Gap&&Y+H+Gap>B.Y;
 }
};
// Head coordinates, label extents and screen bounds are all in local UMG units.
// Try centred, slightly offset, then up to two rows higher. Suppress crowded labels
// instead of stacking glyphs or pushing names far away from their trainers.
inline bool Place(double X,double Y,double W,double H,double ScreenW,double ScreenH,double Scale,
                  const Rect* Occupied,int Count,Rect& Out)
{
 if(!std::isfinite(X)||!std::isfinite(Y)||!std::isfinite(Scale)||Scale<=0.||
    X<0.||X>=ScreenW||Y<0.||Y>=ScreenH||W<=0.||H<=0.||ScreenW<W+12.)return false;
 const double Top=std::min(104.,ScreenH*.25);
 const auto Snap=[Scale](double V){return std::round(V*Scale)/Scale;};
 for(int Row=0;Row<3;++Row)
 {
  const double Left=X-W*.5;
  for(const double Offset:{0.,-.28,.28})
  {
   const Rect R{Snap(std::clamp(Left+Offset*W,6.,ScreenW-W-6.)),Snap(Y-H-6.-Row*(H+5.)),W,H};
   if(R.Y<Top||R.X<0.||R.X+W>ScreenW||R.Y+H>ScreenH)continue;
   bool Blocked=false;
   for(int I=0;I<Count;++I)if(R.Touches(Occupied[I])){Blocked=true;break;}
   if(!Blocked){Out=R;return true;}
  }
 }
 return false;
}
}
