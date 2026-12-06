#include "NXTPlayerController.h"
#include "NXTPlayerPawn.h"
#include "NXTRivalActor.h"
#include "NXTMainWidget.h"
#include "NXTWorldData.h"
#include "NXTFieldGameplay.h"
#include "NXTSettings.h"
#include "NXTExtensionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameUserSettings.h"
#include "InputCoreTypes.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void ANXTPlayerController::HandleLocalShortcuts()
{
 if(!IsLocalController())return;
 // Escape remains available even while editing text or during a battle.
 if(Screen&&WasInputKeyJustPressed(EKeys::Escape)&&Screen->HandleEscape())return;
 if(!GetDefault<UNXTSettings>()->bEnableGameShortcuts)return;
 if(WasInputKeyJustPressed(EKeys::F11))if(auto* Settings=UGameUserSettings::GetGameUserSettings())
 {
  Settings->SetFullscreenMode(Settings->GetFullscreenMode()==EWindowMode::Windowed?EWindowMode::WindowedFullscreen:EWindowMode::Windowed);
  Settings->ApplyResolutionSettings(false);Settings->ConfirmVideoMode();Settings->SaveSettings();
 }
 if(!bClientJoined||!Screen||Screen->IsTyping())return;
 if(ClientBattle.bActive||Screen->HasBattleScreen()){Screen->HandleBattleKeys();return;}
 if(WasInputKeyJustPressed(EKeys::P))Screen->OpenPanel(TEXT("party"));
 else if(WasInputKeyJustPressed(EKeys::B))Screen->OpenPanel(TEXT("bag"));
 else if(WasInputKeyJustPressed(EKeys::M))Screen->OpenPanel(TEXT("atlas"));
 else if(WasInputKeyJustPressed(EKeys::J))Screen->OpenPanel(TEXT("journal"));
 else if(WasInputKeyJustPressed(EKeys::G))Screen->OpenPanel(TEXT("dex"));
 else if(WasInputKeyJustPressed(EKeys::H)||WasInputKeyJustPressed(EKeys::Slash))Screen->OpenPanel(TEXT("help"));
 else if(WasInputKeyJustPressed(EKeys::Enter))Screen->FocusChat();
 if(WasInputKeyJustPressed(EKeys::Add)||WasInputKeyJustPressed(EKeys::Equals))AdjustCameraZoom(1);
 if(WasInputKeyJustPressed(EKeys::Subtract)||WasInputKeyJustPressed(EKeys::Hyphen))AdjustCameraZoom(-1);
}
void ANXTPlayerController::AdjustCameraZoom(int32 Steps)
{
 if(!IsLocalController()||!bClientJoined||ClientBattle.bActive)return;
 if(auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn()))TrainerPawn->AdjustLocalZoom(FMath::Clamp(Steps,-1,1));
}
void ANXTPlayerController::InspectTrainerAtCursor()
{
 if(!IsLocalController()||!bClientJoined||ClientBattle.bActive||!GetDefault<UNXTSettings>()->bEnableWorldClickMenus)return;
 const auto* OwnPawn=Cast<ANXTPlayerPawn>(GetPawn());if(!OwnPawn)return;
 float X=0,Y=0;if(!GetMousePosition(X,Y))return;const FVector2D Cursor(X,Y);
 auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();const float TileSize=Data->GetTileSize();
 AActor* Best=nullptr;double BestDistance=MAX_dbl;
 // Sprite meshes deliberately have no physical collision. Project their visual
 // footprints; the transparent UMG backplate calls this only for world clicks.
 auto Consider=[&](AActor* Actor,const FString& Map)
 {
  if(!IsValid(Actor)||Actor==OwnPawn||Map!=OwnPawn->MapId||Actor->IsHidden())return;
  const FVector Feet=Actor->GetActorLocation();FVector2D Centre,Edge;
  if(!ProjectWorldLocationToScreen(Feet+FVector(0,-TileSize*.45f,0),Centre,false)
   ||!ProjectWorldLocationToScreen(Feet+FVector(TileSize,0,0),Edge,false))return;
  FVector2D Base;if(!ProjectWorldLocationToScreen(Feet,Base,false))return;
  const double Pixels=FMath::Clamp(FVector2D::Distance(Base,Edge),6.,200.);
  const double DX=FMath::Abs(Cursor.X-Centre.X),DY=FMath::Abs(Cursor.Y-Centre.Y);
  if(DX>FMath::Max(12.,Pixels*.65)||DY>FMath::Max(18.,Pixels*1.1))return;
  const double Distance=FVector2D::DistSquared(Cursor,Centre);
  if(Distance<BestDistance){Best=Actor;BestDistance=Distance;}
 };
 for(TActorIterator<ANXTPlayerPawn> It(GetWorld());It;++It)Consider(*It,It->MapId);
 for(TActorIterator<ANXTRivalActor> It(GetWorld());It;++It)Consider(*It,It->Rival.MapId);
 if(Best)ServerInspectTrainer(Best);
}
void ANXTPlayerController::RequestTrainerInspectionByName(const FString& Name,bool bRival)
{
 if(!IsLocalController()||!bClientJoined||Name.IsEmpty()||Name.Len()>32)return;
 const auto* Own=Cast<ANXTPlayerPawn>(GetPawn());if(!Own)return;
 if(bRival){for(TActorIterator<ANXTRivalActor> It(GetWorld());It;++It)if(It->Rival.MapId==Own->MapId&&It->Rival.Name==Name){ServerInspectTrainer(*It);return;}}
 else {for(TActorIterator<ANXTPlayerPawn> It(GetWorld());It;++It)if(*It!=Own&&It->MapId==Own->MapId&&It->TrainerName==Name){ServerInspectTrainer(*It);return;}}
 ClientNotice_Implementation(TEXT("That trainer is no longer visible nearby."));
}
void ANXTPlayerController::ServerInspectTrainer_Implementation(AActor* Target)
{
 const double Now=FPlatformTime::Seconds();if(!HasLiveAccount()||Now<NextInspectionQuery)return;NextInspectionQuery=Now+.3;
 if(!IsValid(Target)||Target->GetWorld()!=GetWorld()||Target==GetPawn())return;
 FNXTTrainerInspection View;
 if(const auto* TrainerPawn=Cast<ANXTPlayerPawn>(Target))
 {
  const auto* Other=Cast<ANXTPlayerController>(TrainerPawn->GetController());if(!Other||!Other->HasLiveAccount())return;
  const auto& P=Other->GetServerProfile();if(P.Party.IsEmpty())return;
  View.Name=P.DisplayName;View.MapId=P.MapId;View.Tile=P.Tile;View.bBusy=Other->IsGameplayBusy();
  View.Species=P.Party[0].Species;View.Variety=P.Party[0].Variety;View.Level=P.Party[0].Level;
 }
 else if(const auto* Rival=Cast<ANXTRivalActor>(Target))
 {
  FNXTRivalView Current;auto* Rivals=GetWorld()->GetSubsystem<UNXTRivalSubsystem>();
  if(!Rivals||!Rivals->GetCompetitionRival(Rival->Rival.Id,Current))return;
  View.bRival=true;View.RivalId=Current.Id;View.Name=Current.Name;View.MapId=Current.MapId;View.Tile=Current.Tile;View.bBusy=Current.bBusy;
  View.Species=Current.FollowerSpecies;View.Variety=Current.FollowerVariety;View.Level=Current.FollowerLevel;
 }
 else return;
 const int64 Distance=FMath::Abs(int64(View.Tile.X)-Profile.Tile.X)+FMath::Abs(int64(View.Tile.Y)-Profile.Tile.Y);
 if(View.MapId!=Profile.MapId||Distance>FMath::Clamp(GetDefault<UNXTSettings>()->InspectionDistance,1,64))
 {ClientNotice(TEXT("Move closer to inspect that trainer."));return;}
 View.bValid=true;ClientTrainerInspection(View);
}
void ANXTPlayerController::ClientTrainerInspection_Implementation(const FNXTTrainerInspection& View)
{
 if(!bClientJoined||!View.bValid||View.MapId!=ClientProfile.MapId||View.Name.IsEmpty()||View.Name.Len()>32||View.MapId.Len()>96||View.Species.Len()>64||View.Variety.Len()>16||View.Level<1||View.Level>100||View.RivalId<0||View.RivalId>5000)return;
 if(Screen)Screen->ShowTrainerInspection(View);
}
void ANXTPlayerController::ServerContextInteract_Implementation(int32 NearbyObjectId)
{
 if(IsExtensionMutationBlocked()||!HasLiveAccount()||IsGameplayBusy()||IsGameplayFrozen()||FPlatformTime::Seconds()<NextAction||NearbyObjectId< -1||NearbyObjectId>10000)return;
 FNXTProfile Context=Profile;if(auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn()))Context.FieldCounters.Add(TEXT("facing"),TrainerPawn->Facing);
 FString Action;if(GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->ResolveContextAction(Context,Action)){ProcessAction(Action,TEXT(""));return;}
 if(NearbyObjectId>=0)ServerInteract_Implementation(NearbyObjectId);
 else {NextAction=FPlatformTime::Seconds()+.3;ClientNotice(TEXT("Face a nearby person, item or field mechanism to interact."));}
}
void ANXTPlayerController::ServerJournalQuery_Implementation()
{
 const double Now=FPlatformTime::Seconds();if(!HasLiveAccount()||Now<NextJournalQuery)return;NextJournalQuery=Now+.5;bJournalRequested=true;LastSentJournalState.Empty();SendJournalState();
}
void ANXTPlayerController::SendJournalState()
{
 if(!HasAuthority()||!HasLiveAccount()||!bJournalRequested)return;
 FString Payload=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->BuildJournalState(Profile);
 const FTCHARToUTF8 Encoded(*Payload);if(Payload.IsEmpty()||Encoded.Length()>32768){ClientNotice(TEXT("The adventure journal could not be built within its network limit."));return;}
 if(Payload!=LastSentJournalState){LastSentJournalState=Payload;ClientJournalState(Payload);}
}
void ANXTPlayerController::ClientJournalState_Implementation(const FString& Payload)
{
 if(Payload.Len()>32768)return;const FTCHARToUTF8 Encoded(*Payload);if(Encoded.Length()>32768)return;
 TSharedPtr<FJsonObject> Object;if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Payload),Object)||!Object)return;
 JournalState=Payload;if(Screen)Screen->Refresh();
}
void ANXTPlayerController::ServerRivalActivityQuery_Implementation(int32 Page)
{
 const double Now=FPlatformTime::Seconds();if(!HasLiveAccount()||Page<0||Page>10||Now<NextActivityQuery)return;NextActivityQuery=Now+.5;
 FNXTRivalActivityPage View;if(auto* Rivals=GetWorld()->GetSubsystem<UNXTRivalSubsystem>();Rivals&&Rivals->BuildActivityPage(Page,View))ClientRivalActivityPage(View);
}
void ANXTPlayerController::ClientRivalActivityPage_Implementation(const FNXTRivalActivityPage& Page)
{
 if(Page.Page<0||Page.Page>10||Page.Total<0||Page.Total>256||Page.Entries.Num()>25||Page.LatestSequence<0)return;
 for(const auto& Entry:Page.Entries)if(Entry.Sequence<1||Entry.UnixSeconds<0||Entry.RivalId<1||Entry.RivalId>5000||Entry.Name.Len()>32||Entry.Summary.Len()>384)return;
 RivalActivityPage=Page;if(Screen)Screen->Refresh();
}
void ANXTPlayerController::PublishMovement(const FNXTProfile& Before,bool bDurable)
{
 if(!HasAuthority()||!bJoined||(Before.MapId==Profile.MapId&&Before.Tile==Profile.Tile))return;
 if(auto* Hooks=GetWorld()->GetSubsystem<UNXTExtensionSubsystem>())
 {
  FNXTExtensionEvent Event;Event.Type=ENXTExtensionEventType::Move;Event.PlayerName=Profile.DisplayName;Event.MapId=Profile.MapId;Event.Tile=Profile.Tile;
  Event.PreviousMapId=Before.MapId;Event.PreviousTile=Before.Tile;Event.bPersistenceConfirmed=bDurable;Hooks->Publish(Event);
 }
}
bool ANXTPlayerController::IsExtensionMutationBlocked()const
{
 const auto* Hooks=GetWorld()?GetWorld()->GetSubsystem<UNXTExtensionSubsystem>():nullptr;
 return Hooks&&(Hooks->IsDispatchingNotification()||Hooks->IsWorldShuttingDown());
}
