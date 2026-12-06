#pragma once
#include "CoreMinimal.h"
#include "NXTTypes.h"
#include "Dom/JsonObject.h"

namespace NXTDialogue
{
bool TryRender(const TSharedPtr<FJsonObject>& Root,const FNXTProfile& Profile,const FString& MapId,int32 ObjectId,FString& Out);
}
