#include "NXTWorldRules.h"
#include <cstdint>
#include <iostream>
int main()
{
 std::int32_t collision,behavior,elevation,previous,fromBehavior,surf,cleared,blocked,expected;std::uint64_t count=0;
 while(std::cin>>collision>>behavior>>elevation>>previous>>fromBehavior>>surf>>cleared>>blocked>>expected)
 {
  const bool actual=NXTWorldRules::CanEnter(collision,behavior,elevation,previous,fromBehavior,surf!=0,cleared!=0,blocked!=0);
  if(actual!=(expected!=0)){std::cerr<<"Mismatch at reference case "<<count<<'\n';return 1;}++count;
 }
 if(!std::cin.eof()||count==0)return 2;
 std::cout<<"Compared "<<count<<" authoritative movement cases against original source.\n";
}
