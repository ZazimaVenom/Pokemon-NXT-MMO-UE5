#pragma once
#include "CoreMinimal.h"
#include "NXTRivalActivityTypes.generated.h"
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTRivalActivityEntry
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") int64 Sequence=0;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") int64 UnixSeconds=0;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") int32 RivalId=0;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") FString Name;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") FString Summary;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") int32 RatingBefore=0;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") int32 RatingAfter=0;
};
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTRivalActivityPage
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") int32 Page=0;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") int32 Total=0;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") int64 LatestSequence=0;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT") TArray<FNXTRivalActivityEntry> Entries;
};
