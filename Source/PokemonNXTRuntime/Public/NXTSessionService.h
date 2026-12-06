#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Engine/EngineBaseTypes.h"
#include "NXTSessionService.generated.h"
UCLASS()
class POKEMONNXTRUNTIME_API UNXTSessionService : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 FString Username, Password;
 // Retained for native integrations from earlier releases; never used for login.
 FString TrustedFingerprint;
 bool bRegister = false;
 bool bPendingLogin = false;
 bool bLocalHost = false;
 FString Status;
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 // Host and Pin are legacy compatibility arguments; both are ignored.
 // Joining always uses PublicHost + GamePort from Project Settings.
 bool Connect(const FString& Host, const FString& User, const FString& Secret, const FString& Pin, bool Register, bool HostLocally, FString& Error);
 void ReturnToMenu();
 void ClearSecret();
 uint64 GetAttemptGeneration() const { return AttemptGeneration; }
 static bool GetConfiguredEndpoint(FString& Endpoint, FString& Error);
 static bool ValidateEndpoint(const FString& Input, FString& OutHost, int32& OutPort);
private:
 friend class FNXTSessionLifecycleTests;
 void CancelPendingConnection();
 void InvalidateAttempt();
 bool OwnsFailure(const UWorld* World,const class UNetDriver* Driver=nullptr) const;
 void NetworkFailure(UWorld* World, class UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
 void TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
 FDelegateHandle NetworkHandle, TravelHandle;
 uint64 AttemptGeneration=0;
};
