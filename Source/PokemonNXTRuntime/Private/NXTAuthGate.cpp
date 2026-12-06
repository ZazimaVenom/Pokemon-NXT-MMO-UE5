#include "NXTAuthGate.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "NXTAuthCrypto.h"
#include "Engine/NetConnection.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "IPAddress.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/Archive.h"
#include "NXTOpenSSL.h"

bool UNXTAuthGate::ComputeContentFingerprint(const FString& Directory,FString& Fingerprint,FString& Error)
{
 Fingerprint.Empty();Error.Empty();
 EVP_MD_CTX* Context=EVP_MD_CTX_new();
 if(!Context){Error=TEXT("Unable to initialize native content verification.");return false;}
 ON_SCOPE_EXIT { EVP_MD_CTX_free(Context); };
 if(EVP_DigestInit_ex(Context,EVP_sha256(),nullptr)!=1){Error=TEXT("Unable to initialize native content verification.");return false;}
 const char Domain[]="PokemonNXT-native-content-v2";
 if(EVP_DigestUpdate(Context,Domain,sizeof(Domain))!=1)return false;
 uint8 Protocol[4]={uint8(NXTAuthPolicy::ProtocolVersion),0,0,0};
 if(EVP_DigestUpdate(Context,Protocol,sizeof(Protocol))!=1)return false;
 // These are every JSON input actually loaded by a runtime subsystem. The
 // manifest additionally binds the published texture/audio source digests.
 const TCHAR* Files[]={TEXT("world.json"),TEXT("import_manifest.json"),TEXT("field_rules.json"),TEXT("audio_catalog.json")};
 TArray<uint8> Chunk;Chunk.SetNumUninitialized(64*1024);
 for(const TCHAR* Name:Files)
 {
  TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*(Directory/Name)));
  if(!Reader){Error=FString(TEXT("Required content file is unavailable: "))+Name;return false;}
  const int64 Size=Reader->TotalSize();
  if(Size<=0||Size>64ll*1024*1024){Error=FString(TEXT("Required content file has an invalid size: "))+Name;return false;}
  FTCHARToUTF8 Filename(Name);const uint8 NameLength=uint8(Filename.Length());
  uint8 Length[8];for(int32 I=0;I<8;++I)Length[I]=uint8((uint64(Size)>>(I*8))&255);
  if(EVP_DigestUpdate(Context,&NameLength,1)!=1||EVP_DigestUpdate(Context,Filename.Get(),Filename.Length())!=1||EVP_DigestUpdate(Context,Length,8)!=1)return false;
  for(int64 Offset=0;Offset<Size;)
  {
   const int64 Amount=FMath::Min<int64>(Chunk.Num(),Size-Offset);Reader->Serialize(Chunk.GetData(),Amount);
   if(Reader->IsError()||EVP_DigestUpdate(Context,Chunk.GetData(),size_t(Amount))!=1){Error=FString(TEXT("Unable to verify content file: "))+Name;return false;}
   Offset+=Amount;
  }
  if(Reader->TotalSize()!=Size){Error=TEXT("Content changed while verifying. Restart with a complete matching plugin.");return false;}
 }
 TArray<uint8> Bytes;Bytes.SetNumUninitialized(32);unsigned int Written=0;
 if(EVP_DigestFinal_ex(Context,Bytes.GetData(),&Written)!=1||Written!=32){Error=TEXT("Unable to finish native content verification.");return false;}
 Fingerprint=NXTAuthCrypto::Hex(Bytes);return true;
}
void UNXTAuthGate::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);Collection.InitializeDependency<UNXTWorldData>();
 const auto Plugin=IPluginManager::Get().FindPlugin(TEXT("PokemonNXT"));
 if(!Plugin||!GetGameInstance()->GetSubsystem<UNXTWorldData>()->IsReady())ContentError=TEXT("Pokemon NXT content is not ready. Restore the complete matching plugin.");
 else ComputeContentFingerprint(Plugin->GetContentDir()/TEXT("Data"),ContentFingerprint,ContentError);
 if(!IsReady()&&ContentError.IsEmpty())ContentError=TEXT("Unable to verify the Pokemon NXT content pack.");
}
void UNXTAuthGate::Deinitialize(){Limiter.Reset();ContentFingerprint.Empty();ContentError.Empty();Super::Deinitialize();}
bool UNXTAuthGate::CheckContent(int32 Protocol,const FString& Fingerprint,FString& Error)const
{
 Error.Empty();
 if(!IsReady()){Error=ContentError;return false;}
 if(Fingerprint.Len()!=64||!NXTAuthPolicy::MatchesContent(Protocol,TCHAR_TO_UTF8(*Fingerprint),TCHAR_TO_UTF8(*ContentFingerprint)))
 {Error=TEXT("Client and host use different Pokemon NXT content or protocol versions. Install the same complete plugin/content pack and restart.");return false;}
 return true;
}
bool UNXTAuthGate::AllowAttempt(APlayerController* Controller,FString& Error)
{
 Error.Empty();
 if(!Controller||!Controller->HasAuthority()||!GetWorld()||GetWorld()->GetNetMode()==NM_Client){Error=TEXT("Host sign-in service is unavailable.");return false;}
 FString Peer;
 if(Controller->IsLocalController())Peer=TEXT("local-host");
 else if(auto* Connection=Controller->GetNetConnection())
 {
  const auto Address=Connection->GetRemoteAddr();
  if(Address.IsValid())Peer=Address->ToString(false); // No port: reconnects share the same budget.
 }
 if(Peer.IsEmpty()||Peer.Len()>128){Error=TEXT("The host could not identify this connection's network address.");return false;}
 const auto* Settings=GetDefault<UNXTSettings>();NXTAuthPolicy::Config Config;
 Config.PeerPerMinute=Settings->AuthAttemptsPerPeerMinute;Config.GlobalPerMinute=Settings->AuthAttemptsGlobalMinute;
 Config.MaxPeers=size_t(FMath::Clamp(Settings->AuthPeerCacheLimit,64,65536));Config.IdleSeconds=Settings->AuthPeerIdleSeconds;
 const auto Result=Limiter.Take(TCHAR_TO_UTF8(*Peer),FPlatformTime::Seconds(),Config);
 if(Result.Status==NXTAuthPolicy::Outcome::Allowed)return true;
 if(Result.Status==NXTAuthPolicy::Outcome::PeerLimit)
  Error=FString::Printf(TEXT("Too many login attempts from this network. Wait %d seconds, then try again."),FMath::Max(1,FMath::CeilToInt(Result.WaitSeconds)));
 else if(Result.Status==NXTAuthPolicy::Outcome::GlobalLimit)
  Error=FString::Printf(TEXT("The host sign-in rate limit has been reached. Wait %d seconds, then try again."),FMath::Max(1,FMath::CeilToInt(Result.WaitSeconds)));
 else Error=TEXT("The host sign-in queue is busy. Please try again shortly.");
 return false;
}
