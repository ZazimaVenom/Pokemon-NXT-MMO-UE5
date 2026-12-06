#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTAuthGate.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTContentAndAuthTests,"PokemonNXT.Network.ContentAndAuthLimits",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTContentAndAuthTests::RunTest(const FString& Parameters)
{
 const FString Directory=FPaths::ProjectSavedDir()/TEXT("Automation")/(TEXT("NXTContent_")+FGuid::NewGuid().ToString(EGuidFormats::Digits));
 if(!TestTrue(TEXT("Create isolated hash fixture directory"),IFileManager::Get().MakeDirectory(*Directory,true)))return false;
 ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory,false,true); };
 for(const TCHAR* Name:{TEXT("world.json"),TEXT("import_manifest.json"),TEXT("field_rules.json"),TEXT("audio_catalog.json")})
  if(!TestTrue(TEXT("Write content fixture"),FFileHelper::SaveStringToFile(TEXT("{}"),*(Directory/Name),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)))return false;
 FString First,Second,Error;
 TestTrue(TEXT("Hash all runtime inputs"),UNXTAuthGate::ComputeContentFingerprint(Directory,First,Error));
 TestEqual(TEXT("Canonical SHA256 size"),First.Len(),64);
 // Independently calculated with Python hashlib + explicit little-endian
 // framing over the four '{}' byte strings, not copied from the native output.
 TestEqual(TEXT("Stable cross-platform content framing"),First,FString(TEXT("96d04938e62b8f632933af6407ade5af201bd42bc3d215522772e3d8696ea01d")));
 TestTrue(TEXT("Hash repeat"),UNXTAuthGate::ComputeContentFingerprint(Directory,Second,Error));
 TestEqual(TEXT("Unchanged bytes preserve identity"),Second,First);
 for(const TCHAR* Name:{TEXT("world.json"),TEXT("import_manifest.json"),TEXT("field_rules.json"),TEXT("audio_catalog.json")})
 {
  FFileHelper::SaveStringToFile(TEXT("{\"changed\":true}"),*(Directory/Name),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
  TestTrue(TEXT("Hash changed runtime input"),UNXTAuthGate::ComputeContentFingerprint(Directory,Second,Error));
  TestTrue(FString(TEXT("Input participates in compatibility: "))+Name,Second!=First);
  FFileHelper::SaveStringToFile(TEXT("{}"),*(Directory/Name),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
 }
 IFileManager::Get().Delete(*(Directory/TEXT("audio_catalog.json")));
 TestFalse(TEXT("Missing audio catalog fails compatibility setup"),UNXTAuthGate::ComputeContentFingerprint(Directory,Second,Error));
 TestTrue(TEXT("Failed hash cannot retain stale identity"),Second.IsEmpty());
 NXTAuthPolicy::PeerLimiter Limiter;NXTAuthPolicy::Config Config;
 for(int32 I=0;I<6;++I)TestTrue(TEXT("Default peer burst"),Limiter.Take("127.0.0.1",0,Config).Status==NXTAuthPolicy::Outcome::Allowed);
 TestTrue(TEXT("Reconnect same IP cannot reset allowance"),Limiter.Take("127.0.0.1",0,Config).Status==NXTAuthPolicy::Outcome::PeerLimit);
 TestTrue(TEXT("Other network retains own allowance"),Limiter.Take("192.0.2.1",0,Config).Status==NXTAuthPolicy::Outcome::Allowed);
 TestTrue(TEXT("Source-compatible refill"),Limiter.Take("127.0.0.1",10,Config).Status==NXTAuthPolicy::Outcome::Allowed);
 TestFalse(TEXT("Protocol mismatch cannot authenticate"),NXTAuthPolicy::MatchesContent(1,std::string(64,'a'),std::string(64,'a')));
 return true;
}
#endif
