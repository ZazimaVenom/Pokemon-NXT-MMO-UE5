#include "NXTHostControlPolicy.h"
#include "NXTAccountWritePolicy.h"
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>

int main()
{
 using namespace NXTHostControlPolicy;
 int checks=0;
 auto Check=[&](bool Value){assert(Value);++checks;};
 Check(LoginAllowed(false,0,false,100));
 Check(!LoginAllowed(true,0,false,100));
 Check(!LoginAllowed(true,101,false,100));
 Check(LoginAllowed(true,100,false,100));
 Check(LoginAllowed(true,99,false,100));
 Check(!LoginAllowed(false,0,true,100));
 Check(!LoginAllowed(true,99,true,100));
 Check(LoginAllowed(false,101,false,100)); // unban ignores the former expiration.
 Check(SnapshotGuard(5,9,5,9));
 Check(!SnapshotGuard(5,9,6,9));
 Check(!SnapshotGuard(5,9,5,10));
 Check(!SnapshotGuard(0,0,0,0));
 // A journal is cleared only after every slot for every account is verified.
 // Interrupt each possible account write. Durable replay completes the same
 // desired snapshots, never performs a second logical grant/reset.
 for(int Count:{1,2,100,1000})
 {
  for(int Failure=0;Failure<Count*2;++Failure)
  {
   std::vector<int> Slots(Count*2,0);bool Journal=true;int Writes=0;
   auto Outcome=CompleteBatch(Count,[&](int Owner,int Slot)
   {const int Index=Owner*2+Slot;if(Writes++==Failure)return false;Slots[Index]=7;return true;},[&](){Journal=false;return true;});
   Check(Outcome==ERecovery::SnapshotFailed&&Journal&&Writes==Failure+1);
   Check(CompleteBatch(Count,[&](int Owner,int Slot){Slots[Owner*2+Slot]=7;return true;},[&](){Journal=false;return true;})==ERecovery::Complete&&!Journal);
   for(int Value:Slots)assert(Value==7);
  }
 }
 bool Cleared=false;
 Check(CompleteBatch(2,[](int,int){return true;},[&](){Cleared=true;return false;})==ERecovery::ClearFailed&&Cleared);
 int Writes=0;Cleared=false;
 for(int Count:{0,-1,1001})Check(CompleteBatch(Count,[&](int,int){++Writes;return true;},[&](){Cleared=true;return true;})==ERecovery::SnapshotFailed);
 Check(Writes==0&&!Cleared);
 // An unknown write outcome cannot authorize continued administration. An
 // exact durable intent is committed even if the write API returned false.
 using namespace NXTAccountWritePolicy;
 Check(WriteVerified([](){return false;},[](){return true;},[](){return false;},[](){return false;})==EOutcome::Committed);
 Check(WriteVerified([](){return true;},[](){return false;},[](){return false;},[](){return false;})==EOutcome::Uncertain);
 Check(WriteVerified([](){return false;},[](){return false;},[](){return true;},[](){return false;})==EOutcome::NotCommitted);
 std::cout<<checks<<" shared host-control and admin-journal fault checks passed\n";
}
