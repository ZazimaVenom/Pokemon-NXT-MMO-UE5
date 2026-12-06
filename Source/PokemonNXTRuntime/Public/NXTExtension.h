#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "NXTExtensionTypes.h"
#include "NXTExtension.generated.h"

class UNXTExtensionSubsystem;

// Instances are created only from the administrator's configured class list on
// an authoritative Pokemon NXT game world. No client-provided class is loaded.
UCLASS(Abstract, Blueprintable, BlueprintType)
class POKEMONNXTRUNTIME_API UNXTServerExtension : public UObject
{
 GENERATED_BODY()
public:
 virtual UWorld* GetWorld() const override;
 UFUNCTION(BlueprintNativeEvent, Category="Pokemon NXT|Extensions") void InitializeExtension();
 virtual void InitializeExtension_Implementation();
 UFUNCTION(BlueprintNativeEvent, Category="Pokemon NXT|Extensions") void HandleEvent(const FNXTExtensionEvent& Event);
 virtual void HandleEvent_Implementation(const FNXTExtensionEvent& Event);
 UFUNCTION(BlueprintNativeEvent, Category="Pokemon NXT|Extensions") void ShutdownExtension();
 virtual void ShutdownExtension_Implementation();
 UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Pokemon NXT|Extensions") bool Subscribe(ENXTExtensionEventType EventType);
 UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Pokemon NXT|Extensions") void Unsubscribe(ENXTExtensionEventType EventType);
 UFUNCTION(BlueprintPure, Category="Pokemon NXT|Extensions") bool IsExtensionActive() const;
protected:
 // Native defaults and Blueprint class defaults can choose any of the five
 // hooks. Duplicate entries are folded into one subscription, never stacked.
 UPROPERTY(EditDefaultsOnly, Category="Pokemon NXT|Extensions") TArray<ENXTExtensionEventType> Events={ENXTExtensionEventType::Login,ENXTExtensionEventType::Logout,ENXTExtensionEventType::Move,ENXTExtensionEventType::BattleEnd,ENXTExtensionEventType::TradeComplete};
private:
 friend class UNXTExtensionSubsystem;
 UPROPERTY(Transient) TObjectPtr<UNXTExtensionSubsystem> Host;
 uint8 SubscriptionMask=0;
 bool bAttached=false;
 bool bQuarantined=false;
};

// Installable example. Disabled by default because the configured class list
// starts empty; it observes login/trade events without changing gameplay.
UCLASS(Blueprintable, meta=(DisplayName="Pokemon NXT Extension Audit Example"))
class POKEMONNXTRUNTIME_API UNXTExtensionAuditExample : public UNXTServerExtension
{
 GENERATED_BODY()
public:
 UNXTExtensionAuditExample();
 virtual void HandleEvent_Implementation(const FNXTExtensionEvent& Event) override;
};
