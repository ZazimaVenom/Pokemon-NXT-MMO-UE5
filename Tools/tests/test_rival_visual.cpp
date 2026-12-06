#include "NXTRivalVisualRules.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

int main(int argc,char** argv)
{
 using namespace NXTRivalVisualRules;assert(argc==2);std::ifstream input(argv[1]);assert(input);std::string type;int checks=0;
 auto near=[](double a,double b){return std::abs(a-b)<=1e-8;};
 while(input>>type)
 {
  if(type=="trainer"){int direction,count,walk,expected;double time;input>>direction>>count>>time>>walk>>expected;assert(TrainerFrame(direction,count,time,walk!=0)==expected);++checks;}
  else if(type=="follower"){double time;int expected;input>>time>>expected;assert(FollowerFrame(time,false)==expected);assert(FollowerFrame(time,true)==0);checks+=2;}
  else if(type=="star")
  {int index,reduced,visible;double time,x,y,size,alpha;input>>index>>time>>reduced>>visible>>x>>y>>size>>alpha;const auto p=Sparkle(index,time,reduced!=0);assert(p.Visible==(visible!=0));assert(near(p.X,x)&&near(p.Y,y)&&near(p.Size,size)&&near(p.Opacity,alpha));checks+=5;}
  else {assert(false);}
  assert(input);
 }
 // Snapshot arrival boundaries: busy or reduced-motion views must never keep
 // a stopped trainer walking; a new arrival resets interpolation independently.
 for(double duration:{-.1,0.,.065,.08,.14,.16,.4,1.,10.})for(double age:{-.2,0.,.001,.064,.065,.13,.139,.14,.174,.175,.176,1.,1000.})
 {
  const auto alpha=Interpolation(age,duration,false);assert(std::isfinite(alpha)&&alpha>=0&&alpha<=1);assert(Interpolation(age,duration,true)==1);
  assert(!Moving(age,duration,true,true,false));assert(!Moving(age,duration,true,false,true));assert(!Moving(age,duration,false,false,false));
  assert(Moving(age,duration,true,false,false)==(age>=0&&age<.175));checks+=6;
 }
 for(double time:{-1.,0.,1e9,1e100,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})
 {
  assert(std::isfinite(Interpolation(time,time,false)));for(int direction=-3;direction<=6;++direction)for(int frames=-2;frames<=19;++frames){int f=TrainerFrame(direction,frames,time,true);assert(f>=0&&f<std::max(1,frames));++checks;}
  for(int i=-1;i<=4;++i){const auto s=Sparkle(i,time,false);assert(std::isfinite(s.X)&&std::isfinite(s.Y)&&std::isfinite(s.Size)&&std::isfinite(s.Opacity));assert(s.Size>=0&&s.Opacity>=0&&s.Opacity<=1);++checks;}
  ++checks;
 }
 std::cout<<checks<<" rival visual checks passed\n";
}
