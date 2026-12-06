#pragma once
#include "CoreMinimal.h"
#include "NXTTrainerInspection.generated.h"

// Public overworld information only. Never include account IDs, inventory,
// stored creatures, credentials, combat stats or private progression here.
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTTrainerInspection
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bValid=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bRival=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bBusy=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 RivalId=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Name;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString MapId;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FIntPoint Tile=FIntPoint::ZeroValue;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Species;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Variety;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Level=0;
};
