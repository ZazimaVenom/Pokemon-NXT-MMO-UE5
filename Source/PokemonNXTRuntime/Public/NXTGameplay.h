#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NXTTypes.h"
#include "NXTNativeBattle.h"
#include "NXTGameplay.generated.h"

struct FNXTServerBattle
{
 NXTNative::Battle Engine;
 FString EncounterId;
 FString TrainerId;
 FString Badge;
 int32 Reward = 0;
 bool bAutonomous=false;
 bool bSeekerRematch=false;
};

struct FNXTGameplayCheckpoint
{
 std::optional<FNXTServerBattle> Battle;
 std::optional<double> EncounterTime;
};

struct FNXTDuelState
{
 NXTNative::Battle Engine;
 FNXTProfile Profiles[2];
};

/** Authoritative native gameplay. Call only for profiles loaded by the host.
 * Account persistence/rollback and RPC authentication belong to the caller. */
UCLASS()
class POKEMONNXTRUNTIME_API UNXTGameplay : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 int32 GetActiveBattleCount() const { return Battles.Num(); }
 int32 GetActiveDuelCount() const { return Duels.Num(); }
 FNXTCreature CreateCreature(const FString& Species, int32 Level, const FString& Variety = TEXT("normal"), const FString& Owner = TEXT("Wild"));
 void NewProfile(FNXTProfile& Profile, const FString& Region, const FString& Starter);
 bool HandleAction(FNXTProfile& Profile, FNXTBattleView& Battle, const FString& Action, const FString& Arg, FString& Message);
 void OnStep(FNXTProfile& Profile, FNXTBattleView& Battle, bool bSurf = false, bool bForceEncounter = false, bool bManualEncounter = false);
 void MarkTravelCooldown(const FNXTProfile& Profile);
 FString Interact(FNXTProfile& Profile, FNXTBattleView& Battle, int32 ObjectId);
 bool TrySurf(FNXTProfile& Profile, bool& bSurf, FString& Error);
 void HealParty(FNXTProfile& Profile);
 // Host administration mutates detached candidates; the caller must durably
 // commit them through AccountStore before publishing to a player.
 void AdminRecalculateCreature(FNXTCreature& Creature,bool bPreserveHP=true);
 bool AdminSetExperience(FNXTCreature& Creature,int32 Experience,FString& Error);
 void EndSession(const FString& DisplayName);
 bool BeginTransaction(const FString& DisplayName);
 void CommitTransaction(const FString& DisplayName);
 void RollbackTransaction(const FString& DisplayName);
 bool StartRivalBattle(FNXTProfile& Profile, FNXTBattleView& Battle, const TArray<FNXTCreature>& Team, const FString& RivalId);
 FString CreatureLabel(const FNXTCreature& Creature) const;
 bool IsMoveSupported(int32 MoveId) const;
 bool HandleBattleAction(FNXTProfile& Profile, FNXTBattleView& Battle, const FString& Action, const FString& Arg, FString& Message, bool& bHandled);
 bool HandleBattleTimeout(FNXTProfile& Profile, FNXTBattleView& Battle, FString& Message);
 bool ApplyBattleItem(FNXTProfile& Profile, FNXTBattleView& Battle, const FString& ItemKey, int32 PartyIndex, int32 MoveSlot, FString& Message);
 bool BeginEncounter(FNXTProfile& Profile, FNXTBattleView& Battle, const FString& SpeciesId, int32 Level, const FString& EncounterId, bool bSafari=false);
 bool BeginAutonomousWild(FNXTProfile& Profile, FNXTBattleView& Battle);
 bool ChooseAutonomousAction(FNXTProfile& Profile, FNXTBattleView& Battle, bool bMayCapture, double CapturePersonality, FString& Message);
 bool CreateDuel(const FNXTProfile& A, const FNXTProfile& B, const FString& Key, FString& Error);
 bool SubmitDuelAction(const FString& Key, int32 Side, const FString& Action, const FString& Arg, FNXTProfile& OutA, FNXTProfile& OutB, FNXTBattleView& ViewA, FNXTBattleView& ViewB, bool& bResolved, FString& Error);
 bool TimeoutDuel(const FString& Key, FNXTProfile& OutA, FNXTProfile& OutB, FNXTBattleView& ViewA, FNXTBattleView& ViewB, bool& bResolved, FString& Error);
 void CancelDuel(const FString& Key);
 bool IsWaterTile(const FNXTProfile& Profile) const;
 int32 CreatureStatValue(const FNXTCreature& Creature, int32 Index) const;
 void AwardAutonomousExperience(FNXTCreature& Creature, int32 Amount);
 int32 PPMax(const FNXTCreature& Creature, int32 Slot) const;
 TSharedPtr<class FJsonObject> HeldRule(const FNXTCreature& Creature) const;
 void AwardBattleExperience(FNXTProfile& Profile, const FString& EnemySpecies, int32 EnemyLevel, bool bTrainer, const TArray<FString>& Participants, TArray<FString>& Messages, NXTNative::Battle* AudioBattle = nullptr);
 int32 AwardExperience(FNXTCreature& Creature, const FString& EnemySpecies, int32 Amount);
 void MarkTraded(FNXTCreature& Creature);
 bool HandleItemAction(FNXTProfile& Profile, FNXTBattleView& Battle, const FString& Action, const FString& Arg, FString& Message, bool& bHandled);
private:
 friend class FNXTGameplayTransactionTests;
 NXTNative::Database NativeDatabase;
 std::map<std::pair<std::string,int>,std::string> NativeHeldKeys;
 std::map<std::string,std::pair<std::string,int>> NativeHeldIdentities;
 TArray<FString> NativeItemOrder;
 bool bNativeDataReady=false;
 TMap<FString,FNXTDuelState> Duels;
 TMap<FString,double> EncounterTimes;
 TMap<FString,FNXTServerBattle> Battles;
 TMap<FString,FNXTGameplayCheckpoint> Checkpoints;
 bool EnsureNativeData();
 std::pair<std::string,int> HeldIdentity(const FNXTCreature& Creature) const;
 NXTNative::Creature ToNative(const FNXTCreature& Creature);
 void FromNative(const NXTNative::Creature& Native, FNXTCreature& Creature) const;
 void NativeView(const NXTNative::Battle& Engine, int32 Side, FNXTBattleView& View) const;
 bool NativeAction(NXTNative::Battle& Engine, int32 Side, const FString& Action, const FString& Arg, NXTNative::Action& Out, FString& Error) const;
 void SyncNative(FNXTProfile& Profile, FNXTBattleView& Battle, FNXTServerBattle& State);
 bool IsAuthority() const;
 class UNXTWorldData* Data() const;
 TSharedPtr<class FJsonObject> Species(const FString& Id) const;
 TSharedPtr<class FJsonObject> Move(int32 Id) const;
 int32 CreatureStat(const FNXTCreature& Creature, int32 Index) const;
 void Recalculate(FNXTCreature& Creature, bool bPreserveHP = true);
 void AddExperience(FNXTCreature& Creature, int32 Amount);
 void QueueLearnedMoves(FNXTCreature& Creature, int32 OldLevel, int32 NewLevel, const FString& Source);
 void ChangeFriendship(FNXTCreature& Creature, int32 Amount);
 void PositiveFriendship(FNXTCreature& Creature);
 FString RollVariety(const FString& SpeciesId) const;
 bool StartBattle(FNXTProfile& Profile, FNXTBattleView& Battle, TArray<FNXTCreature> Team, const FString& TrainerId = FString(), const FString& Badge = FString(), int32 Reward = 0);
 bool ResolveTurn(FNXTProfile& Profile, FNXTBattleView& Battle, int32 PlayerMove, bool bPlayerSpentTurn = false);
 bool CheckBattleEnd(FNXTProfile& Profile, FNXTBattleView& Battle);
 void BattleMessage(FNXTBattleView& Battle, const FString& Text);
 bool NearService(const FNXTProfile& Profile, bool bPC) const;
 bool UseItem(FNXTProfile& Profile, FNXTBattleView& Battle, const TArray<FString>& Args, FString& Message);
 bool Shop(FNXTProfile& Profile, const TArray<FString>& Args, bool bBuy, FString& Message);
 bool Evolve(FNXTProfile& Profile, const TArray<FString>& Args, FString& Message);
};
