#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTGameplay.h"
#include "Engine/GameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTGameplayTransactionTests,"PokemonNXT.Gameplay.CommitAndHeldIdentity",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTGameplayTransactionTests::RunTest(const FString& Parameters)
{
 auto* Owner=NewObject<UGameInstance>();auto* Game=NewObject<UNXTGameplay>(Owner);
 const FString Name=TEXT("TrainerA"),Other=TEXT("TrainerB");
 FNXTServerBattle Initial;Initial.Engine.turn=7;Initial.Engine.rng.engine.seed(1234);Initial.Engine.Audio("move",0,{},{{"move",33}});
 NXTNative::Action Queued;Queued.slot=2;Initial.Engine.choices[0]=Queued;Initial.Engine.items[0]["potion"]=3;
 Game->Battles.Add(Name,Initial);Game->EncounterTimes.Add(Name,40.);Game->EncounterTimes.Add(Other,55.);
 TestTrue(TEXT("A host action can checkpoint existing battle state"),Game->BeginTransaction(Name));
 TestFalse(TEXT("A nested transaction cannot overwrite the original checkpoint"),Game->BeginTransaction(Name));
 auto& Changed=Game->Battles.FindChecked(Name);Changed.Engine.turn=8;Changed.Engine.choices={};Changed.Engine.items[0]["potion"]=2;Changed.Engine.rng.real();Changed.Engine.Audio("battle_end");
 Game->EncounterTimes.Add(Name,99.);Game->RollbackTransaction(Name);
 const auto& Restored=Game->Battles.FindChecked(Name).Engine;
 TestEqual(TEXT("Failed commit restores the turn"),Restored.turn,7);
 TestTrue(TEXT("Failed commit restores queued choices"),Restored.choices[0]&&Restored.choices[0]->slot==2);
 TestEqual(TEXT("Failed commit restores consumed battle items"),Restored.items[0].at("potion"),3);
 TestTrue(TEXT("Failed commit restores RNG state for a deterministic retry"),Restored.rng.engine==Initial.Engine.rng.engine);
 TestEqual(TEXT("Failed commit restores audio without duplicate cues"),static_cast<int32>(Restored.audioEvents.size()),static_cast<int32>(Initial.Engine.audioEvents.size()));
 TestEqual(TEXT("Failed commit restores encounter cooldown"),Game->EncounterTimes.FindRef(Name),40.);
 TestEqual(TEXT("Rollback is scoped to one authenticated account"),Game->EncounterTimes.FindRef(Other),55.);
 Game->BeginTransaction(Name);Game->Battles.Remove(Name);Game->EncounterTimes.Add(Name,101.);Game->RollbackTransaction(Name);
 TestTrue(TEXT("A finishing turn is recoverable after failed persistence"),Game->Battles.Contains(Name));
 Game->EndSession(Name);Game->BeginTransaction(Name);Game->Battles.Add(Name,Initial);Game->EncounterTimes.Add(Name,110.);Game->RollbackTransaction(Name);
 TestFalse(TEXT("Rollback removes a newly started battle"),Game->Battles.Contains(Name));
 TestFalse(TEXT("Rollback removes a newly created cooldown"),Game->EncounterTimes.Contains(Name));
 Game->BeginTransaction(Name);Game->Battles.Add(Name,Initial);Game->EncounterTimes.Add(Name,120.);Game->CommitTransaction(Name);Game->RollbackTransaction(Name);
 TestTrue(TEXT("Committed battles survive a redundant rollback"),Game->Battles.Contains(Name));
 TestEqual(TEXT("Committed cooldown survives a redundant rollback"),Game->EncounterTimes.FindRef(Name),120.);
 Game->BeginTransaction(Name);Game->EndSession(Name);Game->RollbackTransaction(Name);
 TestFalse(TEXT("Disconnect discards the checkpoint without resurrecting a battle"),Game->Battles.Contains(Name));

 // Authored trainer teams and legacy saves can store source/id without a key.
 // Resolve that representation before combat and preserve attached mail across
 // a representation-only canonicalization; actual item transfers clear it.
 Game->NativeHeldKeys[{"johto",196}]="focusband";Game->NativeHeldIdentities["focusband"]={"johto",196};
 Game->NativeHeldKeys[{"johto",142}]="sitrusberry";Game->NativeHeldIdentities["sitrusberry"]={"johto",142};
 FNXTCreature C;C.Id=TEXT("creature");C.HeldSource=TEXT("johto");C.HeldItemId=196;C.HeldMail=TEXT("preserved metadata");
 auto Native=Game->ToNative(C);TestTrue(TEXT("Raw trainer held IDs resolve to their catalog rules"),Native.held=="focusband");
 C.HeldItem=TEXT("sitrusberry");Native=Game->ToNative(C);TestTrue(TEXT("Authoritative source/id overrides a mismatched cached key"),Native.held=="focusband");
 Game->FromNative(Native,C);TestEqual(TEXT("Native return canonicalizes held key"),C.HeldItem,FString(TEXT("focusband")));
 TestEqual(TEXT("Canonicalizing the same raw item preserves its mail"),C.HeldMail,FString(TEXT("preserved metadata")));
 Native.held="sitrusberry";Game->FromNative(Native,C);TestTrue(TEXT("An actual item transfer clears previous mail"),C.HeldMail.IsEmpty());
 TestEqual(TEXT("Transferred item uses its own native ID"),C.HeldItemId,142);
 Native.held.clear();Game->FromNative(Native,C);TestTrue(TEXT("Consumed held item clears all identities"),C.HeldItem.IsEmpty()&&C.HeldSource.IsEmpty()&&C.HeldItemId==0);
 NXTNative::Battle Empty;NXTNative::Action Action;FString Error;
 TestFalse(TEXT("Malformed battle side is rejected before roster access"),Game->NativeAction(Empty,2,TEXT("use_item"),TEXT("potion"),Action,Error));
 return true;
}
#endif
