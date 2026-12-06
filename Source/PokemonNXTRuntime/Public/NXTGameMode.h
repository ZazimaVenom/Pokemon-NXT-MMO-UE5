#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "NXTGameMode.generated.h"
UCLASS()
class POKEMONNXTRUNTIME_API ANXTMenuGameMode : public AGameModeBase
{ GENERATED_BODY() public: ANXTMenuGameMode(); };
UCLASS()
class POKEMONNXTRUNTIME_API ANXTWorldGameMode : public AGameModeBase
{
 GENERATED_BODY()
public:
 ANXTWorldGameMode();
 virtual void InitGame(const FString& MapName,const FString& Options,FString& ErrorMessage) override;
 virtual void PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& UniqueId,FString& ErrorMessage) override;
 virtual APlayerController* Login(UPlayer* NewPlayer,ENetRole InRemoteRole,const FString& Portal,const FString& Options,const FUniqueNetIdRepl& UniqueId,FString& ErrorMessage) override;
 virtual void Logout(AController* Exiting) override;
};
