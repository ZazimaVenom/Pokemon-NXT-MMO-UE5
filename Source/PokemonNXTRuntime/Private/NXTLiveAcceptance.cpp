#include "NXTLiveAcceptance.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "NXTPlayerController.h"
#include "NXTPlayerPawn.h"
#include "NXTMapActor.h"
#include "NXTSceneValidation.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "Misc/DateTime.h"
#include "NXTSessionService.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "NXTRivalSubsystem.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogNXTLiveAcceptance,Log,All);

namespace
{
// Files only coordinate the independent test processes. All authentication,
// movement, battle, trade and persistence operations use the normal game APIs.
enum class EStep
{
 Boot, Connect, Authenticate, Join, HostWait, Move, Peers, Chat, DuelReady,
 DuelInvite, DuelMove, DuelTurn, DuelFinish, TradeReady, TradeInvite,
 TradeOffer, TradeLock, TradeCommit, Save, Leave, Reconnect,
 Reauthenticate, Rejoin, VerifyPersistence, ExitMenu
};

FString CanonicalPath(const FString& Value)
{
 FString Path=FPaths::ConvertRelativePathToFull(Value);
 FPaths::NormalizeDirectoryName(Path);
 FPaths::CollapseRelativeDirectories(Path);
 return Path;
}
bool SamePath(const FString& A,const FString& B)
{
 return CanonicalPath(A).Equals(CanonicalPath(B),ESearchCase::IgnoreCase);
}
TSharedPtr<FJsonObject> ParseJSON(const FString& Text)
{
 TSharedPtr<FJsonObject> Object;
 if(Text.Len()>65536||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Object))return nullptr;
 return Object;
}

class FDriver
{
public:
 FString Role,RunId,Directory,Endpoint,Username,Password;
 FString SavedCreatureId,SavedMap,PeerName,Phase=TEXT("boot");
 FIntPoint InitialTile=FIntPoint::ZeroValue,SavedTile=FIntPoint::ZeroValue;
 int32 Port=0,Timeout=600,RivalCount=0,MoveAttempt=0,InitialTurn=0,SavedMoney=0;
 EStep Step=EStep::Boot;
 double Started=FPlatformTime::Seconds(),StepStarted=Started,NextAction=0,NextStatus=0;
 bool bSafe=false,bFinished=false,bActionSent=false;
 bool bScenePending=false,bScenePassed=false;
 int32 SceneAttempts=0;
 double SceneRequestedAt=0;
 FString SceneError,SceneMap;
 TSharedPtr<FJsonObject> SceneEvidence;
 FDelegateHandle ScreenshotHandle;
 TArray<FString> Checks;
 FTSTicker::FDelegateHandle TickHandle;

 ~FDriver(){if(ScreenshotHandle.IsValid())UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHandle);}
 bool Host()const{return Role==TEXT("host");}
 FString StartRegion()const{return Host()?TEXT("Johto"):TEXT("Kanto");}
 void SceneCaptured(int32 Width,int32 Height,const TArray<FColor>& Pixels)
 {
  if(!bScenePending||bFinished)return;
  bScenePending=false;
  if(ScreenshotHandle.IsValid()){UGameViewportClient::OnScreenshotCaptured().Remove(ScreenshotHandle);ScreenshotHandle.Reset();}
  if(Width<128||Height<128||int64(Width)*Height!=Pixels.Num())
  {SceneError=TEXT("The game viewport did not provide a valid scene image.");return;}
  // The capture excludes Slate/HUD. Inspect its middle half, where the camera
  // should show the trainer and map, so UI or window borders cannot mask black.
  NXTSceneValidation::FProbe Probe;
  for(int32 Y=Height/4;Y<Height*3/4;++Y)for(int32 X=Width/4;X<Width*3/4;++X)
  {const FColor& Pixel=Pixels[Y*Width+X];Probe.Add(Pixel.R,Pixel.G,Pixel.B);}
  const FString Filename=Role+FString::Printf(TEXT(".scene-%d.png"),SceneAttempts);
  const FImageView View(Pixels.GetData(),Width,Height,EGammaSpace::sRGB);
  const bool Saved=FImageUtils::SaveImageByExtension(*(Directory/Filename),View,0);
  SceneEvidence=MakeShared<FJsonObject>();SceneEvidence->SetStringField(TEXT("file"),Filename);
  SceneEvidence->SetStringField(TEXT("capturedUtc"),FDateTime::UtcNow().ToIso8601());
  SceneEvidence->SetStringField(TEXT("region"),StartRegion());SceneEvidence->SetStringField(TEXT("map"),SceneMap);SceneEvidence->SetBoolField(TEXT("includesUI"),false);
  SceneEvidence->SetNumberField(TEXT("width"),Width);SceneEvidence->SetNumberField(TEXT("height"),Height);
  SceneEvidence->SetNumberField(TEXT("litFraction"),Probe.LitFraction());SceneEvidence->SetNumberField(TEXT("colorfulFraction"),Probe.ColorfulFraction());SceneEvidence->SetNumberField(TEXT("quantizedColors"),Probe.UniqueColors);
  SceneEvidence->SetBoolField(TEXT("saved"),Saved);SceneEvidence->SetBoolField(TEXT("worldPixels"),Probe.HasWorld());
  bScenePassed=Saved&&Probe.HasWorld();
  SceneError=!Saved?TEXT("Could not save the actual scene screenshot."):Probe.HasWorld()?FString():TEXT("Scene-only screenshot is black, uniform, or missing visible colored terrain.");
 }
 bool PresentationReady(ANXTPlayerController* PC,ANXTPlayerPawn* Pawn)
 {
  if(!PC||!Pawn)return false;
  auto* Data=PC->GetGameInstance()->GetSubsystem<UNXTWorldData>();
  if(!Data||!Data->Root||Pawn->MapId!=Data->Root->GetObjectField(TEXT("homes"))->GetStringField(StartRegion()))
  {Finish(false,TEXT("A new trainer did not spawn in the selected region's home map."));return false;}
  if(!Data->IsWalkable(Pawn->MapId,Pawn->Tile,false))
  {Finish(false,TEXT("The starting tile is blocked."));return false;}
  Check(TEXT("walkable_spawn"));
  ANXTMapActor* Map=nullptr;
  for(TActorIterator<ANXTMapActor> It(PC->GetWorld());It;++It)if(It->MapId==Pawn->MapId){Map=*It;break;}
  if(!Map||!Map->IsPresentationReady()||!Pawn->IsPresentationReady())
  {
   if(FPlatformTime::Seconds()-StepStarted>30)Finish(false,TEXT("World presentation is not ready: ")+Pawn->GetPresentationError());
   return false;
  }
  Check(TEXT("map_renderer_ready"));Check(TEXT("trainer_camera_ready"));
  if(bScenePassed){Check(TEXT("scene_pixels_visible"));return true;}
  const double Now=FPlatformTime::Seconds();
  if(bScenePending)
  {
   if(Now-SceneRequestedAt>15)Finish(false,TEXT("The actual scene screenshot was never captured."));
   return false;
  }
  if(SceneAttempts>=3){Finish(false,SceneError);return false;}
  // Allow streaming/material resources and the restored camera to render real
  // frames before sampling. A failed black capture may retry twice, then fails.
  if(Now-StepStarted<3||Now-SceneRequestedAt<2)return false;
  if(!PC->GetGameInstance()->GetGameViewportClient()){Finish(false,TEXT("No game viewport is available for scene validation."));return false;}
  ++SceneAttempts;bScenePending=true;SceneRequestedAt=Now;SceneMap=Pawn->MapId;
  ScreenshotHandle=UGameViewportClient::OnScreenshotCaptured().AddRaw(this,&FDriver::SceneCaptured);
  FScreenshotRequest::RequestScreenshot(Directory/(Role+TEXT(".capture.png")),false,false,false,FIntRect(),true);
  return false;
 }
 FString PeerRole()const{return Role==TEXT("client_a")?TEXT("client_b"):TEXT("client_a");}
 FString UserFor(const FString& ForRole)const
 {return TEXT("live_")+RunId.Left(10)+TEXT("_")+(ForRole==TEXT("host")?TEXT("h"):ForRole==TEXT("client_a")?TEXT("a"):TEXT("b"));}

 TSharedPtr<FJsonObject> Read(const FString& File)const
 {
  const FString Path=Directory/File;
  const int64 Size=IFileManager::Get().FileSize(*Path);
  if(Size<0||Size>65536)return nullptr;
  FString Text;if(!FFileHelper::LoadFileToString(Text,*Path))return nullptr;
  auto Object=ParseJSON(Text);FString FileRun;
  if(!Object||!Object->TryGetStringField(TEXT("runId"),FileRun)||FileRun!=RunId)return nullptr;
  return Object;
 }
 bool Write(const FString& File,const TSharedRef<FJsonObject>& Object)const
 {
  if(!bSafe)return false;
  Object->SetNumberField(TEXT("schema"),1);Object->SetStringField(TEXT("runId"),RunId);Object->SetStringField(TEXT("role"),Role);
  FString Text;if(!FJsonSerializer::Serialize(Object,TJsonWriterFactory<>::Create(&Text)))return false;
  const FString Path=Directory/File,Temp=Path+TEXT(".tmp");
  return FFileHelper::SaveStringToFile(Text,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)&&IFileManager::Get().Move(*Path,*Temp,true,true);
 }
 TSharedRef<FJsonObject> Report()const
 {
  auto Object=MakeShared<FJsonObject>();Object->SetStringField(TEXT("phase"),Phase);
  Object->SetNumberField(TEXT("elapsedSeconds"),FPlatformTime::Seconds()-Started);
  Object->SetNumberField(TEXT("peakPhysicalBytes"),double(FPlatformMemory::GetStats().PeakUsedPhysical));
  TArray<TSharedPtr<FJsonValue>> Rows;
  for(const auto& Check:Checks){auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("name"),Check);Row->SetBoolField(TEXT("passed"),true);Rows.Add(MakeShared<FJsonValueObject>(Row));}
  Object->SetArrayField(TEXT("checks"),Rows);if(SceneEvidence)Object->SetObjectField(TEXT("scene"),SceneEvidence);return Object;
 }
 void Check(const FString& Name){Checks.AddUnique(Name);}
 void Finish(bool Passed,const FString& Message)
 {
  if(bFinished)return;bFinished=true;
  auto Object=Report();Object->SetStringField(TEXT("status"),Passed?TEXT("passed"):TEXT("failed"));Object->SetStringField(TEXT("message"),Message);
  const bool Written=Write(Role+TEXT(".result.json"),Object);
  UE_LOG(LogNXTLiveAcceptance,Display,TEXT("Live acceptance %s: %s (%s); report written: %s"),*Role,Passed?TEXT("PASSED"):TEXT("FAILED"),*Message,Written?TEXT("yes"):TEXT("no"));
  // A report is mandatory; the external runner also checks process exit and every assertion.
  FPlatformMisc::RequestExitWithStatus(false,Passed&&Written?0:1,TEXT("NXTLiveAcceptance"));
 }
 void Enter(EStep NewStep,const FString& NewPhase)
 {Step=NewStep;Phase=NewPhase;StepStarted=FPlatformTime::Seconds();NextAction=StepStarted+.6;bActionSent=false;}
 bool Due()const{return FPlatformTime::Seconds()>=NextAction;}
 void Delay(double Seconds=.7){NextAction=FPlatformTime::Seconds()+Seconds;}
 bool Validate()
 {
  FParse::Value(FCommandLine::Get(),TEXT("NXTLiveRun="),RunId);
  FParse::Value(FCommandLine::Get(),TEXT("NXTLiveDirectory="),Directory);
  FParse::Value(FCommandLine::Get(),TEXT("NXTLivePort="),Port);
  FParse::Value(FCommandLine::Get(),TEXT("NXTLiveTimeout="),Timeout);
  if((Role!=TEXT("host")&&Role!=TEXT("client_a")&&Role!=TEXT("client_b"))||RunId.Len()!=32||Directory.IsEmpty()||FPaths::IsRelative(Directory)||Port<1024||Port>65535||Timeout<60||Timeout>900)return false;
  for(TCHAR C:RunId)if(!FChar::IsHexDigit(C))return false;
  Directory=CanonicalPath(Directory);
  auto Sentinel=Read(TEXT("nxt-live-acceptance.json"));FString Project;double Schema=0,ExpectedPort=0,ExpectedRivals=0;
  if(!Sentinel||!Sentinel->TryGetNumberField(TEXT("schema"),Schema)||Schema!=1||!Sentinel->TryGetStringField(TEXT("projectFile"),Project)||!Sentinel->TryGetNumberField(TEXT("port"),ExpectedPort)||!Sentinel->TryGetNumberField(TEXT("rivalCount"),ExpectedRivals)||ExpectedPort!=Port||ExpectedRivals<0||ExpectedRivals>5000||ExpectedRivals!=int32(ExpectedRivals))return false;
  if(!SamePath(FPaths::ProjectDir(),Directory/TEXT("Project"))||!SamePath(FPaths::ProjectSavedDir(),Directory/TEXT("Project/Saved"))||!SamePath(FPaths::GetProjectFilePath(),Project)||!SamePath(FPaths::GetPath(Project),Directory/TEXT("Project")))return false;
  // No writes are enabled until both the marker and the actual engine Saved path agree.
  bSafe=true;RivalCount=int32(ExpectedRivals);
  if(IFileManager::Get().FileExists(*(Directory/(Role+TEXT(".result.json"))))){Finish(false,TEXT("A role result already exists; use a fresh run directory."));return false;}
  const auto* Settings=GetDefault<UNXTSettings>();FString Bind;
  if(Settings->BindAddress!=TEXT("127.0.0.1")||Settings->PublicHost!=TEXT("127.0.0.1")||Settings->GamePort!=Port||Settings->RivalCount!=RivalCount||!Settings->bAllowRegistration||!FParse::Value(FCommandLine::Get(),TEXT("MULTIHOME="),Bind)||Bind!=TEXT("127.0.0.1"))
  {Finish(false,TEXT("Live acceptance requires matching isolated loopback settings, registration and explicit MULTIHOME."));return false;}
  Endpoint=TEXT("127.0.0.1:")+FString::FromInt(Port);Username=UserFor(Role);PeerName=UserFor(PeerRole());Password=TEXT("NxtLiveOnly!")+RunId+Role;
  Check(TEXT("isolated_saved"));return true;
 }
 UWorld* World()const
 {
  if(!GEngine)return nullptr;
  for(const auto& Context:GEngine->GetWorldContexts())if(Context.WorldType==EWorldType::Game&&Context.World()&&Context.World()->GetGameInstance())return Context.World();
  return nullptr;
 }
 void Publish(ANXTPlayerController* PC)
 {
  if(FPlatformTime::Seconds()<NextStatus)return;NextStatus=FPlatformTime::Seconds()+.5;
  auto Object=Report();Object->SetStringField(TEXT("name"),Username);
  if(PC)if(auto* Pawn=Cast<ANXTPlayerPawn>(PC->GetPawn())){Object->SetStringField(TEXT("map"),Pawn->MapId);Object->SetNumberField(TEXT("tileX"),Pawn->Tile.X);Object->SetNumberField(TEXT("tileY"),Pawn->Tile.Y);}
  if(!Write(Role+TEXT(".status.json"),Object))Finish(false,TEXT("Could not write the live status report."));
 }
 bool PeerHas(const FString& CheckName)const
 {
  auto Object=Read(PeerRole()+TEXT(".status.json"));const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
  if(!Object||!Object->TryGetArrayField(TEXT("checks"),Rows))return false;
  for(const auto& Value:*Rows){auto Row=Value->AsObject();FString Name;bool Passed=false;if(Row&&Row->TryGetStringField(TEXT("name"),Name)&&Name==CheckName&&Row->TryGetBoolField(TEXT("passed"),Passed)&&Passed)return true;}
  return false;
 }
 bool StartConnection(UNXTSessionService* Session,bool Register)
 {
  FString Error;
  if(!Host())
  {
   auto Ready=Read(TEXT("host.ready.json"));FString ReadyEndpoint;
   if(!Ready||!Ready->TryGetStringField(TEXT("endpoint"),ReadyEndpoint))return false;
   if(ReadyEndpoint!=Endpoint){Finish(false,TEXT("Loopback host advertised an unexpected endpoint."));return false;}
  }
  // PublicHost and GamePort in Project Settings are the only join destination.
  // Exercise both an empty and an invalid legacy caller address: neither may
  // prevent joining the configured host or redirect the connection elsewhere.
  const FString IgnoredAddress=Role==TEXT("client_b")?TEXT("invalid address?listen"):FString();
  if(!Session->Connect(IgnoredAddress,Username,Password,FString(),Register,Host(),Error)){Finish(false,TEXT("Native Connect failed: ")+Error);return false;}
  if(!Host())Check(TEXT("configured_address_join"));
  return true;
 }
 bool HasPeerPawn(UWorld* World)const
 {
  auto Other=Read(PeerRole()+TEXT(".status.json"));FString Map,Name;double X=0,Y=0;
  if(!Other||!Other->TryGetStringField(TEXT("map"),Map)||!Other->TryGetStringField(TEXT("name"),Name)||Name!=PeerName||!Other->TryGetNumberField(TEXT("tileX"),X)||!Other->TryGetNumberField(TEXT("tileY"),Y))return false;
  for(TActorIterator<ANXTPlayerPawn> It(World);It;++It)if(It->TrainerName==Name&&It->MapId==Map&&It->Tile==FIntPoint(int32(X),int32(Y)))return true;
  return false;
 }
 bool AcceptInvite(ANXTPlayerController* PC,const FString& Kind)
 {
  auto Invite=ParseJSON(PC->GetInviteState());FString Id,Name,InviteKind;
  if(!Invite||!Invite->TryGetStringField(TEXT("id"),Id)||!Invite->TryGetStringField(TEXT("name"),Name)||Name!=PeerName||!Invite->TryGetStringField(TEXT("kind"),InviteKind)||InviteKind!=Kind)return false;
  PC->ServerSocial(TEXT("accept"),Id,TEXT(""),0);return true;
 }
 bool TradeAction(ANXTPlayerController* PC,const FString& Action,const FString& Arg=TEXT(""))
 {
  auto Trade=ParseJSON(PC->GetTradeState());FString Id,Digest;double Revision=0;
  if(!Trade||!Trade->TryGetStringField(TEXT("id"),Id)||!Trade->TryGetStringField(TEXT("digest"),Digest)||!Trade->TryGetNumberField(TEXT("revision"),Revision))return false;
  PC->ServerSocial(Action,Arg,Id+TEXT("|")+Digest,int32(Revision));return true;
 }
 bool TradeOfferReady(ANXTPlayerController* PC)const
 {
  auto Trade=ParseJSON(PC->GetTradeState());const TArray<TSharedPtr<FJsonValue>>* Offers=nullptr;
  if(!Trade||!Trade->TryGetArrayField(TEXT("offers"),Offers)||Offers->Num()!=2)return false;
  for(const auto& Value:*Offers){auto Offer=Value->AsObject();bool You=false;double Money=0;if(!Offer||!Offer->TryGetBoolField(TEXT("you"),You)||!Offer->TryGetNumberField(TEXT("money"),Money))return false;
   const int32 Expected=(You==(Role==TEXT("client_a")))?100:0;if(Money!=Expected)return false;}
  return true;
 }
 bool Tick(float)
 {
  if(bFinished)return false;
  const double Now=FPlatformTime::Seconds();
  UWorld* CurrentWorld=World();auto* PC=CurrentWorld?Cast<ANXTPlayerController>(CurrentWorld->GetFirstPlayerController()):nullptr;
  if(Now-Started>Timeout||Now-StepStarted>120)
  {Finish(false,TEXT("Timed out in ")+Phase+(PC?TEXT("; controller: ")+PC->GetStatus():TEXT("; no native controller")));return false;}
  Publish(PC);if(bFinished)return false;
  // Fail promptly if another process reports an assertion failure.
  for(const FString Other:{TEXT("host"),TEXT("client_a"),TEXT("client_b")})if(Other!=Role)
  {auto Result=Read(Other+TEXT(".result.json"));FString Status;if(Result&&Result->TryGetStringField(TEXT("status"),Status)&&Status==TEXT("failed")){Finish(false,TEXT("Peer failed: ")+Other);return false;}}
  if(!CurrentWorld||!PC||!PC->IsLocalController())return true;
  auto* Session=CurrentWorld->GetGameInstance()->GetSubsystem<UNXTSessionService>();
  if(!Session){Finish(false,TEXT("Required native session subsystems are missing."));return false;}
  auto* Pawn=Cast<ANXTPlayerPawn>(PC->GetPawn());
  switch(Step)
  {
  case EStep::Boot:
   if(CurrentWorld->GetOutermost()->GetName()!=GetDefault<UNXTSettings>()->MainMenuMap){Finish(false,TEXT("The standalone game did not start in the configured main menu."));break;}
   Check(TEXT("main_menu"));Enter(EStep::Connect,TEXT("connect"));break;
  case EStep::Connect:
   if(Due()&&StartConnection(Session,true))Enter(EStep::Authenticate,TEXT("create_account"));break;
  case EStep::Authenticate:
   if(PC->IsAuthenticated()){Check(TEXT("account_created"));if(!Host()){if(CurrentWorld->GetNetMode()!=NM_Client||!PC->GetNetConnection()){Finish(false,TEXT("The remote account did not authenticate over a client connection."));break;}Check(TEXT("authenticated_remote_connection"));}PC->RequestJoin(StartRegion(),Role==TEXT("client_b")?TEXT("fr_7"):TEXT("fr_1"),TEXT("red"));Enter(EStep::Join,TEXT("join_world"));}break;
  case EStep::Join:
   if(PC->IsJoined()&&Pawn&&!PC->GetView().Party.IsEmpty()&&PresentationReady(PC,Pawn))
   {
    Check(TEXT("world_joined"));SavedCreatureId=PC->GetView().Party[0].Id;
    if(SavedCreatureId.IsEmpty()){Finish(false,TEXT("Native starter has no persistent identity."));break;}
    Check(TEXT("starter_received"));InitialTile=Pawn->Tile;SavedMap=Pawn->MapId;
    if(Host())
    {
     if(CurrentWorld->GetNetMode()!=NM_ListenServer){Finish(false,TEXT("Host is not a listen server."));break;}
     Check(TEXT("listen_loopback"));
    }
    Enter(EStep::Move,TEXT("movement"));
   }break;
  case EStep::HostWait:
   {
    int32 RemoteCount=0,ConnectedAccounts=0;
    for(FConstPlayerControllerIterator It=CurrentWorld->GetPlayerControllerIterator();It;++It)if(auto* Other=Cast<ANXTPlayerController>(It->Get());Other&&!Other->IsLocalController()&&Other->HasLiveAccount())
    {if(Other->GetServerProfile().DisplayName==UserFor(TEXT("client_a"))||Other->GetServerProfile().DisplayName==UserFor(TEXT("client_b"))){++RemoteCount;if(Other->GetNetConnection())++ConnectedAccounts;}}
    if(RemoteCount==2)Check(TEXT("two_remote_accounts"));if(ConnectedAccounts==2)Check(TEXT("authenticated_remote_connections"));
    if(auto* Rivals=CurrentWorld->GetSubsystem<UNXTRivalSubsystem>();Rivals&&Rivals->GetActiveCount()==RivalCount)Check(TEXT("configured_rivals"));
    bool Complete=true;for(const FString Client:{TEXT("client_a"),TEXT("client_b")}){auto Result=Read(Client+TEXT(".result.json"));FString Status;if(!Result||!Result->TryGetStringField(TEXT("status"),Status)||Status!=TEXT("passed"))Complete=false;}
    if(Complete&&Checks.Contains(TEXT("two_remote_accounts"))&&Checks.Contains(TEXT("authenticated_remote_connections"))&&Checks.Contains(TEXT("configured_rivals"))){Check(TEXT("clients_completed"));Session->ReturnToMenu();Enter(EStep::ExitMenu,TEXT("host_shutdown"));}
    // Clients perform several sequential operations; the total run deadline still applies.
    StepStarted=Now;
   }break;
  case EStep::Move:
   if(Pawn&&Pawn->MapId==SavedMap&&Pawn->Tile!=InitialTile)
   {
    Check(TEXT("movement"));
    if(Host())
    {
     auto Ready=MakeShared<FJsonObject>();Ready->SetStringField(TEXT("endpoint"),Endpoint);
     if(!Write(TEXT("host.ready.json"),Ready)){Finish(false,TEXT("Could not publish host readiness."));break;}
     Enter(EStep::HostWait,TEXT("host_wait"));
    }
    else Enter(EStep::Peers,TEXT("peer_replication"));
    break;
   }
   if(Due()&&Pawn)
   {
    const FIntPoint Directions[]={FIntPoint(1,0),FIntPoint(-1,0),FIntPoint(0,1),FIntPoint(0,-1)};
    auto* Data=CurrentWorld->GetGameInstance()->GetSubsystem<UNXTWorldData>();
    bool Sent=false;while(MoveAttempt<4){const FIntPoint Direction=Directions[MoveAttempt++];if(Data&&Data->IsWalkable(Pawn->MapId,Pawn->Tile+Direction,false)){PC->ServerStep(Direction.X,Direction.Y);Sent=true;break;}}
    if(!Sent){Finish(false,TEXT("Could not perform a legal native step from the starting town."));break;}Delay(2);
   }break;
  case EStep::Peers:
   if(PeerHas(TEXT("movement"))&&HasPeerPawn(CurrentWorld)){Check(TEXT("peer_replication"));PC->ServerSocial(TEXT("chat"),TEXT("live-")+RunId+TEXT("-")+Role,TEXT("general"),0);Enter(EStep::Chat,TEXT("chat"));}break;
  case EStep::Chat:
   for(const auto& Message:PC->GetChatMessages())if(Message.Contains(TEXT("live-")+RunId+TEXT("-")+PeerRole())){Check(TEXT("chat_received"));Enter(EStep::DuelReady,TEXT("duel_ready"));break;}break;
  case EStep::DuelReady:
   if(PeerHas(TEXT("chat_received"))&&Due()){if(Role==TEXT("client_a"))PC->ServerSocial(TEXT("invite"),PeerName,TEXT("challenge"),0);Enter(EStep::DuelInvite,TEXT("duel_invitation"));}break;
  case EStep::DuelInvite:
   if(PC->GetBattle().bActive&&PC->GetBattle().Kind==TEXT("duel")){InitialTurn=PC->GetBattle().Turn;Enter(EStep::DuelMove,TEXT("duel_move"));}
   else if(Role==TEXT("client_b")&&!bActionSent&&Due()){bActionSent=AcceptInvite(PC,TEXT("challenge"));Delay();}break;
  case EStep::DuelMove:
   if(Due()&&!PC->GetBattle().bWaiting){const auto& Moves=PC->GetBattle().UsableMoves;PC->SendAction(TEXT("move"),Moves.IsEmpty()?TEXT("struggle"):FString::FromInt(Moves[0]));Enter(EStep::DuelTurn,TEXT("duel_turn"));}break;
  case EStep::DuelTurn:
   if(PC->GetBattle().bActive&&PC->GetBattle().Turn>InitialTurn){Check(TEXT("duel_turn"));Enter(EStep::DuelFinish,TEXT("duel_concede"));}
   else if(!PC->GetBattle().bActive){Finish(false,TEXT("Duel ended before both clients observed a completed native turn."));}break;
  case EStep::DuelFinish:
   if(Role==TEXT("client_a")&&!bActionSent&&PeerHas(TEXT("duel_turn"))&&Due()){PC->SendAction(TEXT("run"));bActionSent=true;}
   if(!PC->GetBattle().bActive&&PC->GetStatus().Contains(Role==TEXT("client_a")?TEXT("lost the duel"):TEXT("won the duel")))
   {
    Check(TEXT("duel_conceded"));const auto& Restored=PC->GetBattle();
    if(!Restored.BattleId.IsEmpty()||!Restored.Result.IsEmpty()||Restored.AudioRevision!=0||!Restored.AudioEvents.IsEmpty()){Finish(false,TEXT("PvP restoration retained a battle identity, result or audio-event backlog."));break;}
    Check(TEXT("duel_restored"));Enter(EStep::TradeReady,TEXT("trade_ready"));
   }break;
  case EStep::TradeReady:
   if(PeerHas(TEXT("duel_conceded"))&&Now-StepStarted>2.5){if(Role==TEXT("client_a"))PC->ServerSocial(TEXT("invite"),PeerName,TEXT("trade"),0);Enter(EStep::TradeInvite,TEXT("trade_invitation"));}break;
  case EStep::TradeInvite:
   if(!PC->GetTradeState().IsEmpty())Enter(EStep::TradeOffer,TEXT("trade_offer"));
   else if(Role==TEXT("client_b")&&!bActionSent&&Due()){bActionSent=AcceptInvite(PC,TEXT("trade"));Delay();}break;
  case EStep::TradeOffer:
   if(Role==TEXT("client_a")&&!bActionSent&&Due()){bActionSent=TradeAction(PC,TEXT("trade_money"),TEXT("100"));Delay();}
   if(TradeOfferReady(PC)&&Due()){TradeAction(PC,TEXT("trade_lock"));Enter(EStep::TradeLock,TEXT("trade_lock"));}break;
  case EStep::TradeLock:
   {
    auto Trade=ParseJSON(PC->GetTradeState());bool You=false,Other=false;
    if(Trade&&Trade->TryGetBoolField(TEXT("youReady"),You)&&You&&Trade->TryGetBoolField(TEXT("otherReady"),Other)&&Other&&Due()){TradeAction(PC,TEXT("trade_confirm"));Enter(EStep::TradeCommit,TEXT("trade_commit"));}
   }break;
  case EStep::TradeCommit:
   if(PC->GetTradeState().IsEmpty()&&PC->GetView().Money==(Role==TEXT("client_a")?2900:3100)&&PC->GetStatus().Contains(TEXT("Exchange completed"))){Check(TEXT("trade_committed"));Enter(EStep::Save,TEXT("manual_save"));}break;
  case EStep::Save:
   if(!bActionSent&&Due()){PC->SendAction(TEXT("save"));bActionSent=true;}
   if(bActionSent&&Pawn&&PC->GetStatus()==TEXT("Character saved on the host."))
   {Check(TEXT("manual_save"));SavedMap=Pawn->MapId;SavedTile=Pawn->Tile;SavedMoney=PC->GetView().Money;Session->ReturnToMenu();Enter(EStep::Leave,TEXT("disconnect"));}break;
  case EStep::Leave:
   if(CurrentWorld->GetOutermost()->GetName()==GetDefault<UNXTSettings>()->MainMenuMap&&!PC->IsAuthenticated()&&Now-StepStarted>3)Enter(EStep::Reconnect,TEXT("reconnect"));break;
  case EStep::Reconnect:
   if(Due()&&StartConnection(Session,false))Enter(EStep::Reauthenticate,TEXT("login_existing_account"));break;
  case EStep::Reauthenticate:
   if(PC->IsAuthenticated()&&CurrentWorld->GetNetMode()==NM_Client&&PC->GetNetConnection()){PC->RequestJoin(TEXT("Kanto"),TEXT("fr_1"),TEXT("red"));Enter(EStep::Rejoin,TEXT("rejoin"));}break;
  case EStep::Rejoin:
   if(PC->IsJoined()&&Pawn&&!PC->GetView().Party.IsEmpty())Enter(EStep::VerifyPersistence,TEXT("verify_persistence"));break;
  case EStep::VerifyPersistence:
   if(!Pawn||PC->GetView().Party.IsEmpty()||PC->GetView().Party[0].Id!=SavedCreatureId||PC->GetView().Money!=SavedMoney||Pawn->MapId!=SavedMap||Pawn->Tile!=SavedTile){Finish(false,TEXT("Native relogin did not preserve starter identity, traded money and position."));break;}
   Check(TEXT("reconnect_identity"));Session->ReturnToMenu();Enter(EStep::ExitMenu,TEXT("client_shutdown"));break;
  case EStep::ExitMenu:
   if(CurrentWorld->GetOutermost()->GetName()==GetDefault<UNXTSettings>()->MainMenuMap&&Now-StepStarted>2)Finish(true,Host()?TEXT("Listen host and two authenticated clients completed all required scenarios."):TEXT("Native account, movement, replication, chat, duel, trade, save and relogin scenarios passed."));break;
  default:Finish(false,TEXT("Unexpected acceptance state."));break;
  }
  return !bFinished;
 }
};
TUniquePtr<FDriver> Driver;
}

void NXTLiveAcceptance::Start()
{
 FString Role;if(!FParse::Value(FCommandLine::Get(),TEXT("NXTLiveRole="),Role))return;
 Driver=MakeUnique<FDriver>();Driver->Role=Role;
 if(!Driver->Validate()){if(!Driver->bFinished)Driver->Finish(false,TEXT("Unsafe or incomplete live acceptance arguments/project sentinel."));return;}
 Driver->TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(Driver.Get(),&FDriver::Tick),.1f);
}
void NXTLiveAcceptance::Stop()
{
 if(Driver){FTSTicker::GetCoreTicker().RemoveTicker(Driver->TickHandle);Driver.Reset();}
}
#endif
