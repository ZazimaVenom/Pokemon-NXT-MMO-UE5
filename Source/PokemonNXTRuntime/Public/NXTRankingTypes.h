#pragma once
#include "CoreMinimal.h"
#include "NXTRankingTypes.generated.h"

// One bounded current counter set per rival ID; never a list of past battles.
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTRivalryRecord
{
 GENERATED_BODY()
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Battles=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 HumanWins=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 BotWins=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Rivalry=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT|Rankings") int64 LastBattle=0;
 bool Serialize(FArchive& Archive);
};
template<>struct TStructOpsTypeTraits<FNXTRivalryRecord>:TStructOpsTypeTraitsBase2<FNXTRivalryRecord>
{enum{WithSerializer=true};};

USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTRankedEntry
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") FString StableId;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 RivalId=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") FString Name;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Rating=1000;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Wins=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Losses=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") FString Tier;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") bool bAutonomous=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") bool bBusy=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Owned=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int64 LastAction=0;
};

USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTRivalryView
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") FNXTRankedEntry Trainer;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Battles=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 HumanWins=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 BotWins=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Rivalry=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int64 LastBattle=0;
};

USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTRankingPage
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Page=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 Total=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 HumanRank=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") bool bPersonal=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 RivalPopulation=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") float AverageRivalRating=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int32 TopRivalRating=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int64 TotalRivalWins=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") int64 TotalRivalLosses=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") TArray<FNXTRankedEntry> Entries;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Rankings") TArray<FNXTRivalryView> Rivalries;
};
