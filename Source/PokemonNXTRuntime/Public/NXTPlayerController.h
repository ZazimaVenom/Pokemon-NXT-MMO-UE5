#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "NXTTypes.h"
#include "NXTAccountStore.h"
#include "NXTRivalSubsystem.h"
#include "NXTRankingTypes.h"
#include "NXTRivalActivityTypes.h"
#include "NXTTrainerInspection.h"
#include "Dom/JsonObject.h"
#include "NXTPlayerController.generated.h"
UCLASS()
class POKEMONNXTRUNTIME_API ANXTPlayerController : public APlayerController
{
 GENERATED_BODY()
public:
 ANXTPlayerController();
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 // Inherited engine console RPCs must never turn a remote player into the
 // local dedicated/listen administrator, including Development Editor games.
 virtual bool ServerExecRPC_Validate(const FString& Msg) override;
 virtual void ServerExecRPC_Implementation(const FString& Msg) override;
 virtual bool ServerToggleAILogging_Validate() override;
 virtual void ServerToggleAILogging_Implementation() override;
 virtual void AddCheats(bool bForce) override;
 virtual void EnableCheats() override;
 void CloseAccount();
 bool PrepareAccountCheckpoint(FString& Error);
 // Local administration only, after a verified host-wide account checkpoint.
 // Releases transient interactions without starting another redundant save.
 void CloseAccountAfterCheckpoint();
 void SendAction(const FString& Action,const FString& Argument=TEXT(""));
 void RequestJoin(const FString& Region,const FString& Starter,const FString& Appearance);
 void InteractNearest();
 void AdjustCameraZoom(int32 Steps);
 void InspectTrainerAtCursor();
 void RequestTrainerInspectionByName(const FString& Name,bool bRival);
 UFUNCTION(Server,Reliable) void ServerInspectTrainer(AActor* Target);
 UFUNCTION(Client,Reliable) void ClientTrainerInspection(const FNXTTrainerInspection& View);
 UFUNCTION(Server,Reliable) void ServerContextInteract(int32 NearbyObjectId);
 UFUNCTION(Server,Reliable) void ServerJournalQuery();
 UFUNCTION(Client,Reliable) void ClientJournalState(const FString& Payload);
 const FString& GetJournalState()const{return JournalState;}
 UFUNCTION(Server,Reliable) void ServerRivalActivityQuery(int32 Page);
 UFUNCTION(Client,Reliable) void ClientRivalActivityPage(const FNXTRivalActivityPage& Page);
 const FNXTRivalActivityPage& GetRivalActivityPage()const{return RivalActivityPage;}
 bool HasLiveAccount()const{return bAuthenticated&&bJoined&&!bClosed;}
 bool IsGameplayBusy()const{return Battle.bActive||bSocialLocked;}
 bool IsGameplayFrozen()const;
 bool IsTradingRestricted()const;
 void DisconnectForAdministration(const FString& Reason);
 UFUNCTION(Client,Reliable) void ClientAdminDisconnect(const FString& Reason);
 const FNXTProfile& GetServerProfile()const{return Profile;}
 const FString& GetAccountSessionId()const{return SessionId;}
 void SetSocialLock(bool Locked){if(HasAuthority())bSocialLocked=Locked;}
 void ApplyCommittedProfile(const FNXTProfile& NewProfile);
 void SetDuelView(const FNXTProfile& DuelProfile,const FNXTBattleView& DuelBattle);
 void RestoreAfterDuel(const FString& Result=FString());
 UFUNCTION(Server,Reliable) void ServerSocial(const FString& Action,const FString& Arg,const FString& Extra,int32 Revision);
 UFUNCTION(Client,Reliable) void ClientSocialState(const FString& Payload);
 UFUNCTION(Server,Reliable) void ServerStoragePage(int32 Page);
 UFUNCTION(Server,Reliable) void ServerStorageQuery(int32 Page,const FString& Search,const FString& Variety);
 UFUNCTION(Server,Reliable) void ServerReserveQuery(int32 Page,const FString& Search,int32 Sort);
 UFUNCTION(Client,Reliable) void ClientStoragePage(int32 Page,int32 Total,const TArray<FNXTCreature>& Creatures,const TArray<int32>& Indices);
 UFUNCTION(Client,Reliable) void ClientFieldChunk(int32 Revision,int32 BaseRevision,int32 Index,int32 Count,bool bFull,const FString& Payload);
 UFUNCTION(Server,Reliable) void ServerRequestFieldResync();
 const TArray<FNXTCreature>& GetStoragePage()const{return StoragePage;}
 const TArray<int32>& GetStoragePageIndices()const{return StoragePageIndices;}
 uint64 GetStorageViewGeneration()const{return StorageViewGeneration;}
 int32 GetStoragePageNumber()const{return StoragePageNumber;}
 int32 GetStorageTotal()const{return StorageTotal;}
 const TArray<FString>& GetChatMessages()const{return ChatMessages;}
 const FString& GetTradeState()const{return TradeState;}
 const FString& GetInviteState()const{return InviteState;}
 const FString& GetRosterState()const{return RosterState;}
 const FString& GetFieldState()const{return FieldState;}
 const FString& GetDialogue()const{return Dialogue;}
 const FString& GetTrainerPreview()const{return TrainerPreview;}
 void DismissDialogue(){Dialogue.Empty();TrainerPreview.Empty();}
 UFUNCTION(Client,Reliable) void ClientDialogue(const FString& Message,const FString& Trainer);

 UFUNCTION(Server,Reliable) void ServerRequestRivals();
 UFUNCTION(Server,Reliable) void ServerRankedPage(int32 Page);
 UFUNCTION(Server,Reliable) void ServerRankingQuery(int32 Page,bool bPersonal);
 UFUNCTION(Client,Reliable) void ClientRankingPage(const FNXTRankingPage& Page);
 const FNXTRankingPage& GetRankingPage()const{return RankingPage;}
 UFUNCTION(Client,Reliable) void ClientRankedPage(int32 Page,int32 Total,const TArray<FNXTRivalView>& Rivals);
 const TArray<FNXTRivalView>& GetRankedRivals()const{return RankedRivals;}
 int32 GetRankedPage()const{return RankedPage;}
 int32 GetRankedTotal()const{return RankedTotal;}
 UFUNCTION(Client,Reliable) void ClientRivalList(const TArray<FNXTRivalView>& Rivals);
 const TArray<FNXTRivalView>& GetRivals()const{return NearbyRivals;}
 bool IsAuthenticated()const{return bClientAuthenticated;}
 bool IsJoined()const{return bClientJoined;}
 const FNXTProfile& GetView()const{return ClientProfile;}
 int32 GetClientViewRevision()const{return ClientViewRevision;}
 const FNXTBattleView& GetBattle()const{return ClientBattle;}
 const FString& GetStatus()const{return Status;}
 UFUNCTION(Server,Reliable) void ServerBeginAuth(const FString& User,bool bRegister,int32 Protocol,const FString& ContentFingerprint);
 UFUNCTION(Client,Reliable) void ClientChallenge(const FNXTAuthChallenge& Challenge,int32 Protocol,const FString& ContentFingerprint);
 UFUNCTION(Server,Reliable) void ServerAuthResponse(const FString& Response);
 UFUNCTION(Client,Reliable) void ClientAuthResult(bool Success,const FString& Message);
 UFUNCTION(Server,Reliable) void ServerJoinWorld(const FString& Region,const FString& Starter,const FString& Appearance);
 UFUNCTION(Server,Unreliable) void ServerStep(int32 DX,int32 DY);
 UFUNCTION(Server,Reliable) void ServerAction(const FString& Action,const FString& Argument,int32 ExpectedRevision,const FString& ExpectedBattleId,int32 ExpectedTurn);
 UFUNCTION(Server,Reliable) void ServerInteract(int32 ObjectId);
 UFUNCTION(Client,Reliable) void ClientView(const FNXTClientProfile& View,const FNXTBattleView& InBattle,const FString& Message,bool Joined);
 UFUNCTION(Client,Reliable) void ClientNotice(const FString& Message);
private:
 UPROPERTY() TObjectPtr<class UNXTMainWidget> Screen;
 TArray<FNXTRivalView> NearbyRivals;
 TArray<FNXTRivalView> RankedRivals;
 FNXTRankingPage RankingPage;
 FNXTRivalActivityPage RivalActivityPage;
 FString JournalState,LastSentJournalState;
 bool bJournalRequested=false;
 double NextJournalQuery=0,NextActivityQuery=0,NextInspectionQuery=0;
 int32 RankedPage=0,RankedTotal=0;
 int32 PendingRankingPage=-1;
 bool bPendingPersonalRanking=false;
 double NextRankingQuery=0,NextRankingRetry=0,RankingRetryDeadline=0;
 TArray<FNXTCreature> StoragePage;
 TArray<int32> StoragePageIndices;
 uint64 StorageViewGeneration=0;
 FString RequestedStorageSearch,RequestedStorageVariety=TEXT("all");
 FString RequestedReserveSearch;
 int32 RequestedReservePage=-1,RequestedReserveSort=1;
 double NextCollectionQuery=0,NextReserveQuery=0;
 int32 StoragePageNumber=0,StorageTotal=0,RequestedStoragePage=-1;
 TArray<FString> ChatMessages;
 FString TradeState,InviteState,RosterState,FieldState,FieldAssembly,Dialogue,TrainerPreview;
 TSharedPtr<FJsonObject> LastSentFieldObject,ReceivedFieldObject;
 int32 FieldRevision=0,IncomingFieldRevision=-1,IncomingFieldNext=0,IncomingFieldCount=0;
 int32 AppliedFieldRevision=0,IncomingFieldBase=0;
 bool bIncomingFieldFull=false;
 double NextFieldResync=0;
 bool bSocialLocked=false;
 int32 ActiveRival=-1;
 int32 ActiveRivalRating=1000;
 int32 ServerViewRevision=0,ClientViewRevision=0;
 float ClientStepSeconds=.18f;
 FString ServerDuelId;
 int32 ServerDuelTurn=0;
 FNXTProfile Profile,ClientProfile;
 FNXTBattleView Battle,ClientBattle;
 FString SessionId,Status;
 uint64 ClientAuthAttemptGeneration=MAX_uint64;
 bool bContentAccepted=false;
 bool bAuthenticated=false,bJoined=false,bClientAuthenticated=false,bClientJoined=false,bClosed=false;
 bool bClosingAccount=false;
 bool bFocusWorldAfterJoin=false;
 double WorldPresentationDeadline=0;
 FString LastPresentationError;
 double NextMove=0,NextInput=0,NextAction=0,NextAuth=0,LoginDeadline=0,BattleDeadline=0,NextModerationCheck=0;
 void SendView(const FString& Message);
 void HandleLocalShortcuts();
 void UpdateLocalWorldView();
 bool IsExtensionMutationBlocked()const;
 void SendJournalState();
 void PublishMovement(const FNXTProfile& Before,bool bDurable);
 void CloseAccountInternal(bool bAlreadyCheckpointed);
 void ProcessAction(const FString& Action,const FString& Argument,bool bTimeout=false);
 bool StoreProfile(bool bDurable,FString& Error);
 void ApplyPosition();
 void SendFieldState();
 void SendStorageSlice();
 void SendProfileView(const FNXTProfile& Source,const FNXTBattleView& View,const FString& Message);
};
