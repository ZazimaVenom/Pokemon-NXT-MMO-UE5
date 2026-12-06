#include "NXTSessionService.h"
#include "NXTSettings.h"
#include "NXTAudioSubsystem.h"
#include "NXTTransport.h"
#include "NXTAccountStore.h"
#include "NXTAuthGate.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
void UNXTSessionService::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);
 UNXTTransport::ConfigureDirectNetworking();
 if(GEngine) { NetworkHandle=GEngine->OnNetworkFailure().AddUObject(this,&UNXTSessionService::NetworkFailure); TravelHandle=GEngine->OnTravelFailure().AddUObject(this,&UNXTSessionService::TravelFailure); }
}
void UNXTSessionService::Deinitialize()
{
 ++AttemptGeneration;ClearSecret(); if(GEngine) { GEngine->OnNetworkFailure().Remove(NetworkHandle); GEngine->OnTravelFailure().Remove(TravelHandle); } Super::Deinitialize();
}
void UNXTSessionService::ClearSecret() { if(Password.Len()) FMemory::Memzero(Password.GetCharArray().GetData(),Password.GetCharArray().Num()*sizeof(TCHAR)); Password.Empty(); }
void UNXTSessionService::InvalidateAttempt()
{
 ++AttemptGeneration;ClearSecret();bPendingLogin=false;
 if(auto* Transport=GetGameInstance()->GetSubsystem<UNXTTransport>())Transport->ClearClientKey();
}
void UNXTSessionService::CancelPendingConnection()
{
 InvalidateAttempt();
 // Cancel only this game instance's pending join before replacing it or opening
 // a listen map. Leaving PendingNetGame alive can make LoadMap derive NM_Client.
 if(GEngine&&GetWorld())GEngine->CancelPending(GetWorld(),nullptr);
}
bool UNXTSessionService::OwnsFailure(const UWorld* World,const UNetDriver* Driver) const
{
 if(World)return World->GetGameInstance()==GetGameInstance();
 if(!Driver)return false;
 if(GEngine)
 {
  const FWorldContext* Context=GEngine->GetWorldContextFromPendingNetGameNetDriver(Driver);
  if(Context)return Context->OwningGameInstance==GetGameInstance();
 }
 return Driver->GetWorld()&&Driver->GetWorld()->GetGameInstance()==GetGameInstance();
}
bool UNXTSessionService::ValidateEndpoint(const FString& Input,FString& OutHost,int32& OutPort)
{
 FString Text=Input.TrimStartAndEnd(); if(Text.IsEmpty()||Text.Len()>260) return false;
 OutPort=FMath::Clamp(GetDefault<UNXTSettings>()->GamePort,1024,65535);
 FString Port;
 if(Text.Split(TEXT(":"),&OutHost,&Port)) { if(!Port.IsNumeric() || Port.Len()>5) return false; OutPort=FCString::Atoi(*Port); }
 else OutHost=Text;
 if(OutPort<1024||OutPort>65535||OutHost.IsEmpty()||OutHost.Len()>253) return false;
 TArray<FString> Labels; OutHost.ParseIntoArray(Labels,TEXT("."),false);
 for(const FString& Label:Labels) { if(Label.IsEmpty()||Label.Len()>63||Label.StartsWith(TEXT("-"))||Label.EndsWith(TEXT("-"))) return false; for(TCHAR C:Label) if(!((C>='a'&&C<='z')||(C>='A'&&C<='Z')||(C>='0'&&C<='9')||C=='-')) return false; }
 return true;
}
bool UNXTSessionService::GetConfiguredEndpoint(FString& Endpoint,FString& Error)
{
 Endpoint.Reset();Error.Reset();
 const auto* Settings=GetDefault<UNXTSettings>();
 const FString Address=Settings->PublicHost.TrimStartAndEnd();
 // The address and port have distinct Project Settings fields. Do not accept
 // URL options or an embedded port that could override the configured port.
 FString ValidHost;int32 ValidPort=0;
 if(Address.Contains(TEXT(":"))||Settings->GamePort<1024||Settings->GamePort>65535
  ||!ValidateEndpoint(FString::Printf(TEXT("%s:%d"),*Address,Settings->GamePort),ValidHost,ValidPort))
 {Error=TEXT("Set a valid Public Host and Game Port in Project Settings > Plugins > Pokemon NXT.");return false;}
 Endpoint=ValidHost.ToLower()+FString::Printf(TEXT(":%d"),ValidPort);
 return true;
}
bool UNXTSessionService::Connect(const FString& Host,const FString& User,const FString& Secret,const FString& Pin,bool Register,bool HostLocally,FString& Error)
{
 Error.Reset();
 UNXTTransport::ConfigureDirectNetworking();
 const auto* ContentGate=GetGameInstance()->GetSubsystem<UNXTAuthGate>();
 if(!ContentGate||!ContentGate->CheckContent(NXTAuthPolicy::ProtocolVersion,ContentGate->GetContentFingerprint(),Error))return false;
 FString JoinURL;
 // The selected server is configured by the administrator in Project Settings.
 // Legacy Host/Pin arguments cannot override it, including from older callers.
 if(!HostLocally)
 {
  auto* Transport=GetGameInstance()->GetSubsystem<UNXTTransport>();
  if(!Transport){Error=TEXT("The network session service is unavailable.");return false;}
  FString ConfiguredEndpoint;
  if(!GetConfiguredEndpoint(ConfiguredEndpoint,Error)||!Transport->PrepareConnection(ConfiguredEndpoint,FString(),JoinURL,Error))return false;
 }
 FString CanonicalUser;
 if(!UNXTAccountStore::CanonicalizeUsername(User,CanonicalUser)) {Error=TEXT("Use a 3–24 character account name with letters, numbers, underscores or hyphens; nxtbot is reserved.");return false;}
 if(Secret.Len()<10||Secret.Len()>128) {Error=TEXT("Use a 10–128 character password.");return false;}
 const auto* S=GetDefault<UNXTSettings>();
 FString Package=HostLocally?S->OpenWorldMap:S->MainMenuMap;
 if(HostLocally && !FPackageName::DoesPackageExist(Package)) { Error=TEXT("Run Tools > Pokemon NXT > Import and Set Up in the editor first.");return false; }
 FString Bind;
 if(HostLocally)
 {
  Bind=S->BindAddress;FString ValidBind;int32 Unused;
  if(!ValidateEndpoint(Bind,ValidBind,Unused)||Bind.Contains(TEXT(":"))) {Error=TEXT("Invalid host Bind Address in Project Settings.");return false;}
  Bind=ValidBind;
  FString ExistingBind;
  if(FParse::Value(FCommandLine::Get(),TEXT("MULTIHOME="),ExistingBind)&&ExistingBind!=Bind)
  {Error=TEXT("The process already uses a different MULTIHOME address. Restart with the configured Bind Address before hosting.");return false;}
 }
 if(bLocalHost)
 {
  auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();Store->FlushPendingSaves();
  if(Store->HasPendingTradeRecovery()){Error=TEXT("Host account storage needs recovery before changing servers. Preserve the save folder and inspect the host log.");return false;}
 }
 CancelPendingConnection();
 if(bLocalHost)GetGameInstance()->EnableListenServer(false,0);
 ClearSecret();Username=CanonicalUser;Password=Secret;TrustedFingerprint.Reset(); bRegister=Register;bPendingLogin=true;bLocalHost=HostLocally; Status=TEXT("Connecting…");
 if(HostLocally)
 {
  FString ExistingBind;if(!FParse::Value(FCommandLine::Get(),TEXT("MULTIHOME="),ExistingBind))FCommandLine::Append(*FString::Printf(TEXT(" -MULTIHOME=%s"),*Bind));
  if(!GetGameInstance()->EnableListenServer(true,FMath::Clamp(S->GamePort,1024,65535))){Error=TEXT("Unable to listen on the configured port. Close another host or change Game Port.");InvalidateAttempt();bLocalHost=false;GetGameInstance()->EnableListenServer(false,0);return false;}
  UGameplayStatics::OpenLevel(this,FName(*S->OpenWorldMap),false,TEXT("listen"));
 }
 else if(APlayerController* PC=GetGameInstance()->GetFirstLocalPlayerController())
 {
  PC->ClientTravel(JoinURL,TRAVEL_Absolute);
 }
 else { Error=TEXT("No local player controller is available.");InvalidateAttempt();return false; }
 return true;
}
void UNXTSessionService::ReturnToMenu()
{
 CancelPendingConnection();
 if(bLocalHost){GetGameInstance()->GetSubsystem<UNXTAccountStore>()->FlushPendingSaves();GetGameInstance()->EnableListenServer(false,0);}
 GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>()->Stop();bLocalHost=false;
 UGameplayStatics::OpenLevel(this,FName(*GetDefault<UNXTSettings>()->MainMenuMap));
}
void UNXTSessionService::NetworkFailure(UWorld* World,UNetDriver* Driver,ENetworkFailure::Type Type,const FString& Error)
{
 if(!OwnsFailure(World,Driver))return;
 // A lost remote peer must not cancel the listen owner's own sign-in.
 if(bLocalHost&&Driver&&!Driver->ServerConnection&&(Type==ENetworkFailure::ConnectionLost||Type==ENetworkFailure::ConnectionTimeout))return;
 Status=TEXT("Connection closed: ")+Error;InvalidateAttempt();
}
void UNXTSessionService::TravelFailure(UWorld* World,ETravelFailure::Type,const FString& Error)
{
 if(!OwnsFailure(World))return;
 Status=TEXT("Unable to open game: ")+Error;InvalidateAttempt();
}
