#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NXTTypes.h"
#include "Dom/JsonObject.h"
#include "NXTFieldGameplay.generated.h"

/** Host-owned field progress. Methods operate only on the detached profile
 * supplied by the authenticated controller; its transaction commits the result.
 * Shared map data is immutable. Client state is a bounded current-map view. */
UCLASS()
class POKEMONNXTRUNTIME_API UNXTFieldGameplay : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 bool CanMove(const FNXTProfile& Profile,FIntPoint From,FIntPoint To,bool bIgnoreElevation=false) const;
 bool ResolveTransition(FNXTProfile& Profile,int32 DX,int32 DY,FString& Error,bool* bPortalTransition=nullptr);
 bool HandleAction(FNXTProfile& Profile,FNXTBattleView& Battle,const FString& Action,const FString& Arg,FString& Message);
 bool Interact(FNXTProfile& Profile,FNXTBattleView& Battle,int32 ObjectId,FString& Message);
 // Select a contextual field action using the authoritative tile/facing only;
 // the controller executes it through the ordinary durable action transaction.
 bool ResolveContextAction(const FNXTProfile& Profile,FString& OutAction) const;
 void OnStep(FNXTProfile& Profile,FNXTBattleView& Battle,FString& Message);
 void OnBattleWon(FNXTProfile& Profile,const FString& EncounterId,bool bCaptured);
 void RefreshProfile(FNXTProfile& Profile) const;
 void RecoverAfterDefeat(FNXTProfile& Profile) const;
 bool ValidateLiveSurf(const FNXTProfile& Profile,FString& Error) const;
 bool AdminRelocate(FNXTProfile& Profile,const FString& MapId,FIntPoint Tile,FString& Error) const;
 bool IsObjectVisible(const FNXTProfile& Profile,const FString& MapId,int32 ObjectId) const;
 TSharedPtr<FJsonObject> BuildClientStateObject(const FNXTProfile& Profile,const FString& ReserveSearch=FString(),int32 RequestedReservePage=-1,int32 ReserveSort=1) const;
 FString BuildClientState(const FNXTProfile& Profile) const;
 // Independent bounded owner query; never enlarge the map/collection delta.
 FString BuildJournalState(const FNXTProfile& Profile) const;
 void ApplyClientState(const FString& Json);
 void ResetClientState();
 TSharedPtr<FJsonObject> GetClientState(const FString& MapId) const;
 int32 GetClientRevision() const { return ClientRevision; }
 void Observe(FNXTProfile& Profile,const FString& Species,bool bCaught,const FString& Variety=TEXT("normal")) const;
 bool IsSafariMap(const FString& MapId) const;
 void FinishSafari(FNXTProfile& Profile) const;
private:
 TSharedPtr<FJsonObject> Rules;
 TSharedPtr<FJsonObject> ClientState;
 int32 ClientRevision=0;
 class UNXTWorldData* Data() const;
 TSharedPtr<FJsonObject> Map(const FString& Id) const;
 TSharedPtr<FJsonObject> Object(const FString& MapId,int32 Id) const;
 TSharedPtr<FJsonObject> Catalog() const;
 FString ItemKey(int32 SourceId) const;
 FIntPoint ObjectPosition(const FNXTProfile&,const FString&,const TSharedPtr<FJsonObject>&) const;
 bool Near(const FNXTProfile&,const FString&,int32,int32 Radius=2) const;
 bool Walkable(const FNXTProfile&,const FString&,FIntPoint,bool bSurf,TOptional<int32> Elevation={},int32 FromBehavior=0) const;
 TArray<TSharedPtr<FJsonValue>> TilePatches(const FNXTProfile&,const FString&) const;
 bool PortalBlocked(const FNXTProfile&,const FString& Source,const FString& Target,FString&) const;
 void AfterTransition(FNXTProfile&,const FString& Previous) const;
 void RecordEscape(FNXTProfile&,const FString& Target) const;
 bool UseEscapeRope(FNXTProfile&,const FString& Item,FString&) const;
 bool Relocate(FNXTProfile&,const FString&,FIntPoint,FString&,bool bClearReturns=true) const;
 bool Collect(FNXTProfile&,const TSharedPtr<FJsonObject>&,FString&) const;
 bool IsCollected(const FNXTProfile&,const TSharedPtr<FJsonObject>&) const;
 bool Gift(FNXTProfile&,const FString&,FString&) const;
 FString GiftReason(const FNXTProfile&,const TSharedPtr<FJsonObject>&) const;
 bool GroupReceived(const FNXTProfile&,const FString&) const;
 bool UseFieldItem(FNXTProfile&,FNXTBattleView&,const TArray<FString>&,FString&);
 bool Claim(FNXTProfile&,const FString&,FString&) const;
 int32 GoalCurrent(const FNXTProfile&,const TSharedPtr<FJsonObject>&) const;
 bool BeginStory(FNXTProfile&,FNXTBattleView&,int32,FString&);
 bool Obstacle(FNXTProfile&,const FString&,int32,FString&);
 bool Surf(FNXTProfile&,FString&);
 bool Fish(FNXTProfile&,FNXTBattleView&,const FString&,FString&);
 bool Service(FNXTProfile&,const TArray<FString>&,FString&);
 bool Hidden(FNXTProfile&,bool bItemfinder,FString&) const;
 TSharedPtr<FJsonObject> HiddenAt(const FNXTProfile&,bool bItemfinder) const;
 bool AddCreature(FNXTProfile&,const FString&,int32,FString&);
 TArray<TSharedPtr<FJsonValue>> Commands(const FNXTProfile&) const;
};
