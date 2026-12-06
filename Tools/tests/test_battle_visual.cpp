#include "NXTBattleVisualRules.h"
#include <cassert>
#include <iostream>
#include <limits>
int main()
{
 using namespace NXTBattleVisualRules;int Checks=0;
 auto Equal=[&](double Actual,double Expected){assert(std::abs(Actual-Expected)<1e-8);++Checks;};
 Equal(Evaluate("move",.44,true,false).X,0);Equal(Evaluate("move",.596,true,false).X,54);Equal(Evaluate("move",.596,false,false).X,-54);
 Equal(Evaluate("move",.596,true,false).Y,-22);Equal(Evaluate("move",.68,true,false).X,0);
 Equal(Evaluate("hit",.052,true,false).X,-7);Equal(Evaluate("hit",.052,true,false).Brightness,2.2);
 Equal(Evaluate("hit",.117,true,false).X,6);Equal(Evaluate("hit",.182,true,false).X,-3);Equal(Evaluate("hit",.26,true,false).X,0);
 Equal(Evaluate("faint",.24,true,false).Opacity,.3);Equal(Evaluate("faint",8,true,false).Y,14);
 Equal(Evaluate("sendout",0,true,false).Scale,.8);Equal(Evaluate("sendout",.25,true,false).Opacity,1);
 for(const auto* Cue:{"move","hit","faint","sendout","recover","unknown"})for(int I=-10;I<=1600;++I)
 {
  const double Age=I/100.;const auto P=Evaluate(Cue,Age,true,false),Mirror=Evaluate(Cue,Age,false,false),Reduced=Evaluate(Cue,Age,true,true);
  assert(std::isfinite(P.X)&&std::isfinite(P.Y)&&std::isfinite(P.Scale)&&std::isfinite(P.Opacity)&&std::isfinite(P.Brightness));++Checks;
  assert(P.Opacity>=0&&P.Opacity<=1&&P.Scale>=.8&&P.Scale<=1&&P.Brightness>=1&&P.Brightness<=2.2);++Checks;
  if(std::string(Cue)=="move"){Equal(P.X,-Mirror.X);Equal(P.Y,-Mirror.Y);}
  Equal(Reduced.X,0);Equal(Reduced.Y,0);Equal(Reduced.Opacity,1);Equal(Reduced.Scale,1);
 }
 Equal(PopupOpacity(0,false),0);Equal(PopupOpacity(.2,false),1);Equal(PopupOpacity(.8,false),.02/.164);Equal(PopupOpacity(.85,false),0);
 Equal(PopupOpacity(0,true),1);Equal(PopupOpacity(.84,true),1);Equal(PopupOpacity(.85,true),0);
 Equal(Evaluate("move",std::numeric_limits<double>::quiet_NaN(),true,false).X,0);Equal(PopupOpacity(std::numeric_limits<double>::infinity(),false),0);
 std::cout<<Checks<<" live battle presentation pose/boundary checks passed\n";
}
