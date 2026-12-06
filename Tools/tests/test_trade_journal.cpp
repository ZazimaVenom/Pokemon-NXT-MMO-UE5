#include "NXTTradeJournalPolicy.h"
#include "NXTAccountWritePolicy.h"
#include <array>
#include <cassert>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
using namespace NXTTradeJournalPolicy;
using Party=std::vector<std::string>;
enum class SaveExistsResult { OK, DoesNotExist, Corrupt, UnspecifiedError, FutureError };
struct Disk
{
 std::array<std::array<Party,2>,2> Slots{{{{Party{"a","x"},Party{"a","x"}}},{{Party{"b","y"},Party{"b","y"}}}}};
 std::array<Party,2> Intent{{Party{"a","b"},Party{"x","y"}}};
 bool HasIntent=true;
 int Writes=0;
 ECompletion Complete(int FailAt=-1,int CrashAfter=-1)
 {
  Writes=0;
  return CompleteIntent([&](int Owner,int Slot)
  {
   if(Writes==FailAt)return false;
   Slots[Owner][Slot]=Intent[Owner];
   if(++Writes==CrashAfter)throw std::runtime_error("simulated process termination");
   return true;
  },[&](){if(FailAt==4)return false;HasIntent=false;return true;});
 }
 void CheckCommitted()const
 {
  assert(!HasIntent);
  for(int Owner=0;Owner<2;++Owner)for(int Slot=0;Slot<2;++Slot)assert(Slots[Owner][Slot]==Intent[Owner]);
  for(int A=0;A<2;++A)for(int B=0;B<2;++B)
  {
   std::set<std::string> Owners;
   for(const auto& Id:Slots[0][A])assert(Owners.insert(Id).second);
   for(const auto& Id:Slots[1][B])assert(Owners.insert(Id).second);
   assert(Owners.size()==4);
  }
 }
};
int main()
{
 int Cases=0;
 {Disk D;assert(D.Complete()==ECompletion::Complete);D.CheckCommitted();++Cases;}
 for(int Failure=0;Failure<5;++Failure)
 {
  Disk D;assert(D.Complete(Failure)!=ECompletion::Complete);assert(D.HasIntent);
  assert(D.Complete()==ECompletion::Complete);D.CheckCommitted();++Cases;
 }
 for(int Crash=1;Crash<=4;++Crash)
 {
  Disk D;try{D.Complete(-1,Crash);assert(false);}catch(const std::runtime_error&){}
  assert(D.HasIntent);assert(D.Complete()==ECompletion::Complete);D.CheckCommitted();++Cases;
 }
 for(int Owner=0;Owner<2;++Owner)for(int Corrupt=0;Corrupt<2;++Corrupt)
 {
  Disk D;D.Complete();D.Slots[Owner][Corrupt].clear();
  const auto& Fallback=D.Slots[Owner][1-Corrupt];assert(Fallback==D.Intent[Owner]);
  std::set<std::string> IDs;for(const auto& Id:Fallback)assert(IDs.insert(Id).second);
  for(const auto& Id:D.Slots[1-Owner][0]) { assert(IDs.insert(Id).second); }
  assert(IDs.size()==4);++Cases;
 }
 // An unverified intent may still contain a complete transaction. Exercise the
 // production write decision before any profiles change or recovery is enabled.
 int IntentCases=0;
 for(const auto Exists:{SaveExistsResult::OK,SaveExistsResult::Corrupt,SaveExistsResult::UnspecifiedError,SaveExistsResult::FutureError})
  for(bool CanDelete:{false,true})
  {
   Disk D;D.HasIntent=false;bool Frozen=false;bool ProfilesChanged=false;int Deletes=0;
   const auto Result=NXTAccountWritePolicy::WriteVerified(
    [&](){D.HasIntent=true;return true;}, // complete bytes reached disk
    [&](){return false;}, // readback is unavailable
    [&](){return NXTAccountWritePolicy::ClassifyExistence(Exists)==NXTAccountWritePolicy::ESlotState::Absent;},
    [&](){++Deletes;if(CanDelete)D.HasIntent=false;return CanDelete;});
   if(Result==NXTAccountWritePolicy::EOutcome::Committed)ProfilesChanged=true;
   if(Result==NXTAccountWritePolicy::EOutcome::Uncertain)Frozen=true;
   assert(Deletes==1);assert(!ProfilesChanged);
   assert(Frozen==!CanDelete);assert(D.HasIntent==!CanDelete);
   if(Frozen){assert(D.Complete()==ECompletion::Complete);D.CheckCommitted();}
   ++IntentCases;
  }
 for(bool WriteResult:{false,true})
 {
  Disk D;D.HasIntent=false;int Deletes=0;
  const auto Result=NXTAccountWritePolicy::WriteVerified(
   [&](){D.HasIntent=true;return WriteResult;},[&](){return true;},
   [&](){return false;},[&](){++Deletes;return false;});
  assert(Result==NXTAccountWritePolicy::EOutcome::Committed);assert(Deletes==0);
  assert(D.Complete()==ECompletion::Complete);D.CheckCommitted();++IntentCases;
 }
 {
  int Deletes=0;
  const auto Result=NXTAccountWritePolicy::WriteVerified(
   [](){return false;},[](){return false;},
   [](){return NXTAccountWritePolicy::ClassifyExistence(SaveExistsResult::DoesNotExist)==NXTAccountWritePolicy::ESlotState::Absent;},
   [&](){++Deletes;return false;});
  assert(Result==NXTAccountWritePolicy::EOutcome::NotCommitted);assert(Deletes==0);++IntentCases;
 }
 std::cout<<Cases<<" native journal-order fault cases and "<<IntentCases<<" shared journal-intent fault cases passed\n";
}
