#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <unordered_map>

// Engine-independent policy used by the actual host gate and portable tests.
namespace NXTAuthPolicy
{
constexpr int ProtocolVersion=3;
inline bool AllowsHostConsole(bool Authority,bool LocalController,bool HasConnection,std::size_t CommandLength=0)
{return Authority&&LocalController&&!HasConnection&&CommandLength<=2048;}
inline bool IsFingerprint(const std::string& Value)
{
 if(Value.size()!=64)return false;
 for(char C:Value)if(!((C>='0'&&C<='9')||(C>='a'&&C<='f')))return false;
 return true;
}
inline bool MatchesContent(int Protocol,const std::string& Supplied,const std::string& Expected)
{return Protocol==ProtocolVersion&&IsFingerprint(Supplied)&&IsFingerprint(Expected)&&Supplied==Expected;}

struct Config
{
 int PeerPerMinute=6;
 int GlobalPerMinute=600;
 std::size_t MaxPeers=4096;
 double IdleSeconds=300;
};
enum class Outcome { Allowed, PeerLimit, GlobalLimit, CacheFull, Invalid };
struct Result { Outcome Status=Outcome::Invalid; double WaitSeconds=0; };
struct Bucket
{
 double Tokens=0,At=0,LastSeen=0;
 bool Initialized=false;
 void Refill(double Now,int Capacity)
 {
  if(!Initialized){Initialized=true;Tokens=Capacity;At=LastSeen=Now;return;}
  Tokens=std::min(double(Capacity),Tokens+std::max(0.,Now-At)*double(Capacity)/60.);
  At=std::max(At,Now);LastSeen=std::max(LastSeen,Now);
 }
 double Wait(int Capacity)const{return std::max(0.,(1.-Tokens)*60./double(Capacity));}
};
class PeerLimiter
{
 std::unordered_map<std::string,Bucket> Peers;
 Bucket Global;
 double LastSweep=-1;
public:
 std::size_t Size()const{return Peers.size();}
 void Reset(){Peers.clear();Global=Bucket();LastSweep=-1;}
 Result Take(const std::string& Peer,double Now,const Config& Input)
 {
  if(Peer.empty()||Peer.size()>128||!std::isfinite(Now)||Now<0)return {};
  for(unsigned char C:Peer)if(C<33||C>126)return {};
  const int PeerCapacity=std::clamp(Input.PeerPerMinute,1,600);
  const int GlobalCapacity=std::clamp(Input.GlobalPerMinute,1,60000);
  const std::size_t Maximum=std::clamp<std::size_t>(Input.MaxPeers,64,65536);
  const double Idle=std::isfinite(Input.IdleSeconds)?std::clamp(Input.IdleSeconds,60.,3600.):300.;
  if(LastSweep<0||Now-LastSweep>=5.)
  {
   for(auto It=Peers.begin();It!=Peers.end();)
    if(Now-It->second.LastSeen>=Idle)It=Peers.erase(It);else ++It;
   LastSweep=std::max(LastSweep,Now);
  }
  auto It=Peers.find(Peer);
  if(It==Peers.end())
  {
   // Never evict an active limit to make room for another source address.
   if(Peers.size()>=Maximum)return {Outcome::CacheFull,5.};
   It=Peers.emplace(Peer,Bucket()).first;
  }
  Bucket& Local=It->second;Local.Refill(Now,PeerCapacity);Global.Refill(Now,GlobalCapacity);
  if(Local.Tokens<1.)return {Outcome::PeerLimit,Local.Wait(PeerCapacity)};
  if(Global.Tokens<1.)return {Outcome::GlobalLimit,Global.Wait(GlobalCapacity)};
  Local.Tokens-=1.;Global.Tokens-=1.;return {Outcome::Allowed,0.};
 }
};
}
