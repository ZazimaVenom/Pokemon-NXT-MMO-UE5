#pragma once
#include "CoreMinimal.h"
#include "NXTRankingTypes.h"
#include "NXTTypes.generated.h"

USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTCreature
{
 GENERATED_BODY()
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString Id;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString Species = TEXT("fr_1");
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString Variety = TEXT("normal");
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 Level = 5;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 Experience = 0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 HP = 20;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 MaxHP = 20;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> Moves;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> PP;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> IVs;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> EVs;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 Nature = 0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 Friendship = 70;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 SleepTurns = 0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> PendingMoves;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString Status;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString HeldItem;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> PPUps;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int64 Personality=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 AbilitySlot=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString OriginalTrainer;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString CaptureBall;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString HeldSource;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 HeldItemId=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString HeldMail;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> EvolutionHistory;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> DeferredEvolutions;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> PendingTradeEvolutions;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> Condition;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> PendingMoveSources;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> PendingMoveLevels;
};
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTProfile
{
 GENERATED_BODY()
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString DisplayName;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString Appearance=TEXT("red");
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString MapId = TEXT("kanto_3_0");
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FIntPoint Tile = FIntPoint(10,10);
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString Region = TEXT("Kanto");
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 Money = 3000;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 CompetitiveRating = 1000;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 CompetitiveWins = 0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 CompetitiveLosses = 0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") bool bCompetitiveRegistered=false;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int64 CompetitiveUpdatedAt=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TMap<int32,FNXTRivalryRecord> Rivalries;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FNXTCreature> Party;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FNXTCreature> Storage;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TMap<FString,int32> Bag;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TMap<FString,int32> HeldReserve;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> MailArchive;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> Badges;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> Flags;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TMap<FString,int32> FieldCounters;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TMap<FString,FIntPoint> FieldObjects;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> ReturnMaps;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> ReturnInsideMaps;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FIntPoint> ReturnTiles;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") bool bSurf=false;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") bool bBicycle=false;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString SurfPartner;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString LastCenterMap=TEXT("kanto_3_0");
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FIntPoint LastCenterTile=FIntPoint(10,10);
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FString SafariReturnMap;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") FIntPoint SafariReturnTile=FIntPoint::ZeroValue;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> LastCenterReturnMaps;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> LastCenterReturnInsideMaps;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") TArray<FIntPoint> LastCenterReturnTiles;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 SafariBalls=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 SafariSteps=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 RepelSteps=0;
 UPROPERTY(SaveGame, BlueprintReadOnly, Category="Pokemon NXT") int32 Coins=0;
};
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTBattleAudioEvent
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 Sequence=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 Side=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Cue;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Source;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Species;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString CreatureId;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Variety;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Kind;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Item;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Status;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Stat;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Reason;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString Result;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 MoveId=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 MoveType=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 Amount=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 Damage=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 Shakes=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 Level=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 Gained=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") float Effectiveness=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") bool bCritical=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") bool bShiny=false;
};
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTBattleView
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") FString BattleId;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") int32 AudioRevision=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Audio") TArray<FNXTBattleAudioEvent> AudioEvents;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bActive = false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bWild = true;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FNXTCreature Opponent;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 ActivePartyIndex = 0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FNXTCreature ActiveCreature;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") TArray<FNXTCreature> Party;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") TArray<int32> UsableMoves;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bCanRun=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bCanTera=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bWaiting=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bSafari=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Kind;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Result;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Weather;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Turn=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 WinnerSide=-1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 OpponentRemaining=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 SafariBalls=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") TArray<FString> Messages;
};

// Compact owner-only network view. SaveGame maps and story flags never cross RPCs.
USTRUCT()
struct POKEMONNXTRUNTIME_API FNXTBagEntry
{
 GENERATED_BODY()
 UPROPERTY() FString Item;
 UPROPERTY() int32 Quantity=0;
};
USTRUCT()
struct POKEMONNXTRUNTIME_API FNXTClientProfile
{
 GENERATED_BODY()
 UPROPERTY() int32 Revision=0;
 UPROPERTY() float StepSeconds=.18f;
 UPROPERTY() float WorldTileSize=100.f;
 UPROPERTY() FString DisplayName;
 UPROPERTY() FString Appearance=TEXT("red");
 UPROPERTY() FString MapId;
 UPROPERTY() FIntPoint Tile=FIntPoint::ZeroValue;
 UPROPERTY() FString Region;
 UPROPERTY() int32 Money=0;
 UPROPERTY() int32 CompetitiveRating=1000;
 UPROPERTY() int32 CompetitiveWins=0;
 UPROPERTY() int32 CompetitiveLosses=0;
 UPROPERTY() bool bSurf=false;
 UPROPERTY() bool bBicycle=false;
 UPROPERTY() TArray<FNXTCreature> Party;
 UPROPERTY() TArray<FNXTBagEntry> Bag;
 UPROPERTY() TArray<FString> Badges;
};
