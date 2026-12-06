#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NXTRankingTypes.h"
#include "NXTRankingSave.h"
#include "NXTTypes.h"
#include "NXTRankingSubsystem.generated.h"

class UNXTAccountStore;
class UNXTRivalSubsystem;

UCLASS()
class POKEMONNXTRUNTIME_API UNXTRankingSubsystem final : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 static bool ValidateRivalries(const FNXTProfile& Profile,FString& Error);
 static bool EnsureCompetitiveProfile(FNXTProfile& Profile,int64 UnixSeconds);
 static bool RecordRivalResult(FNXTProfile& Profile,int32 RivalId,bool bHumanWon,int64 UnixSeconds,FString& Error);
 bool BuildPage(const FNXTProfile& Profile,int32 Page,bool bPersonal,FNXTRankingPage& Out,FString& Error);
 void ObserveCommittedProfile(const FString& User,const FNXTProfile& Profile,int64 Generation);
 const FString& GetPersistenceError() const{return PersistenceError;}
 bool IsRebuilding() const{return bRebuilding;}

private:
 bool Tick(float DeltaSeconds);
 bool IsHost() const;
 void StartRebuild();
 void RebuildBatch();
 void ReadCache();
 void SaveCache();
 static bool ValidHuman(const FNXTHumanRankingRecord& Record);
 static FNXTRankedEntry HumanView(const FNXTHumanRankingRecord& Record);
 void RefreshMixed();
 UPROPERTY(Transient) TObjectPtr<UNXTAccountStore> Store;
 TMap<FString,FNXTHumanRankingRecord> Humans;
 TSet<FString> ScannedUsers;
 TSet<FString> UnverifiedUsers;
 TArray<FNXTRankedEntry> Mixed;
 FNXTRankingPage Statistics;
 int32 ScanOffset=0,ScanTotal=-1,RebuildAttempts=0;
 int64 CacheGeneration=0;
 bool bCacheRead=false,bStarted=false,bRebuilding=false,bReady=false,bDirty=false;
 double NextSave=0;
 double MixedAt=-1000;
 FString RebuildError,PersistenceError;
 FDelegateHandle CommitHandle;
 FTSTicker::FDelegateHandle TickHandle;
};
