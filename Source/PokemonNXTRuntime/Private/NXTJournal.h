#pragma once
#include "CoreMinimal.h"
#include "NXTTypes.h"
#include "Dom/JsonObject.h"
namespace NXTJournal
{
int32 GoalCurrent(const FNXTProfile& Profile,const TSharedPtr<FJsonObject>& Goal);
FString Build(const TSharedPtr<FJsonObject>& Content,const FNXTProfile& Profile,bool bAlphaAtlas);
}
