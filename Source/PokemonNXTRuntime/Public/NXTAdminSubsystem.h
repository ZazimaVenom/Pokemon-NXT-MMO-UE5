#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "NXTAdminAccountTypes.h"
#include "NXTAdminSubsystem.generated.h"

class ANXTPlayerController;
class UNXTAdminSave;
struct FNXTAdminPlan
{
 FString Command;
 TArray<FString> Arguments;
 TArray<FNXTAdminAccountView> Targets;
 TArray<FNXTAdminAccountChange> Changes;
 TArray<FString> Lines;
 FString Fingerprint;
};
struct FNXTAdminPending
{
 FString Command;
 TArray<FString> Arguments;
 FString Fingerprint;
 FString Actor;
 double Expires=0;
};
struct FNXTAdminTestBattle
{
 TWeakObjectPtr<ANXTPlayerController> Player;
 FString Key;
 double Deadline=0;
};

/** Local host only. There is deliberately no admin RPC or chat command route. */
UCLASS()
class POKEMONNXTRUNTIME_API UNXTAdminSubsystem final : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 FString ExecuteHostCommand(ANXTPlayerController* Host,const FString& CommandLine);
 void ExecuteConsoleCommand(ANXTPlayerController* Host,const FString& CommandLine,FOutputDevice& Output);
 bool IsTestBattle(const ANXTPlayerController* Player) const;
 bool HandleTestAction(ANXTPlayerController* Player,const FString& Action,const FString& Argument);
 void CancelTestBattle(ANXTPlayerController* Player);
private:
 bool AllowedHost(const ANXTPlayerController* Host) const;
 bool Prepare(const FString& Name,const TArray<FString>& Args,FNXTAdminPlan& Plan,FString& Error);
 bool Apply(FNXTAdminPlan& Plan,FString& Result);
 bool Tick(float DeltaSeconds);
 bool WriteAudit(const FString& Command,const FString& Target,const FString& Outcome,const FString& Detail,FString& Error);
 bool LoadAudit(FString& Error);
 ANXTPlayerController* FindPlayer(const FString& SessionId) const;
 FString Fingerprint(const FNXTAdminPlan& Plan) const;
 void PublishChanges(const FNXTAdminPlan& Plan);
 void EndTest(const FString& SessionId,const FString& Result);
 TMap<FString,FNXTAdminPending> Pending;
 TMap<FString,FNXTAdminTestBattle> TestBattles;
 UPROPERTY(Transient) TObjectPtr<UNXTAdminSave> Audit;
 bool bAuditLoaded=false;
 bool bExecuting=false;
 double Started=0;
 double ShutdownAt=-1;
 bool bRestart=false;
 FTSTicker::FDelegateHandle TickHandle;
};
