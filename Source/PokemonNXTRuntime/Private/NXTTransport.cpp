#include "NXTTransport.h"
#include "NXTSessionService.h"
#include "Engine/NetConnection.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Base64.h"
#include "Misc/ConfigCacheIni.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

namespace
{
 const TCHAR* LegacyJoinPrefix=TEXT("NXTJOIN1:");
 bool CanonicalEndpoint(const FString& Input,FString& Output)
 {
  FString Host; int32 Port=0;
  if (!UNXTSessionService::ValidateEndpoint(Input,Host,Port)) return false;
  Output=Host.ToLower()+FString::Printf(TEXT(":%d"),Port); return true;
 }
}

void UNXTTransport::ConfigureDirectNetworking()
{
 // Earlier releases wrote mandatory AES packet-handler settings into the
 // project's generated Engine.ini. Migrate the loaded configuration before a
 // listener/pending connection is created, including projects with a normal GI.
 // Account challenge responses remain encrypted separately by NXTAccountStore.
 if (GConfig)
 {
  GConfig->RemoveKey(TEXT("PacketHandlerComponents"),TEXT("EncryptionComponent"),GEngineIni);
  GConfig->SetInt(TEXT("SystemSettings"),TEXT("net.AllowEncryption"),0,GEngineIni);
 }
 if (IConsoleVariable* AllowEncryption=IConsoleManager::Get().FindConsoleVariable(TEXT("net.AllowEncryption")))
  AllowEncryption->Set(0,ECVF_SetByCode);
}
bool UNXTTransport::ValidateConfiguration(FString& OutError)
{
 // Kept for existing native integrations. Direct hosting needs no key setup.
 OutError.Reset(); ConfigureDirectNetworking(); return true;
}
bool UNXTTransport::HasEncryptedConnection(APlayerController* Controller)
{
 // Diagnostic only; account sign-in does not depend on packet encryption.
 if (!Controller) return false;
 if (Controller->HasAuthority() && Controller->IsLocalController()) return true;
 UNetConnection* Connection=Controller->GetNetConnection();
 return Connection && Connection->IsEncryptionEnabled();
}
bool UNXTTransport::MakeJoinCode(const FString& Endpoint,FString& OutCode,FString& OutError)
{
 OutCode.Reset(); OutError.Reset();
 if (!CanonicalEndpoint(Endpoint,OutCode))
 { OutError=TEXT("Set a valid host IPv4 address or domain and port."); return false; }
 return true;
}
bool UNXTTransport::ParseJoinCode(const FString& Code,FString& OutEndpoint,FString& OutFingerprint,FString& OutError)
{
 OutEndpoint.Reset(); OutFingerprint.Reset(); OutError.Reset();
 const FString Trimmed=Code.TrimStartAndEnd();
 if (CanonicalEndpoint(Trimmed,OutEndpoint)) return true;
 // Accept old shared addresses during upgrade. The embedded public key/pin is
 // deliberately not used: account challenge keys are provided by the host.
 if (!Trimmed.StartsWith(LegacyJoinPrefix) || Trimmed.Len()>16384)
 { OutError=TEXT("Enter the host's IPv4 address or domain, optionally followed by :port."); return false; }
 TArray<uint8> Bytes;
 if (!FBase64::Decode(Trimmed.Mid(FCString::Strlen(LegacyJoinPrefix)),Bytes) || Bytes.IsEmpty() || Bytes.Num()>8192)
 { OutError=TEXT("The old server join code is damaged. Enter the host address instead."); return false; }
 FUTF8ToTCHAR Text(reinterpret_cast<const char*>(Bytes.GetData()),Bytes.Num());
 const FString JSON(Text.Length(),Text.Get()); TSharedPtr<FJsonObject> Object;
 int32 Schema=0; FString Endpoint;
 if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JSON),Object) || !Object
  || !Object->TryGetNumberField(TEXT("schema"),Schema) || Schema!=1
  || !Object->TryGetStringField(TEXT("endpoint"),Endpoint) || !CanonicalEndpoint(Endpoint,OutEndpoint))
 { OutError=TEXT("The old server join code has an invalid address. Enter the host address instead."); return false; }
 return true;
}
bool UNXTTransport::PrepareConnection(const FString& Endpoint,const FString& ExpectedFingerprint,FString& OutTravelURL,FString& OutError)
{
 OutTravelURL.Reset(); OutError.Reset(); ConfigureDirectNetworking();
 FString IgnoredFingerprint;
 return ParseJoinCode(Endpoint,OutTravelURL,IgnoredFingerprint,OutError);
}
void UNXTTransport::ClearClientKey()
{
 // Compatibility hook for session cancellation; direct connections keep no key.
}
