#include "NXTExtensionRules.h"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

int main()
{
 using namespace NXTExtensionRules;
 unsigned Checks=0;
 auto Check=[&](bool Value){++Checks;assert(Value);};
 for(unsigned Kind=0;Kind<256;++Kind)
 {
  Check(ValidKind(Kind)==(Kind<5));
  for(unsigned Bits=0;Bits<32;++Bits)
   Check(Listens(std::uint8_t(Bits),Kind)==(Kind<5&&((Bits>>Kind)&1u)!=0));
 }
 for(unsigned Kind=0;Kind<6;++Kind)for(unsigned Depth=0;Depth<10;++Depth)
  for(std::size_t Pending:{std::size_t(0),std::size_t(255),std::size_t(256),std::size_t(100000)})
  {
   Check(!Admit(false,false,Pending,Depth,Kind));
   Check(!Admit(true,true,Pending,Depth,Kind));
   Check(Admit(true,false,Pending,Depth,Kind)==(Kind<5&&Depth<=8&&Pending<256));
  }
 Check(NextSequence(0)==1);Check(NextSequence(100)==101);Check(NextSequence(INT64_MAX)==1);Check(NextSequence(-1)==1);
 Check(DrainLimit(-1)==1);Check(DrainLimit(0)==1);Check(DrainLimit(1)==1);Check(DrainLimit(100000)==64);

 Queue<std::string> Detached;
 std::string Original="first-account";
 Check(Detached.Push(Original,true,false,0));Original="changed-after-publication";
 Detached.Drain(1,[&](const std::string& Event){Check(Event=="first-account");return true;});
 Check(Detached.Size()==0);
 Check(!Detached.Push("client-input",false,false,0));
 Check(!Detached.Push("during-teardown",true,true,0));
 Check(!Detached.Push("unknown-kind",true,false,99));
 Check(Detached.Size()==0);

 Queue<int> Full;
 for(unsigned I=0;I<256;++I)Check(Full.Push(int(I),true,false,I%5));
 for(unsigned I=0;I<100;++I)Check(!Full.Push(999,true,false,0));
 Check(Full.Size()==256);int Expected=0;
 for(unsigned Batch=0;Batch<4;++Batch)
 {
  Check(Full.Drain(999,[&](const int& Event){Check(Event==Expected++);Check(Full.IsDraining());return true;})==64);
  Check(Full.Size()==256-(Batch+1)*64);Check(!Full.IsDraining());
 }
 Check(Expected==256);

 Queue<int> Recursive;Check(Recursive.Push(0,true,false,2));
 std::vector<int> Seen;unsigned NestedCalls=0,Rejected=0;
 // Force one event per drain: the queue must retain causal depth over ticks.
 while(Recursive.Size())
 {
  Check(Recursive.Drain(1,[&](const int& Event)
  {
   Seen.push_back(Event);
   const auto Nested=Recursive.Drain(64,[&](const int&){++NestedCalls;return true;});
   Check(Nested==0);
   if(!Recursive.Push(Event+1,true,false,2))++Rejected;
   return true;
  })==1);
 }
 Check(Seen.size()==9);Check(NestedCalls==0);Check(Rejected==1);
 for(unsigned I=0;I<Seen.size();++I)Check(Seen[I]==int(I));
 // A new independent root event is accepted after a terminated recursive chain.
 Check(Recursive.Push(500,true,false,2));
 Check(Recursive.Drain(64,[&](const int& Event){Check(Event==500);return true;})==1);

 Queue<int> Travel;for(int I=0;I<20;++I)Check(Travel.Push(I,true,false,0));
 unsigned Calls=0;
 Check(Travel.Drain(64,[&](const int& Event){++Calls;Check(Event==0);Travel.Clear();Check(!Travel.Push(100,true,true,0));return false;})==1);
 Check(Calls==1);Check(Travel.Size()==0);Check(!Travel.IsDraining());
 std::cout<<Checks<<" extension policy/queue checks passed\n";
}
