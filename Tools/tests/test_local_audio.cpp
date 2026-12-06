#include "NXTLocalAudioRules.h"
#include <cassert>
#include <limits>
#include <iostream>
int main()
{
 using namespace NXTLocalAudioRules;
 int Checks=0;auto Same=[&](float Actual,float Expected){assert(std::abs(Actual-Expected)<.00001f);++Checks;};
 Same(Level(-10,.8f),0);Same(Level(10,.8f),1);Same(Level(.37f,.8f),.37f);
 Same(Level(std::numeric_limits<float>::quiet_NaN(),.8f),.8f);
 Same(Level(std::numeric_limits<float>::infinity(),.6f),.6f);
 for(int I=0;I<=100;++I){const float L=I/100.f;Same(MasterGain(L,false,false,true),L);Same(MasterGain(L,true,false,true),0);Same(MasterGain(L,false,true,false),0);Same(MasterGain(L,false,false,false),L);Same(ChannelGain(L,.5f,false,true,true),L*.5f);}
 Same(ChannelGain(.8f,.65f,false,true,true),.52f);Same(ChannelGain(.8f,.65f,false,true,false),0);
 Same(ChannelGain(.8f,-4,false,false,true),0);Same(ChannelGain(4,2,false,false,true),1);
 std::cout<<Checks<<" live mixer normalization/focus/mute gain cases passed\n";
}
