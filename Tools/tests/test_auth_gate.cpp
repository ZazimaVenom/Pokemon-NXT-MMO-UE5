#include "NXTAuthPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

using namespace NXTAuthPolicy;
static int Checks=0;
#define CHECK(Expression) do { ++Checks; if(!(Expression)){std::cerr << "Failed at " << __LINE__ << ": " << #Expression << '\n';std::exit(1);} } while(false)
int main()
{
 for(int Authority=0;Authority<2;++Authority)
  for(int Local=0;Local<2;++Local)
   for(int Connection=0;Connection<2;++Connection)
    CHECK(AllowsHostConsole(Authority,Local,Connection)==bool(Authority&&Local&&!Connection));
 CHECK(AllowsHostConsole(true,true,false,2048));
 CHECK(!AllowsHostConsole(true,true,false,2049));
 CHECK(!AllowsHostConsole(true,false,true,0));
 CHECK(!AllowsHostConsole(false,true,true,0));
 const std::string Hash(64,'a');
 CHECK(MatchesContent(ProtocolVersion,Hash,Hash));
 CHECK(!MatchesContent(1,Hash,Hash));
 CHECK(!MatchesContent(2,Hash,Hash));
 CHECK(!MatchesContent(ProtocolVersion+1,Hash,Hash));
 CHECK(!MatchesContent(ProtocolVersion,std::string(64,'b'),Hash));
 CHECK(!MatchesContent(ProtocolVersion,std::string(64,'A'),Hash));
 CHECK(!MatchesContent(ProtocolVersion,std::string(64,'g'),Hash));
 CHECK(!MatchesContent(ProtocolVersion,std::string(63,'a'),Hash));
 CHECK(!MatchesContent(ProtocolVersion,std::string(65,'a'),Hash));
 CHECK(!MatchesContent(ProtocolVersion,"",""));

 Config C;PeerLimiter L;
 for(int I=0;I<6;++I)CHECK(L.Take("203.0.113.1",10,C).Status==Outcome::Allowed);
 auto Denied=L.Take("203.0.113.1",10,C);CHECK(Denied.Status==Outcome::PeerLimit);CHECK(Denied.WaitSeconds==10.);
 // Reconnecting with the same server-derived address receives the same bucket.
 CHECK(L.Take("203.0.113.1",19,C).Status==Outcome::PeerLimit);
 CHECK(L.Take("203.0.113.1",20,C).Status==Outcome::Allowed);
 CHECK(L.Take("203.0.113.1",20,C).Status==Outcome::PeerLimit);
 CHECK(L.Take("203.0.113.2",20,C).Status==Outcome::Allowed);
 CHECK(L.Size()==2);
 // Rollback in a clock cannot grant extra attempts or destroy the refill anchor.
 CHECK(L.Take("203.0.113.1",15,C).Status==Outcome::PeerLimit);
 CHECK(L.Take("203.0.113.1",29,C).Status==Outcome::PeerLimit);
 CHECK(L.Take("203.0.113.1",30,C).Status==Outcome::Allowed);
 for(int I=0;I<6;++I)CHECK(L.Take("203.0.113.1",1000,C).Status==Outcome::Allowed);
 CHECK(L.Take("203.0.113.1",1000,C).Status==Outcome::PeerLimit);
 CHECK(L.Size()==1);

 L.Reset();C.GlobalPerMinute=2;
 CHECK(L.Take("a",0,C).Status==Outcome::Allowed);
 CHECK(L.Take("b",0,C).Status==Outcome::Allowed);
 CHECK(L.Take("c",0,C).Status==Outcome::GlobalLimit);
 CHECK(L.Take("c",29,C).Status==Outcome::GlobalLimit);
 CHECK(L.Take("c",30,C).Status==Outcome::Allowed);
 CHECK(L.Take("d",30,C).Status==Outcome::GlobalLimit);

 // A blocked peer cannot drain the independent global budget.
 L.Reset();C.PeerPerMinute=1;C.GlobalPerMinute=3;
 CHECK(L.Take("a",0,C).Status==Outcome::Allowed);
 for(int I=0;I<1000;++I)CHECK(L.Take("a",0,C).Status==Outcome::PeerLimit);
 CHECK(L.Take("b",0,C).Status==Outcome::Allowed);
 CHECK(L.Take("c",0,C).Status==Outcome::Allowed);
 CHECK(L.Take("d",0,C).Status==Outcome::GlobalLimit);

 // The cache never evicts live entries to hand a reconnect a new allowance.
 L.Reset();C=Config();C.MaxPeers=64;C.GlobalPerMinute=60000;C.IdleSeconds=60;
 for(int I=0;I<64;++I)CHECK(L.Take("peer"+std::to_string(I),0,C).Status==Outcome::Allowed);
 CHECK(L.Size()==64);CHECK(L.Take("new-peer",0,C).Status==Outcome::CacheFull);
 CHECK(L.Take("peer0",59,C).Status==Outcome::Allowed);
 CHECK(L.Take("new-peer",59,C).Status==Outcome::CacheFull);
 CHECK(L.Take("new-peer",65,C).Status==Outcome::Allowed);
 CHECK(L.Size()==2);

 // Live config tightening clamps tokens; invalid inputs cannot grow state.
 L.Reset();C=Config();CHECK(L.Take("peer",0,C).Status==Outcome::Allowed);
 C.PeerPerMinute=1;CHECK(L.Take("peer",0,C).Status==Outcome::Allowed);
 CHECK(L.Take("peer",0,C).Status==Outcome::PeerLimit);
 const auto Before=L.Size();
 CHECK(L.Take("",0,C).Status==Outcome::Invalid);
 CHECK(L.Take(std::string(129,'x'),0,C).Status==Outcome::Invalid);
 CHECK(L.Take("has space",0,C).Status==Outcome::Invalid);
 CHECK(L.Take("bad\npeer",0,C).Status==Outcome::Invalid);
 CHECK(L.Take("peer",-1,C).Status==Outcome::Invalid);
 CHECK(L.Take("peer",std::numeric_limits<double>::quiet_NaN(),C).Status==Outcome::Invalid);
 CHECK(L.Take("peer",std::numeric_limits<double>::infinity(),C).Status==Outcome::Invalid);
 CHECK(L.Size()==Before);
 L.Reset();CHECK(L.Size()==0);
 std::cout << Checks << " native content-identity/auth-rate policy checks passed\n";
}
