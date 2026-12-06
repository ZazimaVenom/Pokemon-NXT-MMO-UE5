#pragma once
// Engine-independent completion ordering shared by native storage and fault tests.
// The intent must already be durable before this function is called.
namespace NXTTradeJournalPolicy
{
 enum class ECompletion { Complete, SnapshotWriteFailed, JournalRemovalFailed };
 template<class FWriteSnapshot,class FRemoveIntent>
 ECompletion CompleteIntent(FWriteSnapshot&& WriteSnapshot,FRemoveIntent&& RemoveIntent)
 {
  for (int Owner=0;Owner<2;++Owner)
   for (int Slot=0;Slot<2;++Slot)
    if (!WriteSnapshot(Owner,Slot)) return ECompletion::SnapshotWriteFailed;
  return RemoveIntent()?ECompletion::Complete:ECompletion::JournalRemovalFailed;
 }
}
