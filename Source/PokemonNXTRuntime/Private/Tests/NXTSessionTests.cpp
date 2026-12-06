#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTSessionService.h"
#include "NXTSecureGameInstance.h"
#include "NXTSettings.h"
#include "Misc/ScopeExit.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTSessionLifecycleTests,"PokemonNXT.Network.SessionIsolation",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTSessionLifecycleTests::RunTest(const FString& Parameters)
{
 // No travel or live socket is started. These exercise the production failure
 // delegates against distinct owning worlds, as in multiple PIE instances.
 auto* Owner=NewObject<UNXTSecureGameInstance>();
 auto* Other=NewObject<UNXTSecureGameInstance>();
 auto* OwnerWorld=NewObject<UWorld>();OwnerWorld->SetGameInstance(Owner);
 auto* OtherWorld=NewObject<UWorld>();OtherWorld->SetGameInstance(Other);
 auto* Session=NewObject<UNXTSessionService>(Owner);
 Session->Password=TEXT("test-password-only");Session->bPendingLogin=true;
 const uint64 First=Session->GetAttemptGeneration();
 Session->NetworkFailure(OtherWorld,nullptr,ENetworkFailure::ConnectionTimeout,TEXT("Other instance"));
 Session->TravelFailure(OtherWorld,ETravelFailure::InvalidURL,TEXT("Other instance"));
 TestTrue(TEXT("Another instance cannot cancel this login"),Session->bPendingLogin);
 TestEqual(TEXT("Another instance cannot erase pending credentials"),Session->Password,FString(TEXT("test-password-only")));
 TestEqual(TEXT("Another instance cannot expire this KDF callback"),Session->GetAttemptGeneration(),First);
 Session->NetworkFailure(OwnerWorld,nullptr,ENetworkFailure::ConnectionTimeout,TEXT("Own timeout"));
 TestFalse(TEXT("Own network failure cancels pending login"),Session->bPendingLogin);
 TestTrue(TEXT("Own failure clears pending password"),Session->Password.IsEmpty());
 TestTrue(TEXT("Own failure expires outstanding KDF callbacks"),Session->GetAttemptGeneration()!=First);
 Session->Password=TEXT("second-test-password");Session->bPendingLogin=true;
 const uint64 Second=Session->GetAttemptGeneration();
 Session->TravelFailure(OwnerWorld,ETravelFailure::InvalidURL,TEXT("Own travel failure"));
 TestFalse(TEXT("Own travel failure cancels pending login"),Session->bPendingLogin);
 TestTrue(TEXT("Own travel failure clears pending password"),Session->Password.IsEmpty());
 TestTrue(TEXT("Own travel failure expires outstanding KDF callbacks"),Session->GetAttemptGeneration()!=Second);
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTConfiguredServerTests,"PokemonNXT.Network.ConfiguredServer",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTConfiguredServerTests::RunTest(const FString& Parameters)
{
 auto* Settings=GetMutableDefault<UNXTSettings>();
 const FString SavedHost=Settings->PublicHost;const int32 SavedPort=Settings->GamePort;
 ON_SCOPE_EXIT { Settings->PublicHost=SavedHost;Settings->GamePort=SavedPort; };
 FString Endpoint,Error;
 Settings->PublicHost=TEXT("PLAY.EXAMPLE.COM");Settings->GamePort=7781;
 TestTrue(TEXT("Selected server resolves from Project Settings"),UNXTSessionService::GetConfiguredEndpoint(Endpoint,Error));
 TestEqual(TEXT("Configured host and port are used together"),Endpoint,FString(TEXT("play.example.com:7781")));
 Settings->PublicHost=TEXT("192.168.1.50");Settings->GamePort=7790;
 TestTrue(TEXT("Changing admin settings updates the selected server"),UNXTSessionService::GetConfiguredEndpoint(Endpoint,Error));
 TestEqual(TEXT("No stale address is retained"),Endpoint,FString(TEXT("192.168.1.50:7790")));
 Settings->PublicHost=TEXT("192.168.1.50:7777");
 TestFalse(TEXT("Host text cannot override the separate port setting"),UNXTSessionService::GetConfiguredEndpoint(Endpoint,Error));
 TestTrue(TEXT("Invalid configuration clears the old destination"),Endpoint.IsEmpty());
 Settings->PublicHost=TEXT("192.168.1.50?listen");
 TestFalse(TEXT("URL options cannot enter the configured destination"),UNXTSessionService::GetConfiguredEndpoint(Endpoint,Error));
 Settings->PublicHost=TEXT("192.168.1.50");Settings->GamePort=70000;
 TestFalse(TEXT("Invalid configured port is reported rather than silently changed"),UNXTSessionService::GetConfiguredEndpoint(Endpoint,Error));
 TestTrue(TEXT("Configuration error explains where to fix it"),Error.Contains(TEXT("Project Settings")));
 return true;
}
#endif
