#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

namespace NXTExtensionRules
{
constexpr std::size_t EventKinds=5;
constexpr std::size_t MaximumExtensions=32;
constexpr std::size_t MaximumPending=256;
constexpr unsigned MaximumCausalDepth=8;
constexpr unsigned MaximumDrain=64;
constexpr bool ValidKind(unsigned Kind){return Kind<EventKinds;}
constexpr std::uint8_t Mask(unsigned Kind){return ValidKind(Kind)?std::uint8_t(1u<<Kind):0;}
constexpr bool Listens(std::uint8_t Subscriptions,unsigned Kind){return (Subscriptions&Mask(Kind))!=0;}
constexpr bool Admit(bool Host,bool Stopping,std::size_t Pending,unsigned CausalDepth,unsigned Kind)
{return Host&&!Stopping&&ValidKind(Kind)&&Pending<MaximumPending&&CausalDepth<=MaximumCausalDepth;}
constexpr unsigned DrainLimit(int Requested)
{return Requested<1?1u:Requested>int(MaximumDrain)?MaximumDrain:unsigned(Requested);}
constexpr std::int64_t NextSequence(std::int64_t Current)
{return Current<0||Current>=INT64_MAX?1:Current+1;}

// Production queue, also used by the portable regression harness. Nested
// publications retain causal depth across later drains, so a handler cannot
// make an infinite ping-pong chain merely by waiting for the next tick.
template<class T> class Queue
{
 struct Record{T Event;unsigned Depth;};
 std::deque<Record> Pending;
 unsigned CurrentDepth=0;
 bool Draining=false;
public:
 bool Push(const T& Event,bool Host,bool Stopping,unsigned Kind)
 {
  const unsigned Depth=Draining?CurrentDepth+1:0;
  if(!Admit(Host,Stopping,Pending.size(),Depth,Kind))return false;
  Pending.push_back({Event,Depth});return true;
 }
 template<class Consumer> unsigned Drain(int Requested,Consumer&& Consume)
 {
  if(Draining)return 0;
  Draining=true;unsigned Count=0;
  const unsigned Limit=DrainLimit(Requested);
  while(Count<Limit&&!Pending.empty())
  {
   Record Current=std::move(Pending.front());Pending.pop_front();CurrentDepth=Current.Depth;++Count;
   if(!Consume(Current.Event)){Pending.clear();break;}
  }
  CurrentDepth=0;Draining=false;return Count;
 }
 void Clear(){Pending.clear();}
 std::size_t Size() const{return Pending.size();}
 bool IsDraining() const{return Draining;}
};
}
