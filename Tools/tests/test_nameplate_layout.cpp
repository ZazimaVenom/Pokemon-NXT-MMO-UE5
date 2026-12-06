#include "NXTNameplateRules.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <vector>
// Match the global forward declaration visible in the UE5.8 test build.
struct Rect;

int main()
{
 NXTNameplateRules::Rect A{},B{};
 assert(NXTNameplateRules::Place(400,400,120,32,800,600,1,nullptr,0,A));
 assert(A.X==340&&A.Y==362);
 assert(NXTNameplateRules::Place(403,401,120,32,800,600,1,&A,1,B)&&!A.Touches(B));
 assert(!NXTNameplateRules::Place(400,120,120,32,800,600,1,nullptr,0,B));
 assert(!NXTNameplateRules::Place(-1,300,120,32,800,600,1,nullptr,0,B));
 assert(!NXTNameplateRules::Place(800,300,120,32,800,600,1,nullptr,0,B));
 assert(!NXTNameplateRules::Place(400,601,120,32,800,600,1,nullptr,0,B));
 assert(!NXTNameplateRules::Place(400,300,120,32,800,600,std::numeric_limits<double>::quiet_NaN(),nullptr,0,B));
 int Visible=0;
 for(double Scale:{.5,.75,1.,1.25,1.5,2.})
 for(double Width:{320.,640.,800.,1280.,1920.,2560.})
 {
  const double Height=Width*.75;
  std::vector<NXTNameplateRules::Rect> Taken;
  for(int I=0;I<80;++I)
  {
   const double X=std::fmod(I*239.,Width),Y=Height*(I%7+1)/8.;
   NXTNameplateRules::Rect R;
   if(!NXTNameplateRules::Place(X,Y,120+I%5*19,32,Width,Height,Scale,Taken.data(),int(Taken.size()),R))continue;
   assert(R.X>=0&&R.X+R.W<=Width&&R.Y>=0&&R.Y+R.H<=Y);
   assert(std::abs(std::round(R.X*Scale)-R.X*Scale)<1e-6);
   assert(std::abs(std::round(R.Y*Scale)-R.Y*Scale)<1e-6);
   for(const auto& Other:Taken)assert(!R.Touches(Other));
   Taken.push_back(R);++Visible;
  }
 }
 assert(Visible>500);
 std::cout<<Visible<<" placements passed across 36 DPI/viewport combinations\n";
}
