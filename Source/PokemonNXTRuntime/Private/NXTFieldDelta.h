#pragma once
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace NXTFieldDelta
{
// Values are immutable snapshots. Share unchanged subtrees until the next view.
inline TSharedRef<FJsonObject> Build(const TSharedPtr<FJsonObject>& Previous,const TSharedRef<FJsonObject>& Current,bool Full)
{
 auto Patch=MakeShared<FJsonObject>();
 if(Full||!Previous){Patch->Values=Current->Values;return Patch;}
 for(const auto& Pair:Current->Values)
 {
  const auto* Before=Previous->Values.Find(Pair.Key);
  if(!Before||!Before->IsValid()||!Pair.Value.IsValid()||!FJsonValue::CompareEqual(**Before,*Pair.Value))Patch->SetField(*Pair.Key,Pair.Value);
 }
 for(const auto& Pair:Previous->Values)if(!Current->Values.Contains(Pair.Key))Patch->SetField(*Pair.Key,MakeShared<FJsonValueNull>());
 return Patch;
}
inline TSharedRef<FJsonObject> Merge(const TSharedPtr<FJsonObject>& Previous,const TSharedRef<FJsonObject>& Patch,bool Full)
{
 auto Result=MakeShared<FJsonObject>();if(!Full&&Previous)Result->Values=Previous->Values;
 for(const auto& Pair:Patch->Values){if(!Pair.Value||Pair.Value->IsNull())Result->RemoveField(*Pair.Key);else Result->SetField(*Pair.Key,Pair.Value);}
 return Result;
}
}
