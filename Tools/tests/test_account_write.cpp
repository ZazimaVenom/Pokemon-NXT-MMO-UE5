#include "NXTAccountWritePolicy.h"
#include <cassert>
#include <iostream>
#include <optional>
#include <string>
#include <vector>
using NXTAccountWritePolicy::EOutcome;
using NXTAccountWritePolicy::ESlotState;
// Mirror the documented result names, including an unknown future result, to
// exercise the same template used with Unreal's actual ESaveExistsResult.
enum class SaveExistsResult { OK, DoesNotExist, Corrupt, UnspecifiedError, FutureError };

struct Case
{
 const char* Name;
 bool WriteResult;
 std::optional<std::string> TargetAfterWrite;
 bool Readable;
 SaveExistsResult Existence;
 bool DeleteResult;
 EOutcome Expected;
};
int main()
{
 const std::vector<std::pair<SaveExistsResult,ESlotState>> ExistenceCases{
  {SaveExistsResult::OK,ESlotState::Present},
  {SaveExistsResult::DoesNotExist,ESlotState::Absent},
  {SaveExistsResult::Corrupt,ESlotState::Present},
  {SaveExistsResult::UnspecifiedError,ESlotState::Unavailable},
  {SaveExistsResult::FutureError,ESlotState::Unavailable}
 };
 for (const auto& C:ExistenceCases) assert(NXTAccountWritePolicy::ClassifyExistence(C.first)==C.second);
 const std::vector<Case> Cases{
  {"successful exact write",true,"candidate",true,SaveExistsResult::OK,true,EOutcome::Committed},
  {"false write result but exact bytes",false,"candidate",true,SaveExistsResult::OK,true,EOutcome::Committed},
  {"exact write does not require delete permission",false,"candidate",true,SaveExistsResult::UnspecifiedError,false,EOutcome::Committed},
  {"failed write absent",false,std::nullopt,false,SaveExistsResult::DoesNotExist,false,EOutcome::NotCommitted},
  {"false success absent",true,std::nullopt,false,SaveExistsResult::DoesNotExist,false,EOutcome::NotCommitted},
  {"partial failed write removed",false,"partial",true,SaveExistsResult::OK,true,EOutcome::NotCommitted},
  {"partial claimed success removed",true,"partial",true,SaveExistsResult::OK,true,EOutcome::NotCommitted},
  {"unreadable exact candidate removed",true,"candidate",false,SaveExistsResult::OK,true,EOutcome::NotCommitted},
  {"untouched stale target removed",false,"old generation",true,SaveExistsResult::OK,true,EOutcome::NotCommitted},
  {"partial write cannot be removed",false,"partial",true,SaveExistsResult::OK,false,EOutcome::Uncertain},
  {"unreadable candidate cannot be removed",true,"candidate",false,SaveExistsResult::OK,false,EOutcome::Uncertain},
  {"existence error is not proof of absence",false,std::nullopt,false,SaveExistsResult::UnspecifiedError,false,EOutcome::Uncertain},
  {"existence error resolved by deletion",true,"partial",false,SaveExistsResult::UnspecifiedError,true,EOutcome::NotCommitted},
  {"corrupt slot is not absent",false,"partial",false,SaveExistsResult::Corrupt,false,EOutcome::Uncertain},
  {"corrupt slot removed",false,"partial",false,SaveExistsResult::Corrupt,true,EOutcome::NotCommitted},
  {"unknown result is not proof of absence",true,"candidate",false,SaveExistsResult::FutureError,false,EOutcome::Uncertain},
  {"unknown result resolved by deletion",true,"candidate",false,SaveExistsResult::FutureError,true,EOutcome::NotCommitted}
 };
 for(const auto& C:Cases)
 {
  std::optional<std::string> Target="old generation";
  const std::string Alternate="last committed generation";
  int Writes=0,Deletes=0;
  const auto Result=NXTAccountWritePolicy::WriteVerified(
   [&](){++Writes;Target=C.TargetAfterWrite;return C.WriteResult;},
   [&](){return C.Readable&&Target&&*Target=="candidate";},
   [&](){return NXTAccountWritePolicy::ClassifyExistence(C.Existence)==ESlotState::Absent;},
   [&](){++Deletes;if(C.DeleteResult)Target.reset();return C.DeleteResult;});
  assert(Result==C.Expected);
  assert(Writes==1);
  assert(Alternate=="last committed generation");
  if(Result==EOutcome::Committed){assert(Target&&*Target=="candidate");assert(Deletes==0);}
  if(Result==EOutcome::NotCommitted){assert(!Target);}
 }
 std::cout<<Cases.size()<<" shared account-write fault cases and "<<ExistenceCases.size()<<" save-existence classification cases passed\n";
}
