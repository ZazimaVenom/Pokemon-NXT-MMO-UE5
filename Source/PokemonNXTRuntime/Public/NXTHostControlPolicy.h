#pragma once
#include <cstdint>

// Shared by host SaveGame decisions and the portable fault-injection suite.
namespace NXTHostControlPolicy
{
inline bool LoginAllowed(bool Banned,std::int64_t BanUntil,bool Locked,std::int64_t Now)
{
 return !Locked && !(Banned && (BanUntil==0 || BanUntil>Now));
}
inline bool SnapshotGuard(std::int64_t ExpectedGeneration,std::uint64_t ExpectedRevision,
                          std::int64_t Generation,std::uint64_t Revision)
{
 return Generation>=1 && ExpectedGeneration==Generation && ExpectedRevision==Revision;
}
enum class ERecovery { Complete, SnapshotFailed, ClearFailed };
template<class WriteAndVerify,class ClearIntent>
ERecovery CompleteBatch(int Count,WriteAndVerify&& Write,ClearIntent&& Clear)
{
 if(Count<1 || Count>1000) return ERecovery::SnapshotFailed;
 for(int Owner=0;Owner<Count;++Owner)
  for(int Slot=0;Slot<2;++Slot)
   if(!Write(Owner,Slot)) return ERecovery::SnapshotFailed;
 return Clear()?ERecovery::Complete:ERecovery::ClearFailed;
}
}
