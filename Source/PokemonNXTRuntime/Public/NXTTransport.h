#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NXTTransport.generated.h"

class APlayerController;

// Standard UE direct host/join transport. Accounts are authenticated separately
// by the host's .sav store; players never configure public keys or fingerprints.
UCLASS()
class POKEMONNXTRUNTIME_API UNXTTransport final : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 // Also migrates forced packet encryption left by earlier plugin versions.
 static void ConfigureDirectNetworking();
 bool ParseJoinCode(const FString& Code,FString& OutEndpoint,FString& OutFingerprint,FString& OutError);
 bool MakeJoinCode(const FString& Endpoint,FString& OutCode,FString& OutError);
 // ExpectedFingerprint is retained for native source compatibility and ignored.
 bool PrepareConnection(const FString& Endpoint,const FString& ExpectedFingerprint,FString& OutTravelURL,FString& OutError);
 void ClearClientKey();
 static bool HasEncryptedConnection(APlayerController* Controller);
 static bool ValidateConfiguration(FString& OutError);
};
