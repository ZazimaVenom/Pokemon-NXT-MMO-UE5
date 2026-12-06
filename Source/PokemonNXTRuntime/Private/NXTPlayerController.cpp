#include "NXTPlayerController.h"
#include "NXTPixelPresentation.h"
#include "NXTSessionService.h"
#include "NXTMainWidget.h"
#include "NXTGameMode.h"
#include "NXTPlayerPawn.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "NXTGameplay.h"
#include "NXTFieldGameplay.h"
#include "NXTSocialSubsystem.h"
#include "NXTAdminSubsystem.h"
#include "NXTRankingSubsystem.h"
#include "NXTAuthGate.h"
#include "NXTExtensionSubsystem.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "NXTAudioSubsystem.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/GameSession.h"
#include "InputCoreTypes.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonWriter.h"
#include "NXTFieldDelta.h"
#include "NXTCollectionQuery.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
ANXTPlayerController::ANXTPlayerController()
{
 PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.bStartWithTickEnabled=true;
 bAutoManageActiveCameraTarget=true;
}
bool ANXTPlayerController::ServerExecRPC_Validate(const FString& Msg)
{return NXTAuthPolicy::AllowsHostConsole(HasAuthority(),IsLocalController(),GetNetConnection()!=nullptr,size_t(Msg.Len()));}
void ANXTPlayerController::ServerExecRPC_Implementation(const FString& Msg)
{
 // Check again for direct/native invocation, which does not run RPC validation.
 if(ServerExecRPC_Validate(Msg))Super::ServerExecRPC_Implementation(Msg);
}
bool ANXTPlayerController::ServerToggleAILogging_Validate()
{return NXTAuthPolicy::AllowsHostConsole(HasAuthority(),IsLocalController(),GetNetConnection()!=nullptr);}
void ANXTPlayerController::ServerToggleAILogging_Implementation()
{if(ServerToggleAILogging_Validate())Super::ServerToggleAILogging_Implementation();}
void ANXTPlayerController::AddCheats(bool bForce)
{if(NXTAuthPolicy::AllowsHostConsole(HasAuthority(),IsLocalController(),GetNetConnection()!=nullptr))Super::AddCheats(bForce);}
void ANXTPlayerController::EnableCheats()
{if(NXTAuthPolicy::AllowsHostConsole(HasAuthority(),IsLocalController(),GetNetConnection()!=nullptr))Super::EnableCheats();}
void ANXTPlayerController::BeginPlay()
{
 Super::BeginPlay();SetActorTickEnabled(true);
 if(HasAuthority()){SessionId=FGuid::NewGuid().ToString(EGuidFormats::Digits);LoginDeadline=FPlatformTime::Seconds()+FMath::Clamp(GetDefault<UNXTSettings>()->LoginTimeoutSeconds,10.f,120.f);}
 if(IsLocalController())
 {
  NXTPixelPresentation::Acquire(*this);
  GetGameInstance()->GetSubsystem<UNXTWorldData>()->ResetHostSettings();
  GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->ResetClientState();
  Screen=CreateWidget<UNXTMainWidget>(this,UNXTMainWidget::StaticClass());if(Screen)Screen->AddToViewport();bShowMouseCursor=true;FInputModeGameAndUI Mode;Mode.SetHideCursorDuringCapture(false);Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);SetInputMode(Mode);
  auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>();if(Session->bPendingLogin){ClientAuthAttemptGeneration=Session->GetAttemptGeneration();Session->bPendingLogin=false;const auto* Gate=GetGameInstance()->GetSubsystem<UNXTAuthGate>();ServerBeginAuth(Session->Username,Session->bRegister,NXTAuthPolicy::ProtocolVersion,Gate->GetContentFingerprint());}
 }
}
void ANXTPlayerController::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);const double Now=FPlatformTime::Seconds();
 UpdateLocalWorldView();HandleLocalShortcuts();
 if(HasAuthority()&&bAuthenticated&&!bClosed&&Now>=NextModerationCheck)
 {
  NextModerationCheck=Now+1.;FString Error;
  if(!GetGameInstance()->GetSubsystem<UNXTAccountStore>()->IsSessionLoginAllowed(SessionId,Error)){DisconnectForAdministration(Error);return;}
 }
 if(HasAuthority()&&!bAuthenticated&&!bClosed&&Now>LoginDeadline&&GetWorld()->GetAuthGameMode<ANXTWorldGameMode>())
 {bClosed=true;ClientNotice(TEXT("Login timed out. Return to the menu to reconnect."));if(auto* GM=GetWorld()->GetAuthGameMode<ANXTWorldGameMode>())if(GM->GameSession)GM->GameSession->KickPlayer(this,FText::FromString(TEXT("Login timed out")));}
 if(HasAuthority()&&HasLiveAccount()&&Battle.bActive&&BattleDeadline>0&&Now>=BattleDeadline)
 {
  ProcessAction(TEXT("timeout"),TEXT(""),true);
  // A failed durable commit should retry shortly, not grant another full turn.
  if(Battle.bActive&&BattleDeadline<=Now)BattleDeadline=Now+1.;
 }
 if(HasAuthority()&&HasLiveAccount()&&PendingRankingPage>=0&&Now>=NextRankingRetry)
 {
  NextRankingRetry=Now+.5;
  auto* Rankings=GetGameInstance()->GetSubsystem<UNXTRankingSubsystem>();
  if(!Rankings||Now>=RankingRetryDeadline){PendingRankingPage=-1;ClientNotice(TEXT("Rankings are taking longer to load. Use Refresh to try again."));}
  else if(!Rankings->IsRebuilding())
  {
   const int32 Page=PendingRankingPage;PendingRankingPage=-1;FNXTRankingPage Result;FString Error;
   if(Rankings->BuildPage(Profile,Page,bPendingPersonalRanking,Result,Error))ClientRankingPage(Result);else ClientNotice(Error);
  }
 }
 if(!IsLocalController()||!bClientJoined||ClientBattle.bActive)return;
 if(Screen&&(Screen->IsTyping()||Screen->HasBattleScreen()))return;
 if(WasInputKeyJustPressed(EKeys::E))InteractNearest();
 if(Now<NextInput)return;
 int32 DX=0,DY=0;
 if(IsInputKeyDown(EKeys::W)||IsInputKeyDown(EKeys::Up))DY=-1;else if(IsInputKeyDown(EKeys::S)||IsInputKeyDown(EKeys::Down))DY=1;else if(IsInputKeyDown(EKeys::A)||IsInputKeyDown(EKeys::Left))DX=-1;else if(IsInputKeyDown(EKeys::D)||IsInputKeyDown(EKeys::Right))DX=1;
 if(DX||DY){ServerStep(DX,DY);NextInput=Now+FMath::Max(.065f,FMath::Clamp(ClientStepSeconds,.08f,1.f)*(ClientProfile.bBicycle?.5f:1.f));}
}
void ANXTPlayerController::UpdateLocalWorldView()
{
 if(!IsLocalController()||!bClientJoined)return;
 auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn());
 if(TrainerPawn)TrainerPawn->RefreshLocalPresentation();
 // The menu's editable widgets are replaced on joining. Return keyboard focus
 // once, so held movement and Escape reach the controller after that rebuild.
 if(bFocusWorldAfterJoin&&TrainerPawn)
 {
  bFocusWorldAfterJoin=false;bShowMouseCursor=true;
  FInputModeGameAndUI Mode;Mode.SetHideCursorDuringCapture(false);
  Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);SetInputMode(Mode);
  UWidgetBlueprintLibrary::SetFocusToGameViewport();
 }
 FString Error=TrainerPawn?TrainerPawn->GetPresentationError():FString();
 if(!TrainerPawn&&WorldPresentationDeadline>0&&FPlatformTime::Seconds()>=WorldPresentationDeadline)
  Error=TEXT("Your trainer did not finish loading. Use Leave game to return to the menu and reconnect.");
 if(Error!=LastPresentationError)
 {
  const FString Previous=LastPresentationError;LastPresentationError=Error;
  if(!Error.IsEmpty()){UE_LOG(LogTemp,Warning,TEXT("Pokemon NXT presentation: %s"),*Error);ClientNotice_Implementation(Error);}
  else if(!Previous.IsEmpty()&&Status==Previous)ClientNotice_Implementation(TEXT("World view restored."));
 }
}
void ANXTPlayerController::EndPlay(const EEndPlayReason::Type Reason){NXTPixelPresentation::Release(*this);CloseAccountInternal(false);if(Screen)Screen->RemoveFromParent();Super::EndPlay(Reason);}
void ANXTPlayerController::CloseAccount()
{if(!IsExtensionMutationBlocked())CloseAccountInternal(false);}
bool ANXTPlayerController::PrepareAccountCheckpoint(FString& Error)
{
 Error.Reset();if(!HasAuthority()||IsExtensionMutationBlocked()){Error=TEXT("Only an active host operation can checkpoint an account.");return false;}
 // Include spawn/field normalization before the first ordinary player action.
 // Profile is the authoritative adventure state, never the cloned duel view.
 return !bAuthenticated||SessionId.IsEmpty()||StoreProfile(false,Error);
}
void ANXTPlayerController::CloseAccountAfterCheckpoint()
{CloseAccountInternal(true);}
void ANXTPlayerController::CloseAccountInternal(bool bAlreadyCheckpointed)
{
 if(!HasAuthority()||SessionId.IsEmpty()||bClosingAccount)return;
 TGuardValue<bool> Closing(bClosingAccount,true);const bool WasJoined=bJoined&&bAuthenticated;
 FNXTExtensionEvent Event;Event.Type=ENXTExtensionEventType::Logout;Event.PlayerName=Profile.DisplayName;Event.MapId=Profile.MapId;Event.Tile=Profile.Tile;Event.bPersistenceConfirmed=bAlreadyCheckpointed;
 if(auto* Admin=GetGameInstance()->GetSubsystem<UNXTAdminSubsystem>())Admin->CancelTestBattle(this);
 if(auto* Social=GetWorld()->GetSubsystem<UNXTSocialSubsystem>())Social->RemovePlayer(this);
 if(ActiveRival>=0){if(auto* Rivals=GetWorld()->GetSubsystem<UNXTRivalSubsystem>())Rivals->CancelBattle(ActiveRival,this);ActiveRival=-1;}
 if(bAuthenticated){if(!bAlreadyCheckpointed){FString Error;Event.bPersistenceConfirmed=StoreProfile(true,Error);}GetGameInstance()->GetSubsystem<UNXTGameplay>()->EndSession(Profile.DisplayName);}
 GetGameInstance()->GetSubsystem<UNXTAccountStore>()->EndSession(SessionId);SessionId.Empty();bAuthenticated=false;bJoined=false;
 if(WasJoined)if(auto* Hooks=GetWorld()->GetSubsystem<UNXTExtensionSubsystem>())Hooks->Publish(Event);
}
void ANXTPlayerController::ServerBeginAuth_Implementation(const FString& User,bool Register,int32 Protocol,const FString& ContentFingerprint)
{
 if(IsExtensionMutationBlocked())return;
 const double Now=FPlatformTime::Seconds();if(bAuthenticated||bClosed||Now<NextAuth||!GetWorld()->GetAuthGameMode<ANXTWorldGameMode>())return;NextAuth=Now+FMath::Clamp(GetDefault<UNXTSettings>()->AuthMinimumRequestSeconds,.1f,10.f);
 bContentAccepted=false;
 auto* Gate=GetGameInstance()->GetSubsystem<UNXTAuthGate>();FString Error;
 if(!Gate->AllowAttempt(this,Error)||!Gate->CheckContent(Protocol,ContentFingerprint,Error)){ClientAuthResult(false,Error);return;}
 if(User.Len()>24){ClientAuthResult(false,TEXT("Invalid account name."));return;}
 if(Register&&!GetDefault<UNXTSettings>()->bAllowRegistration){ClientAuthResult(false,TEXT("Account registration is closed on this host."));return;}
 FNXTAuthChallenge Challenge;
 if(GetGameInstance()->GetSubsystem<UNXTAccountStore>()->BeginAuthentication(SessionId,User,Register,Challenge,Error)){bContentAccepted=true;ClientChallenge(Challenge,NXTAuthPolicy::ProtocolVersion,Gate->GetContentFingerprint());}else ClientAuthResult(false,Error);
}
void ANXTPlayerController::ClientChallenge_Implementation(const FNXTAuthChallenge& Challenge,int32 Protocol,const FString& ContentFingerprint)
{
 auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>();
 if(ClientAuthAttemptGeneration!=Session->GetAttemptGeneration())return;
 FString ContentError;if(!GetGameInstance()->GetSubsystem<UNXTAuthGate>()->CheckContent(Protocol,ContentFingerprint,ContentError)){Session->ClearSecret();ClientAuthResult_Implementation(false,ContentError);return;}
 FString RequestedUser;
 if(!UNXTAccountStore::CanonicalizeUsername(Session->Username,RequestedUser)||Challenge.User!=RequestedUser||Challenge.bRegister!=Session->bRegister)
 {Session->ClearSecret();ClientAuthResult_Implementation(false,TEXT("This sign-in challenge no longer matches your request. Reconnect from the menu."));return;}
 const uint64 Attempt=Session->GetAttemptGeneration();
 FString Secret=Session->Password;Session->ClearSecret();Status=TEXT("Verifying account…");
 TWeakObjectPtr<ANXTPlayerController> Weak(this);
 UNXTAccountStore::BuildClientResponseAsync(Challenge,Secret,FString(),[Weak,Attempt](bool Success,FString Response,FString Error)
 {if(!Weak.IsValid())return;auto* CurrentSession=Weak->GetGameInstance()->GetSubsystem<UNXTSessionService>();if(CurrentSession->GetAttemptGeneration()!=Attempt)return;if(Success)Weak->ServerAuthResponse(Response);else Weak->ClientAuthResult_Implementation(false,Error);});
 if(!Secret.IsEmpty())FMemory::Memzero(Secret.GetCharArray().GetData(),Secret.GetCharArray().Num()*sizeof(TCHAR));
}
void ANXTPlayerController::ServerAuthResponse_Implementation(const FString& Response)
{
 if(IsExtensionMutationBlocked())return;
 if(bAuthenticated||bClosed||!bContentAccepted||Response.Len()>8192)return;FString Error;
 if(GetGameInstance()->GetSubsystem<UNXTAccountStore>()->CompleteAuthentication(SessionId,Response,Profile,Error)){bAuthenticated=true;ClientAuthResult(true,TEXT("Account verified. Choose Join World to begin."));SendView(TEXT("Welcome, ")+Profile.DisplayName);}
 else ClientAuthResult(false,Error);
}
void ANXTPlayerController::ClientAuthResult_Implementation(bool Success,const FString& Message)
{
 auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>();
 if(ClientAuthAttemptGeneration!=Session->GetAttemptGeneration())return;
 Session->ClearSecret();bClientAuthenticated=Success;Status=Message;if(Screen)Screen->Refresh();
}
void ANXTPlayerController::RequestJoin(const FString& Region,const FString& Starter,const FString& Appearance){ServerJoinWorld(Region,Starter,Appearance);}
void ANXTPlayerController::ServerJoinWorld_Implementation(const FString& Region,const FString& Starter,const FString& Appearance)
{
 if(IsExtensionMutationBlocked())return;
 if(!bAuthenticated||bJoined||bClosed)return;
 FString PermissionError;if(!GetGameInstance()->GetSubsystem<UNXTAccountStore>()->IsSessionLoginAllowed(SessionId,PermissionError)){DisconnectForAdministration(PermissionError);return;}
 auto* Gameplay=GetGameInstance()->GetSubsystem<UNXTGameplay>();
 if(Appearance!=TEXT("red")&&Appearance!=TEXT("leaf")){ClientNotice(TEXT("Choose a trainer appearance."));return;}
 if(Profile.Party.IsEmpty())
 {
  static const TArray<FString> Allowed={TEXT("fr_1"),TEXT("fr_4"),TEXT("fr_7"),TEXT("fr_152"),TEXT("fr_155"),TEXT("fr_158")};
  if((Region!=TEXT("Kanto")&&Region!=TEXT("Johto"))||!Allowed.Contains(Starter))return;
  FNXTProfile Before=Profile;Gameplay->NewProfile(Profile,Region,Starter);Profile.Appearance=Appearance;FString Error;if(!StoreProfile(true,Error)){Profile=Before;ClientNotice(Error);return;}
 }
 auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();if(!Data->Map(Profile.MapId).IsValid()){ClientNotice(TEXT("Saved map is missing; host content is incomplete."));return;}
 const FNXTProfile BeforeJoin=Profile;GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->RefreshProfile(Profile);
 if(!Data->IsWalkable(Profile.MapId,Profile.Tile,Profile.bSurf)&&!GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->CanMove(Profile,Profile.Tile,Profile.Tile,true))Profile.Tile=Data->SpawnTile(Profile.MapId);
 FString JoinSaveError;if(!StoreProfile(true,JoinSaveError)){Profile=BeforeJoin;ClientNotice(JoinSaveError);return;}
 FActorSpawnParameters Params;Params.Owner=this;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto* TrainerPawn=GetWorld()->SpawnActor<ANXTPlayerPawn>(ANXTPlayerPawn::StaticClass(),Data->TileToWorld(Profile.MapId,Profile.Tile),FRotator::ZeroRotator,Params);
 if(!TrainerPawn){ClientNotice(TEXT("Unable to spawn trainer."));return;}
 TrainerPawn->TrainerName=Profile.DisplayName;TrainerPawn->SetGridPosition(Profile.MapId,Profile.Tile);TrainerPawn->OnRep_Name();TrainerPawn->SetAppearance(Profile);Possess(TrainerPawn);
 if(GetPawn()!=TrainerPawn||TrainerPawn->GetController()!=this)
 {TrainerPawn->Destroy();ClientNotice(TEXT("Unable to take control of your trainer. Try Join World again."));return;}
 TrainerPawn->RefreshLocalPresentation();bJoined=true;GetWorld()->GetSubsystem<UNXTSocialSubsystem>()->RegisterPlayer(this);SendView(GetDefault<UNXTSettings>()->WelcomeMessage.Left(1024)+TEXT("\nWASD / arrows to move • E to interact • P/B/M/J/G/H menus • +/- zoom"));
 if(auto* Hooks=GetWorld()->GetSubsystem<UNXTExtensionSubsystem>()){FNXTExtensionEvent Event;Event.Type=ENXTExtensionEventType::Login;Event.PlayerName=Profile.DisplayName;Event.MapId=Profile.MapId;Event.Tile=Profile.Tile;Event.bPersistenceConfirmed=true;Hooks->Publish(Event);}
}
bool ANXTPlayerController::StoreProfile(bool Durable,FString& Error)
{
 auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();return Durable?Store->UpdateProfile(SessionId,Profile,Error):Store->MarkProfileDirty(SessionId,Profile,Error);
}
void ANXTPlayerController::ApplyPosition(){if(auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn())){TrainerPawn->SetGridPosition(Profile.MapId,Profile.Tile);TrainerPawn->SetAppearance(Profile);}}
bool ANXTPlayerController::IsGameplayFrozen()const
{
 auto* Store=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTAccountStore>():nullptr;
 return HasAuthority()&&(!Store||Store->IsSessionFrozen(SessionId));
}
bool ANXTPlayerController::IsTradingRestricted()const
{
 auto* Store=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTAccountStore>():nullptr;
 return HasAuthority()&&(!Store||Store->IsSessionFrozen(SessionId)||Store->IsSessionTradeBlocked(SessionId));
}
void ANXTPlayerController::DisconnectForAdministration(const FString& Reason)
{
 if(!HasAuthority()||bClosed||IsExtensionMutationBlocked())return;
 FNXTProfile Latest;if(GetGameInstance()->GetSubsystem<UNXTAccountStore>()->GetProfile(SessionId,Latest))Profile=MoveTemp(Latest);
 bClosed=true;CloseAccount();ClientAdminDisconnect(Reason.Left(512));
 if(!IsLocalController())if(auto* GM=GetWorld()->GetAuthGameMode<ANXTWorldGameMode>())if(GM->GameSession)GM->GameSession->KickPlayer(this,FText::FromString(Reason.Left(512)));
}
void ANXTPlayerController::ClientAdminDisconnect_Implementation(const FString& Reason)
{
 bClientAuthenticated=false;bClientJoined=false;
 if(auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>()){Session->ReturnToMenu();Session->Status=Reason.Left(512);}
}
void ANXTPlayerController::ServerStep_Implementation(int32 DX,int32 DY)
{
 if(IsExtensionMutationBlocked())return;
 const double Now=FPlatformTime::Seconds();if(!HasLiveAccount()||IsGameplayBusy()||IsGameplayFrozen()||Now<NextMove||!(((DX==-1||DX==1)&&DY==0)||((DY==-1||DY==1)&&DX==0)))return;
 NextMove=Now+FMath::Max(.065f,FMath::Clamp(GetDefault<UNXTSettings>()->StepSeconds,.08f,1.f)*(Profile.bBicycle?.5f:1.f))*.95;
 auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn());if(!TrainerPawn)return;TrainerPawn->Facing=DY>0?0:DY<0?1:DX<0?2:3;
 FNXTProfile Before=Profile;FNXTBattleView BeforeBattle=Battle;Profile.FieldCounters.Add(TEXT("facing"),TrainerPawn->Facing);FString Message;auto* Field=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>();
 bool PortalTransition=false;
 if(!Field->ResolveTransition(Profile,DX,DY,Message,&PortalTransition)){Profile=Before;if(!Message.IsEmpty())ClientNotice(Message);return;}
 auto* Gameplay=GetGameInstance()->GetSubsystem<UNXTGameplay>();if(!Gameplay->BeginTransaction(Profile.DisplayName)){Profile=Before;return;}
 const FString ArrivedMap=Profile.MapId;const FIntPoint ArrivedTile=Profile.Tile;
 Field->OnStep(Profile,Battle,Message);
 const bool Relocated=PortalTransition||Profile.MapId!=ArrivedMap||Profile.Tile!=ArrivedTile;
 if(Relocated)Gameplay->MarkTravelCooldown(Profile);else Gameplay->OnStep(Profile,Battle,Profile.bSurf);
 FString Error;if(!StoreProfile(false,Error)){Gameplay->RollbackTransaction(Profile.DisplayName);Profile=Before;Battle=BeforeBattle;ClientNotice(Error);return;}Gameplay->CommitTransaction(Profile.DisplayName);if(Battle.bActive)BattleDeadline=Now+FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f);ApplyPosition();SendFieldState();
 if(Battle.bActive||!Message.IsEmpty()||Profile.MapId!=Before.MapId)SendView(Battle.bActive?TEXT("A wild Pokemon appeared!"):Message);
 PublishMovement(Before,false);
}
void ANXTPlayerController::SendAction(const FString& Action,const FString& Argument){ServerAction(Action,Argument,ClientViewRevision,ClientBattle.BattleId,ClientBattle.Turn);}
void ANXTPlayerController::ServerAction_Implementation(const FString& Action,const FString& Argument,int32 ExpectedRevision,const FString& ExpectedBattleId,int32 ExpectedTurn)
{
 if(IsExtensionMutationBlocked())return;
 if(!HasLiveAccount()||ExpectedBattleId.Len()>128)return;
 if(Action==TEXT("field_reserve_page")){if(Argument.Len()<=2&&Argument.IsNumeric())ServerReserveQuery_Implementation(FCString::Atoi(*Argument),RequestedReserveSearch,RequestedReserveSort);return;}
 if(auto* Admin=GetGameInstance()->GetSubsystem<UNXTAdminSubsystem>();Admin&&Admin->IsTestBattle(this))
 {
  const double Now=FPlatformTime::Seconds();if(Now<NextAction||Action.Len()>32||Argument.Len()>256||ExpectedBattleId!=ServerDuelId||ExpectedTurn!=ServerDuelTurn)return;
  NextAction=Now+.15;Admin->HandleTestAction(this,Action,Argument);return;
 }
 // A peer's queued choice updates both views without changing the duel turn.
 // Inventory revisions cannot sequence this case: validate the locked duel instead.
 if(bSocialLocked)
 {
  if(ServerDuelId.IsEmpty())return;
  if(ExpectedBattleId!=ServerDuelId||ExpectedTurn!=ServerDuelTurn)
  {
   const double Now=FPlatformTime::Seconds();
   if(Now>=NextAction){NextAction=Now+.3;GetWorld()->GetSubsystem<UNXTSocialSubsystem>()->ResendDuelView(this);}
   return;
  }
 }
 else if(ExpectedRevision!=ServerViewRevision)
 {
  const double Now=FPlatformTime::Seconds();if(Now>=NextAction){NextAction=Now+.3;SendView(TEXT("Your party or inventory changed. Please review the refreshed view."));}return;
 }
 ProcessAction(Action,Argument,false);
}
void ANXTPlayerController::ProcessAction(const FString& Action,const FString& Argument,bool bTimeout)
{
 if(IsExtensionMutationBlocked())return;
 const double Now=FPlatformTime::Seconds();if(!HasLiveAccount()||(!bTimeout&&Now<NextAction)||Action.Len()>32||Argument.Len()>256)return;if(!bTimeout)NextAction=Now+.15;
 if(!bTimeout&&Action!=TEXT("save")&&IsGameplayFrozen()){ClientNotice(TEXT("Gameplay is frozen by the host. Chat and character saving remain available."));return;}
 if(bSocialLocked){GetWorld()->GetSubsystem<UNXTSocialSubsystem>()->DuelAction(this,Action,Argument);return;}
 if(auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn()))Profile.FieldCounters.Add(TEXT("facing"),TrainerPawn->Facing);
 FNXTProfile Before=Profile;FNXTBattleView BattleBefore=Battle;const bool PreviousSurf=Cast<ANXTPlayerPawn>(GetPawn())?Cast<ANXTPlayerPawn>(GetPawn())->bSurf:false;FString Message;bool Changed=false;auto* Gameplay=GetGameInstance()->GetSubsystem<UNXTGameplay>();if(!Gameplay->BeginTransaction(Profile.DisplayName)){ClientNotice(TEXT("An action is already being committed. Please retry."));return;}
 if(bTimeout)Changed=Gameplay->HandleBattleTimeout(Profile,Battle,Message);
 else if(Action==TEXT("save")){if(!Battle.bActive&&Argument.IsEmpty()){Changed=true;Message=TEXT("Character saved on the host.");}else Message=TEXT("Finish your current battle before saving manually.");}
 else if(Action==TEXT("trainer_battle")){if(!Battle.bActive&&Argument.Len()<=5&&Argument.IsNumeric()){Message=Gameplay->Interact(Profile,Battle,FCString::Atoi(*Argument));Changed=Battle.bActive;}}
 else if(Action==TEXT("rival"))
 {
  if(Battle.bActive||Argument.Len()>6||!Argument.IsNumeric()){Gameplay->RollbackTransaction(Profile.DisplayName);return;}
  auto* Rivals=GetWorld()->GetSubsystem<UNXTRivalSubsystem>();TArray<FNXTCreature> Team;int32 Id=FCString::Atoi(*Argument);
  if(Rivals&&Rivals->TryBeginBattle(Id,Profile.MapId,Profile.Tile,Team,Message,this)){if(Gameplay->StartRivalBattle(Profile,Battle,Team,Argument)){ActiveRival=Id;ActiveRivalRating=Rivals->GetRating(Id);Changed=true;Message=TEXT("Rival challenge started.");}else Rivals->CancelBattle(Id,this);}
 }
 else
 {
  Changed=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->HandleAction(Profile,Battle,Action,Argument,Message);
  if(!Changed&&Message.IsEmpty())Changed=Gameplay->HandleAction(Profile,Battle,Action,Argument,Message);
 }
 const bool RivalEnded=Changed&&ActiveRival>=0&&!Battle.bActive;
 if(Changed&&!Battle.bActive&&(Profile.MapId!=Before.MapId||Profile.Tile!=Before.Tile))Gameplay->MarkTravelCooldown(Profile);
 if(RivalEnded)
 {
  const bool Won=Battle.WinnerSide==0;FString Error;
  if(!UNXTRankingSubsystem::RecordRivalResult(Profile,ActiveRival,Won,FDateTime::UtcNow().ToUnixTimestamp(),Error)){Changed=false;Message=Error;}
  else {Profile.CompetitiveRating=NXTRivalRules::Elo(Before.CompetitiveRating,ActiveRivalRating,Won,32);int32& Count=Won?Profile.CompetitiveWins:Profile.CompetitiveLosses;if(Count<MAX_int32)++Count;}
 }
 if(Changed){FString Error;if(!GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->ValidateLiveSurf(Profile,Error)||!StoreProfile(true,Error)){Gameplay->RollbackTransaction(Profile.DisplayName);Profile=Before;Battle=BattleBefore;Changed=false;if(auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn()))TrainerPawn->bSurf=PreviousSurf;if(Action==TEXT("rival")&&ActiveRival>=0){GetWorld()->GetSubsystem<UNXTRivalSubsystem>()->CancelBattle(ActiveRival,this);ActiveRival=-1;}Message=Error;}else Gameplay->CommitTransaction(Profile.DisplayName);}else {Gameplay->RollbackTransaction(Profile.DisplayName);Profile=Before;Battle=BattleBefore;}
 if(ActiveRival>=0&&Battle.bActive)GetWorld()->GetSubsystem<UNXTRivalSubsystem>()->RenewBattle(ActiveRival,this);
 if(ActiveRival>=0&&!Battle.bActive){GetWorld()->GetSubsystem<UNXTRivalSubsystem>()->FinishBattle(ActiveRival,Battle.WinnerSide==0,Before.CompetitiveRating,this);ActiveRival=-1;}
 if(Changed&&Battle.bActive)BattleDeadline=Now+FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f);else if(!Battle.bActive)BattleDeadline=0;
 ApplyPosition();SendView(Message);
 if(Changed)
 {
  if(BattleBefore.bActive&&!Battle.bActive)if(auto* Hooks=GetWorld()->GetSubsystem<UNXTExtensionSubsystem>())
  {
   FNXTExtensionEvent Event;Event.Type=ENXTExtensionEventType::BattleEnd;Event.PlayerName=Profile.DisplayName;Event.MapId=Profile.MapId;Event.Tile=Profile.Tile;Event.BattleKind=RivalEnded?TEXT("rival"):BattleBefore.Kind;
   Event.Outcome=Battle.Result;Event.bWon=Battle.WinnerSide==0;Event.bCaptured=Profile.Party.Num()+Profile.Storage.Num()>Before.Party.Num()+Before.Storage.Num();Event.bPersistenceConfirmed=true;Hooks->Publish(Event);
  }
  PublishMovement(Before,true);
 }
}
void ANXTPlayerController::InteractNearest()
{
 auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn());if(!TrainerPawn)return;
 auto Def=GetGameInstance()->GetSubsystem<UNXTWorldData>()->Map(TrainerPawn->MapId);if(!Def)return;
 const TArray<TSharedPtr<FJsonValue>>* Objects=nullptr;if(!Def->TryGetArrayField(TEXT("objects"),Objects)){ServerContextInteract(-1);return;}
 TSet<int32> Hidden;TMap<int32,FIntPoint> Moved;
 const auto State=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->GetClientState(TrainerPawn->MapId);
 if(State)
 {
  const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
  if(State->TryGetArrayField(TEXT("hidden"),Rows))for(const auto& Value:*Rows)if(Value.IsValid()&&Value->Type==EJson::Number)Hidden.Add(static_cast<int32>(Value->AsNumber()));
  if(State->TryGetArrayField(TEXT("moved"),Rows))for(const auto& Value:*Rows)
  {
   if(!Value.IsValid()||Value->Type!=EJson::Object)continue;const auto Object=Value->AsObject();int32 Id=0,X=0,Y=0;
   if(Object&&Object->TryGetNumberField(TEXT("id"),Id)&&Object->TryGetNumberField(TEXT("x"),X)&&Object->TryGetNumberField(TEXT("y"),Y))Moved.Add(Id,FIntPoint(X,Y));
  }
 }
 int32 BestId=-1,BestDistance=3;
 for(const auto& Value:*Objects)
 {
  const auto Object=Value->AsObject();if(!Object)continue;const int32 Id=Object->GetIntegerField(TEXT("id"));if(Hidden.Contains(Id))continue;
  const FIntPoint* Position=Moved.Find(Id);const FIntPoint Tile=Position?*Position:FIntPoint(Object->GetIntegerField(TEXT("x")),Object->GetIntegerField(TEXT("y")));
  const int32 Distance=FMath::Abs(Tile.X-TrainerPawn->Tile.X)+FMath::Abs(Tile.Y-TrainerPawn->Tile.Y);
  if(Distance<BestDistance){BestId=Id;BestDistance=Distance;}
 }
 ServerContextInteract(BestId);
}
void ANXTPlayerController::ServerInteract_Implementation(int32 ObjectId)
{
 if(IsExtensionMutationBlocked())return;
 const double Now=FPlatformTime::Seconds();if(!HasLiveAccount()||IsGameplayBusy()||IsGameplayFrozen()||Now<NextAction||ObjectId<0||ObjectId>10000)return;NextAction=Now+.3;
 if(auto* TrainerPawn=Cast<ANXTPlayerPawn>(GetPawn()))Profile.FieldCounters.Add(TEXT("facing"),TrainerPawn->Facing);
 auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();const TSharedPtr<FJsonObject>* Rom=nullptr;const TSharedPtr<FJsonObject>* Trainers=nullptr;const TSharedPtr<FJsonObject>* Trainer=nullptr;
 const FString Key=Profile.MapId+TEXT(":")+FString::FromInt(ObjectId);
 if(Data->Root->TryGetObjectField(TEXT("adventureRom"),Rom)&&(*Rom)->TryGetObjectField(TEXT("trainers"),Trainers)&&(*Trainers)->TryGetObjectField(Key,Trainer))
 {
  auto M=Data->Map(Profile.MapId);bool Near=false;for(auto V:M->GetArrayField(TEXT("objects"))){auto O=V->AsObject();if(O&&O->GetIntegerField(TEXT("id"))==ObjectId)Near=FMath::Abs(O->GetIntegerField(TEXT("x"))-Profile.Tile.X)+FMath::Abs(O->GetIntegerField(TEXT("y"))-Profile.Tile.Y)<=2;}
  if(!Near)return;auto Preview=MakeShared<FJsonObject>();Preview->SetNumberField(TEXT("object"),ObjectId);Preview->SetStringField(TEXT("name"),(*Trainer)->GetStringField(TEXT("name")));Preview->SetArrayField(TEXT("team"),(*Trainer)->GetArrayField(TEXT("team")));FString Json;FJsonSerializer::Serialize(Preview,TJsonWriterFactory<>::Create(&Json));ClientDialogue(TEXT("Review this trainer's team before challenging."),Json);return;
 }
 FNXTProfile Before=Profile;FNXTBattleView BattleBefore=Battle;auto* Gameplay=GetGameInstance()->GetSubsystem<UNXTGameplay>();if(!Gameplay->BeginTransaction(Profile.DisplayName)){ClientNotice(TEXT("An action is already being committed. Please retry."));return;}
 FString Message;bool FieldHandled=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->Interact(Profile,Battle,ObjectId,Message);if(!FieldHandled&&Message.IsEmpty())Message=Gameplay->Interact(Profile,Battle,ObjectId);
 if(!Battle.bActive&&(Profile.MapId!=Before.MapId||Profile.Tile!=Before.Tile))Gameplay->MarkTravelCooldown(Profile);
 FString Error;const bool Committed=StoreProfile(true,Error);if(!Committed){Gameplay->RollbackTransaction(Profile.DisplayName);Profile=Before;Battle=BattleBefore;Message=Error;}else Gameplay->CommitTransaction(Profile.DisplayName);if(Battle.bActive)BattleDeadline=Now+FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f);ApplyPosition();SendView(Message);if(!Battle.bActive)ClientDialogue(Message,TEXT(""));if(Committed)PublishMovement(Before,true);
}

namespace
{
 FNXTCreature CompactCreature(FNXTCreature C){C.EvolutionHistory.Empty();C.PendingTradeEvolutions.SetNum(FMath::Min(16,C.PendingTradeEvolutions.Num()));C.DeferredEvolutions.SetNum(FMath::Min(16,C.DeferredEvolutions.Num()));C.PendingMoves.SetNum(FMath::Min(128,C.PendingMoves.Num()));C.PendingMoveSources.SetNum(FMath::Min(1,C.PendingMoveSources.Num()));C.PendingMoveLevels.SetNum(FMath::Min(1,C.PendingMoveLevels.Num()));return C;}
}
void ANXTPlayerController::SendView(const FString& Message){SendProfileView(Profile,Battle,Message);SendFieldState();SendStorageSlice();SendJournalState();}
void ANXTPlayerController::SendProfileView(const FNXTProfile& Source,const FNXTBattleView& ViewBattle,const FString& Message)
{
 FNXTClientProfile View;View.StepSeconds=FMath::Clamp(GetDefault<UNXTSettings>()->StepSeconds,.08f,1.f);View.WorldTileSize=FMath::Clamp(GetDefault<UNXTSettings>()->TileSize,16.f,200.f);ServerViewRevision=ServerViewRevision==MAX_int32?1:ServerViewRevision+1;View.Revision=ServerViewRevision;View.DisplayName=Source.DisplayName;View.Appearance=Source.Appearance;View.MapId=Source.MapId;View.Tile=Source.Tile;View.Region=Source.Region;View.Money=Source.Money;View.CompetitiveRating=Source.CompetitiveRating;View.CompetitiveWins=Source.CompetitiveWins;View.CompetitiveLosses=Source.CompetitiveLosses;View.bSurf=Source.bSurf;View.bBicycle=Source.bBicycle;View.Party=Source.Party;View.Badges=Source.Badges;
 for(auto& C:View.Party)C=CompactCreature(C);
 for(const auto& Pair:Source.Bag){FNXTBagEntry Entry;Entry.Item=Pair.Key;Entry.Quantity=Pair.Value;View.Bag.Add(Entry);}
 FNXTBattleView Copy=ViewBattle;Copy.Opponent=CompactCreature(Copy.Opponent);Copy.ActiveCreature=CompactCreature(Copy.ActiveCreature);for(auto& C:Copy.Party)C=CompactCreature(C);ClientView(View,Copy,Message.Left(4096),bJoined);
}
void ANXTPlayerController::SendFieldState()
{
 const auto Current=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->BuildClientStateObject(Profile,RequestedReserveSearch,RequestedReservePage,RequestedReserveSort);if(!Current)return;
 const bool Full=!LastSentFieldObject.IsValid()||FieldRevision==MAX_int32;
 const auto Patch=NXTFieldDelta::Build(LastSentFieldObject,Current.ToSharedRef(),Full);
 if(!Full&&Patch->Values.IsEmpty())return;
 FString Payload;FJsonSerializer::Serialize(Patch,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Payload));
 if(Payload.Len()>65536){ClientNotice(TEXT("Field view exceeded its safety limit."));return;}
 const int32 Base=Full?0:FieldRevision;FieldRevision=FieldRevision==MAX_int32?1:FieldRevision+1;
 LastSentFieldObject=Current;
 const int32 Count=FMath::Max(1,FMath::DivideAndRoundUp(Payload.Len(),2048));
 for(int32 I=0;I<Count;++I)ClientFieldChunk(FieldRevision,Base,I,Count,Full,Payload.Mid(I*2048,2048));
}
void ANXTPlayerController::ClientView_Implementation(const FNXTClientProfile& View,const FNXTBattleView& InBattle,const FString& Message,bool Joined)
{
 ClientStepSeconds=FMath::Clamp(View.StepSeconds,.08f,1.f);
 GetGameInstance()->GetSubsystem<UNXTWorldData>()->ApplyHostTileSize(View.WorldTileSize);
 GetGameInstance()->GetSubsystem<UNXTWorldData>()->ApplyHostStepSeconds(View.StepSeconds);
 ClientViewRevision=View.Revision;ClientProfile=FNXTProfile();StoragePage.Empty();StoragePageIndices.Empty();++StorageViewGeneration;ClientProfile.DisplayName=View.DisplayName;ClientProfile.Appearance=View.Appearance;ClientProfile.MapId=View.MapId;ClientProfile.Tile=View.Tile;ClientProfile.Region=View.Region;ClientProfile.Money=View.Money;ClientProfile.CompetitiveRating=View.CompetitiveRating;ClientProfile.CompetitiveWins=View.CompetitiveWins;ClientProfile.CompetitiveLosses=View.CompetitiveLosses;ClientProfile.bSurf=View.bSurf;ClientProfile.bBicycle=View.bBicycle;ClientProfile.Party=View.Party;ClientProfile.Badges=View.Badges;for(const auto& Entry:View.Bag)ClientProfile.Bag.Add(Entry.Item,Entry.Quantity);
 auto* Audio=GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>();if(Joined)Audio->SetSurf(View.bSurf,View.MapId);
 Audio->PlayBattleView(InBattle,View.MapId);
 const bool EnteredWorld=Joined&&!bClientJoined;
 ClientBattle=InBattle;bClientJoined=Joined;Status=Message;
 if(EnteredWorld){bFocusWorldAfterJoin=true;WorldPresentationDeadline=FPlatformTime::Seconds()+10.;LastPresentationError.Empty();}
 if(Screen)Screen->Refresh();
 UpdateLocalWorldView();
}
void ANXTPlayerController::ClientNotice_Implementation(const FString& Message){Status=Message;if(Screen)Screen->Refresh();}

void ANXTPlayerController::ServerRequestRivals_Implementation()
{
 const double Now=FPlatformTime::Seconds();if(!bAuthenticated||!bJoined||Now<NextAction)return;NextAction=Now+.3;
 if(auto* Rivals=GetWorld()->GetSubsystem<UNXTRivalSubsystem>())ClientRivalList(Rivals->SnapshotNearby(Profile.MapId,Profile.Tile));
}
void ANXTPlayerController::ClientRivalList_Implementation(const TArray<FNXTRivalView>& Rivals){NearbyRivals=Rivals;if(Screen)Screen->Refresh();}

void ANXTPlayerController::ClientFieldChunk_Implementation(int32 Revision,int32 BaseRevision,int32 Index,int32 Count,bool bFull,const FString& Payload)
{
 if(Revision<1||Count<1||Count>32||Index<0||Index>=Count||Payload.Len()>2048)return;
 if(Index==0)
 {
  if(!bFull&&(!ReceivedFieldObject||BaseRevision!=AppliedFieldRevision)){ServerRequestFieldResync();return;}
  IncomingFieldRevision=Revision;IncomingFieldBase=BaseRevision;bIncomingFieldFull=bFull;IncomingFieldCount=Count;IncomingFieldNext=0;FieldAssembly.Empty();
 }
 if(Revision!=IncomingFieldRevision||BaseRevision!=IncomingFieldBase||bFull!=bIncomingFieldFull||Count!=IncomingFieldCount||Index!=IncomingFieldNext)return;
 FieldAssembly+=Payload;++IncomingFieldNext;if(IncomingFieldNext!=Count)return;
 TSharedPtr<FJsonObject> Patch;
 if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FieldAssembly),Patch)||!Patch){ServerRequestFieldResync();return;}
 const auto Merged=NXTFieldDelta::Merge(ReceivedFieldObject,Patch.ToSharedRef(),bFull);
 FString Complete;FJsonSerializer::Serialize(Merged,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Complete));
 if(Complete.Len()>65536){ServerRequestFieldResync();return;}
 FieldState=MoveTemp(Complete);ReceivedFieldObject=Merged;AppliedFieldRevision=Revision;
 GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->ApplyClientState(FieldState);if(Screen)Screen->Refresh();
}
void ANXTPlayerController::ServerRequestFieldResync_Implementation()
{
 const double Now=FPlatformTime::Seconds();if(!HasLiveAccount()||Now<NextFieldResync)return;
 NextFieldResync=Now+1.;LastSentFieldObject.Reset();SendFieldState();
}
void ANXTPlayerController::ApplyCommittedProfile(const FNXTProfile& NewProfile)
{
 if(!HasAuthority())return;
 Profile=NewProfile;ApplyPosition();
 // Administration may update account metadata while a cloned duel is active.
 // Its adventure snapshot must not replace the separate live duel view.
 if(ServerDuelId.IsEmpty())SendView(TEXT("Account updated."));
}
void ANXTPlayerController::SetDuelView(const FNXTProfile& DuelProfile,const FNXTBattleView& DuelBattle){if(HasAuthority()){ServerDuelId=DuelBattle.BattleId;ServerDuelTurn=DuelBattle.Turn;SendProfileView(DuelProfile,DuelBattle,TEXT("Trainer duel"));}}
void ANXTPlayerController::RestoreAfterDuel(const FString& Result)
{
 if(!HasAuthority())return;
 ServerDuelId.Empty();ServerDuelTurn=0;
 // The terminal duel view has already been sent. A completed adventure battle
 // may still be cached here from before the duel; never restore its old ID or
 // audio events over the duel result and its remaining sounds.
 Battle=FNXTBattleView();
 SendView(Result==TEXT("won")?TEXT("You won the duel! Your adventure party is unchanged."):Result==TEXT("lost")?TEXT("You lost the duel. Your adventure party is unchanged."):TEXT("Duel closed. Your adventure party is unchanged."));
}
void ANXTPlayerController::ServerStoragePage_Implementation(int32 Page)
{
 if(!HasLiveAccount()||Page<0||Page>42)return;const double Now=FPlatformTime::Seconds();if(Now<NextCollectionQuery)return;NextCollectionQuery=Now+.2;
 RequestedStoragePage=Page;SendStorageSlice();
}
void ANXTPlayerController::ServerStorageQuery_Implementation(int32 Page,const FString& Search,const FString& Variety)
{
 if(!HasLiveAccount()||Page<0||Page>42||Search.Len()>80||Variety.Len()>16)return;
 const FString Filter=Variety.ToLower();
 if(Filter!=TEXT("all")&&Filter!=TEXT("normal")&&Filter!=TEXT("ancient")&&Filter!=TEXT("metallic")&&Filter!=TEXT("shiny")&&Filter!=TEXT("mystic")&&Filter!=TEXT("shadow"))return;
 for(TCHAR C:Search)if(C<32||C==127)return;
 const double Now=FPlatformTime::Seconds();if(Now<NextCollectionQuery)return;NextCollectionQuery=Now+.2;
 RequestedStorageSearch=Search.TrimStartAndEnd();RequestedStorageVariety=Filter;RequestedStoragePage=Page;SendStorageSlice();
}
void ANXTPlayerController::ServerReserveQuery_Implementation(int32 Page,const FString& Search,int32 Sort)
{
 if(!HasLiveAccount()||Page<0||Page>31||Search.Len()>80||Sort<0||Sort>2)return;
 for(TCHAR C:Search)if(C<32||C==127)return;
 const double Now=FPlatformTime::Seconds();if(Now<NextReserveQuery)return;NextReserveQuery=Now+.2;
 RequestedReservePage=Page;RequestedReserveSort=Sort;RequestedReserveSearch=Search.TrimStartAndEnd();SendFieldState();
}
void ANXTPlayerController::ClientStoragePage_Implementation(int32 Page,int32 Total,const TArray<FNXTCreature>& Creatures,const TArray<int32>& Indices)
{
 if(Creatures.Num()>24||Creatures.Num()!=Indices.Num()||Total<0||Total>1000||Page<0||Page>42)return;
 TSet<int32> Seen;for(int32 Index:Indices){if(Index<0||Index>=1000||Seen.Contains(Index))return;Seen.Add(Index);}
 StoragePage=Creatures;StoragePageIndices=Indices;++StorageViewGeneration;StoragePageNumber=Page;StorageTotal=Total;if(Screen)Screen->Refresh();
}
void ANXTPlayerController::ServerSocial_Implementation(const FString& Action,const FString& Arg,const FString& Extra,int32 Revision)
{
 if(IsExtensionMutationBlocked())return;
 if(!HasLiveAccount()||Action.Len()>24||Arg.Len()>256||Extra.Len()>256)return;auto* Social=GetWorld()->GetSubsystem<UNXTSocialSubsystem>();
 if(Action==TEXT("chat")){Social->SendChat(this,Extra,Arg);return;}
 const double Now=FPlatformTime::Seconds();if(Now<NextAction)return;NextAction=Now+.2;
 if(Action==TEXT("roster"))Social->RequestRoster(this);else if(Action==TEXT("invite"))Social->Invite(this,Extra,Arg);else if(Action==TEXT("accept")||Action==TEXT("decline"))Social->Reply(this,Arg,Action==TEXT("accept"));
 else if(Action.StartsWith(TEXT("trade_"))){TArray<FString> Parts;Extra.ParseIntoArray(Parts,TEXT("|"),false);if(Parts.Num()!=2)return;Social->TradeAction(this,Parts[0],Revision,Action.Mid(6),Arg,Parts[1]);}
}
void ANXTPlayerController::ClientSocialState_Implementation(const FString& Payload)
{
 if(Payload.Len()>32768)return;TSharedPtr<FJsonObject> O;if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Payload),O)||!O)return;FString Type;if(!O->TryGetStringField(TEXT("type"),Type))return;
 if(Type==TEXT("chat")){FString Sender;O->TryGetStringField(TEXT("name"),Sender);if(Sender!=ClientProfile.DisplayName&&(!Screen||!Screen->IsChatMuted(Sender)))GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>()->PlayCue(TEXT("ui_chat"),ClientProfile.MapId);ChatMessages.Add(Payload);if(ChatMessages.Num()>60)ChatMessages.RemoveAt(0,ChatMessages.Num()-60);}
 else if(Type==TEXT("roster"))RosterState=Payload;else if(Type==TEXT("invite")){InviteState=Payload;GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>()->PlayCue(TEXT("ui_invite"),ClientProfile.MapId);}else if(Type==TEXT("invite_closed"))InviteState.Empty();else if(Type==TEXT("trade"))TradeState=Payload;else if(Type==TEXT("trade_closed")){TradeState.Empty();O->TryGetStringField(TEXT("message"),Status);}
 if(Screen)Screen->Refresh();
}

void ANXTPlayerController::ClientDialogue_Implementation(const FString& Message,const FString& Trainer){GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>()->PlayCue(TEXT("ui_dialog"),ClientProfile.MapId);Dialogue=Message.Left(4096);TrainerPreview=Trainer.Left(16384);if(Screen)Screen->Refresh();}

void ANXTPlayerController::ServerRankedPage_Implementation(int32 Page){ServerRankingQuery_Implementation(Page,false);}
void ANXTPlayerController::ServerRankingQuery_Implementation(int32 Page,bool Personal)
{
 if(IsExtensionMutationBlocked())return;
 if(!HasLiveAccount()||Page<0||Page>4200)return;const double Now=FPlatformTime::Seconds();if(Now<NextRankingQuery)return;NextRankingQuery=Now+.3;PendingRankingPage=-1;
 auto* Rankings=GetGameInstance()->GetSubsystem<UNXTRankingSubsystem>();if(!Rankings)return;
 FNXTProfile Candidate=Profile;FString Error;
 if(UNXTRankingSubsystem::EnsureCompetitiveProfile(Candidate,FDateTime::UtcNow().ToUnixTimestamp()))
 {
  if(!GetGameInstance()->GetSubsystem<UNXTAccountStore>()->UpdateProfile(SessionId,Candidate,Error)){ClientNotice(Error);return;}
  Profile=MoveTemp(Candidate);if(ServerDuelId.IsEmpty())SendView(TEXT("Competitive profile registered."));
 }
 FNXTRankingPage Result;
 if(Rankings->BuildPage(Profile,Page,Personal,Result,Error))ClientRankingPage(Result);
 else if(Rankings->IsRebuilding())
 {
  PendingRankingPage=Page;bPendingPersonalRanking=Personal;NextRankingRetry=Now+.5;RankingRetryDeadline=Now+600.;
  ClientNotice(TEXT("Loading offline rankings. This page will refresh when the host index is ready."));
 }
 else ClientNotice(Error);
}
void ANXTPlayerController::ClientRankingPage_Implementation(const FNXTRankingPage& Page)
{
 if(Page.Page<0||Page.Page>4200||Page.Total<0||Page.Total>105000||Page.Entries.Num()>25||Page.Rivalries.Num()>25||Page.RivalPopulation<0||Page.RivalPopulation>5000)return;
 for(const auto& Entry:Page.Entries)if(Entry.Name.Len()>32||Entry.StableId.Len()>80||Entry.Tier.Len()>32)return;
 for(const auto& Row:Page.Rivalries)if(Row.Trainer.Name.Len()>32||Row.Trainer.StableId.Len()>80||Row.Trainer.Tier.Len()>32||Row.Trainer.RivalId<1||Row.Trainer.RivalId>5000)return;
 RankingPage=Page;RankedPage=Page.Page;RankedTotal=Page.Total;if(Screen)Screen->Refresh();
}
void ANXTPlayerController::ClientRankedPage_Implementation(int32 Page,int32 Total,const TArray<FNXTRivalView>& Rivals)
{
 if(Page<0||Page>=200||Total<0||Total>5000||Rivals.Num()>25)return;RankedPage=Page;RankedTotal=Total;RankedRivals=Rivals;if(Screen)Screen->Refresh();
}

void ANXTPlayerController::SendStorageSlice()
{
 if(!HasAuthority()||RequestedStoragePage<0)return;
 auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();
 const TSharedPtr<FJsonObject>* Catalog=nullptr;if(Data&&Data->Root)Data->Root->TryGetObjectField(TEXT("species"),Catalog);
 auto NameFor=[Catalog](const FNXTCreature& C){FString Name=C.Species;const TSharedPtr<FJsonObject>* Definition=nullptr;if(Catalog&&(*Catalog)->TryGetObjectField(C.Species,Definition))(*Definition)->TryGetStringField(TEXT("name"),Name);return Name;};
 const auto Result=NXTCollectionQuery::Select(Profile.Storage,RequestedStorageSearch,RequestedStorageVariety,RequestedStoragePage,NameFor);
 RequestedStoragePage=Result.Number;TArray<FNXTCreature> Slice;for(int32 Index:Result.Indices)Slice.Add(CompactCreature(Profile.Storage[Index]));
 ClientStoragePage(Result.Number,Result.Total,Slice,Result.Indices);
}
