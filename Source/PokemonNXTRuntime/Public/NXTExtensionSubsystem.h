#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/WorldSubsystem.h"
#include "NXTExtensionTypes.h"
#include "NXTExtensionRules.h"
#include "NXTExtensionSubsystem.generated.h"

class UNXTServerExtension;

UCLASS()
class POKEMONNXTRUNTIME_API UNXTExtensionSubsystem final : public UWorldSubsystem
{
 GENERATED_BODY()
public:
 virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void OnWorldBeginPlay(UWorld& InWorld) override;
 virtual void Deinitialize() override;
 // Native server integration only. Deliberately not a UFUNCTION/RPC or a
 // Blueprint action: a client cannot fabricate an authoritative notification.
 bool Publish(const FNXTExtensionEvent& Event);
 void BeginShutdownNotifications();
 bool IsAuthoritativeHost() const;
 bool IsRegistered(const UNXTServerExtension* Extension) const;
 UFUNCTION(BlueprintPure, Category="Pokemon NXT|Extensions") bool IsDispatchingNotification() const{return bLoading||Pending.IsDraining();}
 UFUNCTION(BlueprintPure, Category="Pokemon NXT|Extensions") bool IsWorldShuttingDown() const{return bShutdownNotifications||bStopping;}
 UFUNCTION(BlueprintPure, Category="Pokemon NXT|Extensions") int32 GetLoadedExtensionCount() const{return Extensions.Num();}
 UFUNCTION(BlueprintPure, Category="Pokemon NXT|Extensions") int32 GetDroppedEventCount() const{return DroppedEvents;}
 UFUNCTION(BlueprintPure, Category="Pokemon NXT|Extensions") FString GetExtensionStatus() const{return Status;}
private:
 friend class UNXTServerExtension;
 void EnsureLoaded();
 bool Tick(float DeltaSeconds);
 void Drain();
 void RecordDrop(const TCHAR* Reason);
 bool ChangeSubscription(UNXTServerExtension* Extension,ENXTExtensionEventType Type,bool bAdd);
 static bool ValidEvent(const FNXTExtensionEvent& Event);
 UPROPERTY(Transient) TArray<TObjectPtr<UNXTServerExtension>> Extensions;
 NXTExtensionRules::Queue<FNXTExtensionEvent> Pending;
 FTSTicker::FDelegateHandle TickHandle;
 int64 Sequence=0;
 int32 DroppedEvents=0;
 bool bLoaded=false,bLoading=false,bStopping=false,bShutdownNotifications=false;
 FString Status;
};
