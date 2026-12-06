#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTTransport.h"
#include "Engine/GameInstance.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Base64.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/ScopeExit.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTJoinCodeTests,"PokemonNXT.Network.JoinCodeValidation",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTJoinCodeTests::RunTest(const FString& Parameters)
{
 // A standard game instance and no imported host identity must be sufficient.
 UGameInstance* Instance=NewObject<UGameInstance>();
 UNXTTransport* Transport=NewObject<UNXTTransport>(Instance);
 auto LegacyCode=[](const FString& Endpoint)
 {
  TSharedRef<FJsonObject> Object=MakeShared<FJsonObject>(); Object->SetNumberField(TEXT("schema"),1);
  Object->SetStringField(TEXT("endpoint"),Endpoint);
  Object->SetStringField(TEXT("publicKey"),TEXT("unused legacy identity"));
  Object->SetStringField(TEXT("fingerprint"),TEXT("unused legacy fingerprint"));
  FString JSON; FJsonSerializer::Serialize(Object,TJsonWriterFactory<>::Create(&JSON));
  FTCHARToUTF8 Bytes(*JSON); return FString(TEXT("NXTJOIN1:"))+FBase64::Encode(reinterpret_cast<const uint8*>(Bytes.Get()),Bytes.Length());
 };
 FString Endpoint,ActualPin,Error,URL,ShareAddress;
 TestTrue(TEXT("Plain host address is accepted"),Transport->ParseJoinCode(TEXT("127.0.0.1:7777"),Endpoint,ActualPin,Error));
 TestEqual(TEXT("Plain endpoint preserved"),Endpoint,FString(TEXT("127.0.0.1:7777")));
 TestTrue(TEXT("No fingerprint is returned"),ActualPin.IsEmpty());
 TestTrue(TEXT("Legacy join code remains usable as an address"),Transport->ParseJoinCode(LegacyCode(TEXT("play.example.com:7777")),Endpoint,ActualPin,Error));
 TestEqual(TEXT("Subdomain preserved"),Endpoint,FString(TEXT("play.example.com:7777")));
 TestTrue(TEXT("Legacy fingerprint is no longer required"),ActualPin.IsEmpty());
 TestFalse(TEXT("URL options cannot be injected"),Transport->ParseJoinCode(LegacyCode(TEXT("play.example.com:7777?listen")),Endpoint,ActualPin,Error));
 TestFalse(TEXT("Direct URL options cannot be injected"),Transport->ParseJoinCode(TEXT("127.0.0.1:7777?listen"),Endpoint,ActualPin,Error));
 TestFalse(TEXT("Oversized join code rejected"),Transport->ParseJoinCode(FString(TEXT("NXTJOIN1:"))+FString::ChrN(16385,'A'),Endpoint,ActualPin,Error));
 TestTrue(TEXT("Sharing address does not initialize account storage"),Transport->MakeJoinCode(TEXT("PLAY.EXAMPLE.COM:7777"),ShareAddress,Error));
 TestEqual(TEXT("Share address is plain text"),ShareAddress,FString(TEXT("play.example.com:7777")));
 TestFalse(TEXT("No controller is never secure"),UNXTTransport::HasEncryptedConnection(nullptr));

 // Reproduce the legacy setup behind the reported startup failure. The new
 // connection path migrates it automatically and never emits a token URL.
 if (!GConfig) { AddError(TEXT("Engine config is unavailable.")); return false; }
 FString SavedComponent; const bool HadComponent=GConfig->GetString(TEXT("PacketHandlerComponents"),TEXT("EncryptionComponent"),SavedComponent,GEngineIni);
 int32 SavedSetting=0; const bool HadSetting=GConfig->GetInt(TEXT("SystemSettings"),TEXT("net.AllowEncryption"),SavedSetting,GEngineIni);
 IConsoleVariable* AllowEncryption=IConsoleManager::Get().FindConsoleVariable(TEXT("net.AllowEncryption"));
 const int32 SavedValue=AllowEncryption?AllowEncryption->GetInt():0;
 ON_SCOPE_EXIT
 {
  if(HadComponent)GConfig->SetString(TEXT("PacketHandlerComponents"),TEXT("EncryptionComponent"),*SavedComponent,GEngineIni);
  else GConfig->RemoveKey(TEXT("PacketHandlerComponents"),TEXT("EncryptionComponent"),GEngineIni);
  if(HadSetting)GConfig->SetInt(TEXT("SystemSettings"),TEXT("net.AllowEncryption"),SavedSetting,GEngineIni);
  else GConfig->RemoveKey(TEXT("SystemSettings"),TEXT("net.AllowEncryption"),GEngineIni);
  if(AllowEncryption)AllowEncryption->Set(SavedValue,ECVF_SetByCode);
 };
 GConfig->SetString(TEXT("PacketHandlerComponents"),TEXT("EncryptionComponent"),TEXT("AESGCMHandlerComponent"),GEngineIni);
 GConfig->SetInt(TEXT("SystemSettings"),TEXT("net.AllowEncryption"),2,GEngineIni);
 if(AllowEncryption)AllowEncryption->Set(2,ECVF_SetByCode);
 TestTrue(TEXT("Direct connection works without a key or fingerprint"),Transport->PrepareConnection(TEXT("play.example.com:7777"),FString(),URL,Error));
 TestEqual(TEXT("Travel uses only the address"),URL,FString(TEXT("play.example.com:7777")));
 FString Component;
 TestFalse(TEXT("Old mandatory packet handler is removed"),GConfig->GetString(TEXT("PacketHandlerComponents"),TEXT("EncryptionComponent"),Component,GEngineIni));
 if(AllowEncryption)TestEqual(TEXT("Old mandatory encryption mode is cleared"),AllowEncryption->GetInt(),0);
 TestTrue(TEXT("Old fingerprint argument is ignored"),Transport->PrepareConnection(TEXT("127.0.0.1:7777"),TEXT("stale pin"),URL,Error));
 return true;
}
#endif
