#include "NXTGameMode.h"
#include "NXTPlayerController.h"
#include "NXTSettings.h"
#include "NXTAccountStore.h"
#include "NXTWorldData.h"
#include "GameFramework/GameSession.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

namespace
{
 int32 ConnectedPlayers(const UWorld* World)
 {
  int32 Count=0;
  if(World)for(FConstPlayerControllerIterator It=World->GetPlayerControllerIterator();It;++It)if(It->IsValid())++Count;
  return Count;
 }
}
ANXTMenuGameMode::ANXTMenuGameMode(){PlayerControllerClass=ANXTPlayerController::StaticClass();DefaultPawnClass=nullptr;HUDClass=nullptr;}
ANXTWorldGameMode::ANXTWorldGameMode(){PlayerControllerClass=ANXTPlayerController::StaticClass();DefaultPawnClass=nullptr;HUDClass=nullptr;}
void ANXTWorldGameMode::InitGame(const FString& MapName,const FString& Options,FString& ErrorMessage)
{
 Super::InitGame(MapName,Options,ErrorMessage);if(GameSession)GameSession->MaxPlayers=FMath::Clamp(GetDefault<UNXTSettings>()->PlayerCap,1,100);
 if(!ErrorMessage.IsEmpty())return;
 const auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();
 const TSharedPtr<FJsonObject>* Required=nullptr;
 if(!Data||!Data->IsReady()||!Data->Root||!Data->Manifest||
    !Data->Root->TryGetObjectField(TEXT("species"),Required)||
    !Data->Root->TryGetObjectField(TEXT("moves"),Required)||
    !Data->Root->TryGetObjectField(TEXT("items"),Required))
 {ErrorMessage=TEXT("Pokemon NXT game data is missing or invalid. Restore the complete plugin and rerun setup.");return;}
 // Local hosting needs its native save folder, not a public address, join code,
 // fingerprint or a separately configured packet-encryption handler.
 auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();
 if(!Store){ErrorMessage=TEXT("Pokemon NXT account storage is unavailable.");return;}
 if(!Store->PrepareHostStorage(ErrorMessage))return;
 UE_LOG(LogTemp,Display,TEXT("Pokemon NXT host ready: up to %d players; accounts are saved on this host."),GameSession?GameSession->MaxPlayers:FMath::Clamp(GetDefault<UNXTSettings>()->PlayerCap,1,100));
}
void ANXTWorldGameMode::PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& UniqueId,FString& ErrorMessage)
{
 Super::PreLogin(Options,Address,UniqueId,ErrorMessage);
 if(ErrorMessage.IsEmpty()&&ConnectedPlayers(GetWorld())>=FMath::Clamp(GetDefault<UNXTSettings>()->PlayerCap,1,100))ErrorMessage=TEXT("This server is full.");
}
APlayerController* ANXTWorldGameMode::Login(UPlayer* NewPlayer,ENetRole InRemoteRole,const FString& Portal,const FString& Options,const FUniqueNetIdRepl& UniqueId,FString& ErrorMessage)
{
 // PreLogin and Login can be separated by other joins. Recheck immediately
 // before creating the controller, counting the host and unverified peers too.
 if(ConnectedPlayers(GetWorld())>=FMath::Clamp(GetDefault<UNXTSettings>()->PlayerCap,1,100))
 {ErrorMessage=TEXT("This server is full.");return nullptr;}
 return Super::Login(NewPlayer,InRemoteRole,Portal,Options,UniqueId,ErrorMessage);
}
void ANXTWorldGameMode::Logout(AController* Exiting){if(auto* PC=Cast<ANXTPlayerController>(Exiting))PC->CloseAccount();Super::Logout(Exiting);}
