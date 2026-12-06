#include "Modules/ModuleManager.h"
#include "NXTPixelPresentation.h"
#include "NXTLiveAcceptance.h"
#include "NXTAdminSubsystem.h"
#include "NXTPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Misc/CoreMisc.h"
#include "Misc/Parse.h"
#include "Misc/OutputDevice.h"

namespace
{
bool NXTLocalAdminExec(UWorld* World,const TCHAR* Command,FOutputDevice& Output)
{
 if(!FParse::Command(&Command,TEXT("nxtadmin")))return false;
 // This is a local process console route. The player controller explicitly
 // blocks inherited remote ServerExecRPC dispatch; no admin network RPC exists.
 if(!World&&GEngine)for(const auto& Context:GEngine->GetWorldContexts())
 {
  UWorld* Candidate=Context.World();if(!Candidate||!Candidate->IsGameWorld()||Candidate->GetNetMode()==NM_Client)continue;
  if(World){Output.Log(TEXT("Select one host game world before running nxtadmin."));return true;}World=Candidate;
 }
 if(!World||!World->GetGameInstance()||!World->IsGameWorld()||World->GetNetMode()==NM_Client)
 {Output.Log(TEXT("nxtadmin is available only in the local host process."));return true;}
 ANXTPlayerController* Host=nullptr;
 if(World->GetNetMode()!=NM_DedicatedServer)
 {
  for(FConstPlayerControllerIterator It=World->GetPlayerControllerIterator();It;++It)if(auto* PC=Cast<ANXTPlayerController>(It->Get());PC&&PC->IsLocalController()&&PC->HasAuthority()){Host=PC;break;}
  if(!Host){Output.Log(TEXT("No local host controller is available."));return true;}
 }
 auto* Admin=World->GetGameInstance()->GetSubsystem<UNXTAdminSubsystem>();
 if(Admin)Admin->ExecuteConsoleCommand(Host,FString(Command),Output);else Output.Log(TEXT("Host administration is unavailable."));
 return true;
}
FStaticSelfRegisteringExec NXTAdminExecRegistration(NXTLocalAdminExec);
}

class FPokemonNXTRuntimeModule final : public IModuleInterface
{
public:
 virtual void StartupModule() override
 {
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
  NXTLiveAcceptance::Start();
#endif
 }
 virtual void ShutdownModule() override
 {
  NXTPixelPresentation::Shutdown();
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
  NXTLiveAcceptance::Stop();
#endif
 }
};
IMPLEMENT_MODULE(FPokemonNXTRuntimeModule, PokemonNXTRuntime)
