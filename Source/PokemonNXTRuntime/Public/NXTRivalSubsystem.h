#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Async/Future.h"
#include "NXTTypes.h"
#include "NXTRivalRules.h"
#include "NXTRivalFieldRules.h"
#include "NXTRivalActivityTypes.h"
#include "NXTRivalSubsystem.generated.h"

class ANXTRivalActor;
class UNXTWorldData;
class UNXTGameplay;
class APlayerController;

USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTRivalView
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Id = 0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Name;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString MapId;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FIntPoint Tile = FIntPoint::ZeroValue;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Rating = 1000;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Tier;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bBusy = false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Direction = 0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Wins = 0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Losses = 0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Owned = 0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString FollowerSpecies;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString FollowerVariety;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FIntPoint FollowerTile=FIntPoint::ZeroValue;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 FollowerLevel=1;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") float StepSeconds=.18f;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bWildBattle=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString FieldAction;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString WildSpecies;
};

// Value-only snapshot. No actor, world, subsystem or JsonObject references cross threads.
struct FNXTRivalRecord
{
 int32 Id = 0;
 FNXTProfile Profile;
 int32 Rating = 1000;
 int32 Wins = 0;
 int32 Losses = 0;
 uint32 Seed = 1;
 int32 TravelCount = 0;
 double NextTravel = 0;
 double NextAction = 0;
 double NextRanked = 0;
 double NextField = 0;
 double MapEnteredAt = 0;
 int32 MapWildWins = 0;
 int32 ConsecutiveWildLosses = 0;
 int32 Direction = 0;
};
struct FNXTRivalWriteResult
{
 bool bSuccess = false;
 FString Error;
 int64 Bytes = 0;
};
struct FNXTTrainingProfile
{
 float Minimum=101,Maximum=0,Mean=0,Q90=0;
};
// Transient presentation/path state. It is never written into rival JSON.
struct FNXTRivalFieldRuntime
{
 FString MapId,WildSpecies;
 FIntPoint Anchor=FIntPoint::ZeroValue,FollowerTile=FIntPoint::ZeroValue;
 TArray<FIntPoint> Path;
 int32 PathCursor=0,Heading=0;
 double BusyUntil=0;
};

/** Host-owned bounded rival state, with a separate small replicated visual cohort. */
UCLASS()
class POKEMONNXTRUNTIME_API UNXTRivalSubsystem : public UTickableWorldSubsystem
{
 GENERATED_BODY()
public:
 static constexpr int32 MaxPopulation = 5000;
 static constexpr int32 MaxParty = 6;
 static constexpr int32 MaxOwned = int32(NXTRivalRules::MaxOwnedPerRival);
 static constexpr int32 MaxRecordBytes = int32(NXTRivalRules::MaxRecordBytes);
 static constexpr int64 MaxSnapshotBytes = int64(NXTRivalRules::MaxSnapshotBytes);
 virtual void OnWorldBeginPlay(UWorld& InWorld) override;
 virtual void Deinitialize() override;
 virtual void Tick(float DeltaTime) override;
 virtual bool IsTickable() const override { return bRunning && !IsTemplate(); }
 virtual TStatId GetStatId() const override;
 virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
 TArray<FNXTRivalView> SnapshotNearby(const FString& MapId, FIntPoint Tile) const;
 TArray<FNXTRivalView> SnapshotRanked(int32 Page, int32 PageSize=25) const;
 TArray<FNXTRivalView> SnapshotCompetition() const;
 bool GetCompetitionRival(int32 RivalId,FNXTRivalView& Out) const;
 bool BuildActivityPage(int32 RequestedPage,FNXTRivalActivityPage& Out) const;
 bool TryBeginBattle(int32 RivalId, const FString& MapId, FIntPoint Tile, TArray<FNXTCreature>& Party, FString& Error, APlayerController* Challenger = nullptr);
 void FinishBattle(int32 RivalId, bool bPlayerWon, int32 PlayerRating = 1000, APlayerController* Challenger = nullptr);
 void CancelBattle(int32 RivalId, APlayerController* Challenger = nullptr);
 void RenewBattle(int32 RivalId, APlayerController* Challenger);
 bool RequestSave();
 // Completes bounded current-state persistence and pauses simulation only on
 // success. A failed administrative shutdown can therefore remain playable.
 bool FlushForShutdown(FString& Error);
 int32 GetActiveCount() const { return bRunning ? ActiveCount : 0; }
 int32 GetRating(int32 Id) const { const auto* Record=Find(Id);return Record?Record->Rating:1000; }
 FString GetPersistenceError() const { return PersistenceError; }
 static FString TierForRating(int32 Rating);
 static bool ValidateRecord(const FNXTRivalRecord& Record, FString& Error);
 static FNXTRivalWriteResult WriteSnapshot(const FString& Path, const TArray<FNXTRivalRecord>& Snapshot);
 static bool ReadSnapshot(const FString& Path, TArray<FNXTRivalRecord>& Out, FString& Error);
private:
 bool bRunning = false;
 bool bDirty = false;
 int32 ActiveCount = 0;
 int32 Cursor = 0;
 uint64 Revision = 0;
 uint64 SavingRevision = 0;
 bool bSaveCycle = false;
 bool bSavingIndex = false;
 int32 SaveShard = 0;
 int32 SaveRecordCount = 0;
 float SimulationAccumulator = 0;
 float InterestAccumulator = 0;
 float SaveAccumulator = 0;
 float RankedAccumulator = 0;
 int32 GlobalOwned = 0;
 NXTRivalRules::FairCursor BackgroundCursor;
 NXTRivalRules::FairCursor BattleCursor;
 FString SavePath;
 FString PersistenceError;
 void* LeaseHandle = nullptr;
 TFuture<FNXTRivalWriteResult> SaveFuture;
 TArray<FNXTRivalRecord> Records;
 TMap<int32, FNXTBattleView> WildBattles;
 TMap<int32, int32> WildTurns;
 TMap<int32, int32> WildOwnedBefore;
 TMap<int32, TArray<int32>> RecentOpponents;
 TMap<int32, TArray<FString>> RecentMaps;
 TMap<int32,FNXTRivalFieldRuntime> FieldRuntime;
 TMap<FString,TArray<int32>> MaterializedCohorts,MaterializedLayouts;
 TMap<FString,TSet<FIntPoint>> HumanPositions;
 TMap<FString,double> NextObservedDeparture;
 TArray<FNXTRivalActivityEntry> Activity;
 int64 ActivitySequence=0;
 int32 PathSearchesRemaining=0,WildStartsRemaining=0;
 TMap<int32, double> Engaged;
 TMap<int32, TWeakObjectPtr<APlayerController>> EngagementOwners;
 TMap<FString, TArray<int32>> ByMap;
 TMap<FString, TArray<FString>> TrainingMaps;
 TMap<FString, TArray<FIntPoint>> TrainingTiles;
 TMap<FString,TSet<FIntPoint>> TrainingTerrain;
 TMap<FString,TSet<FIntPoint>> FieldBlocked;
 TMap<FString, FNXTTrainingProfile> TrainingProfiles;
 UPROPERTY(Transient) TObjectPtr<UNXTWorldData> Data;
 UPROPERTY(Transient) TObjectPtr<UNXTGameplay> Gameplay;
 UPROPERTY(Transient) TMap<int32, TObjectPtr<ANXTRivalActor>> Proxies;
 FNXTRivalRecord* Find(int32 Id);
 const FNXTRivalRecord* Find(int32 Id) const;
 FNXTRivalView View(const FNXTRivalRecord& Record) const;
 void SeedMissing();
 void BuildTrainingCatalog();
 void RebuildMapIndex();
 void Advance(FNXTRivalRecord& Record, double Now);
 void RankedPass(double Now);
 void Develop(FNXTRivalRecord& Record, bool bWon);
 void OptimizeParty(FNXTRivalRecord& Record);
 void ResolveGrowth(FNXTRivalRecord& Record);
 void Restock(FNXTRivalRecord& Record);
 void ClearHistories(FNXTRivalRecord& Record);
 bool Relocate(FNXTRivalRecord& Record, double Now,NXTRivalFieldRules::TravelReason Reason=NXTRivalFieldRules::TravelReason::Repair);
 NXTRivalFieldRules::TravelSettings TravelSettings() const;
 double PartyLevel(const FNXTRivalRecord& Record) const;
 FNXTRivalFieldRuntime& RuntimeFor(const FNXTRivalRecord& Record);
 bool CanFieldStep(const FNXTRivalRecord& Record,FIntPoint From,FIntPoint To) const;
 void BuildTrainingPath(const FNXTRivalRecord& Record,FNXTRivalFieldRuntime& Runtime);
 bool StepField(FNXTRivalRecord& Record);
 void RefreshObservers();
 void AddActivity(const FNXTRivalRecord& Record,const FString& Summary,int32 BeforeRating);
 void UpdateInterest();
 void MarkDirty();
 bool AcquireLease();
 void ReleaseLease();
 bool CompletePendingWrite(bool bWait);
 void QueueNextShard();
};
