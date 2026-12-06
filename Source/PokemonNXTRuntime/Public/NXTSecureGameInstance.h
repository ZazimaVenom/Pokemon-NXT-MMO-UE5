#pragma once
#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Engine/NetworkDelegates.h"
#include "NXTSecureGameInstance.generated.h"

// Legacy class name retained for existing projects and Blueprint subclasses.
// A standard UGameInstance works too: NXTSessionService applies the same setup.
UCLASS()
class POKEMONNXTRUNTIME_API UNXTSecureGameInstance : public UGameInstance
{
 GENERATED_BODY()
public:
 virtual void Init() override;
 virtual EEncryptionFailureAction ReceivedNetworkEncryptionFailure(UNetConnection* Connection) override;
};
