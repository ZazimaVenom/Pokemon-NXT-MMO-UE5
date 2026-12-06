#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "NXTRankingSave.generated.h"

USTRUCT()
struct FNXTHumanRankingRecord
{
 GENERATED_BODY()
 UPROPERTY(SaveGame) FString User;
 UPROPERTY(SaveGame) FString Name;
 UPROPERTY(SaveGame) int32 Rating=1000;
 UPROPERTY(SaveGame) int32 Wins=0;
 UPROPERTY(SaveGame) int32 Losses=0;
 UPROPERTY(SaveGame) int64 Generation=0;
 UPROPERTY(SaveGame) int64 UpdatedAt=0;
 bool Serialize(FArchive& Archive);
};
template<>struct TStructOpsTypeTraits<FNXTHumanRankingRecord>:TStructOpsTypeTraitsBase2<FNXTHumanRankingRecord>
{enum{WithSerializer=true};};

// Derived public ranking cache. Authoritative ratings and personal rivalries are
// always recovered from each host account's verified .sav before it is exposed.
UCLASS()
class UNXTRankingSave final : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY(SaveGame) int32 Schema=1;
 UPROPERTY(SaveGame) int64 Generation=0;
 UPROPERTY(SaveGame) TArray<FNXTHumanRankingRecord> Humans;
};
