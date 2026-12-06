#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTJournal.h"
#include "NXTDialogue.h"
#include "NXTFieldGameplay.h"
#include "NXTWorldData.h"
#include "Engine/GameInstance.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTJournalDialogueTests,"PokemonNXT.Interface.JournalAndDialogue",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FNXTJournalDialogueTests::RunTest(const FString&)
{
 auto Content=UNXTWorldData::LoadData(TEXT("world.json"));if(!TestTrue(TEXT("Bundled content loaded"),Content.IsValid()))return false;
 FNXTProfile Profile;Profile.DisplayName=TEXT("Owner");Profile.MapId=TEXT("kanto_3_0");
 auto DetachedInstance=NewObject<UGameInstance>();auto DetachedField=NewObject<UNXTFieldGameplay>(DetachedInstance);FString ContextAction=TEXT("untrusted");
 TestFalse(TEXT("Context selector cannot run without an authoritative world"),DetachedField->ResolveContextAction(Profile,ContextAction));
 TestTrue(TEXT("Rejected context clears a stale action"),ContextAction.IsEmpty());
 TestTrue(TEXT("Journal cannot publish without an authoritative world"),DetachedField->BuildJournalState(Profile).IsEmpty());
 auto Decode=[&](const FString& Text){TSharedPtr<FJsonObject> Result;TestTrue(TEXT("Journal decodes"),!Text.IsEmpty()&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Result));return Result;};
 auto Initial=Decode(NXTJournal::Build(Content,Profile,false));if(!Initial)return false;
 TestEqual(TEXT("Both regional badge panels exist"),Initial->GetArrayField(TEXT("regions")).Num(),2);
 TestEqual(TEXT("Every goal exists before progress"),Initial->GetArrayField(TEXT("goals")).Num(),11);
 TestEqual(TEXT("Every source story event exists"),Initial->GetArrayField(TEXT("story")).Num(),3);
 TestEqual(TEXT("Kanto next Gym is Brock"),Initial->GetArrayField(TEXT("regions"))[0]->AsObject()->GetObjectField(TEXT("nextGym"))->GetStringField(TEXT("leader")),FString(TEXT("Brock")));
 auto Species=Content->GetObjectField(TEXT("species")),Maps=Content->GetObjectField(TEXT("maps")),Adventure=Content->GetObjectField(TEXT("adventure"));
 for(const auto& Pair:Species->Values){const FString Id(*Pair.Key);Profile.Flags.Add(TEXT("seen:")+Id);Profile.Flags.Add(TEXT("caught:")+Id);}
 for(const auto& Pair:Maps->Values)Profile.Flags.Add(TEXT("visited:")+FString(*Pair.Key));
 for(const auto& Pair:Content->GetObjectField(TEXT("adventureRom"))->GetObjectField(TEXT("trainers"))->Values)Profile.Flags.Add(TEXT("trainer:")+FString(*Pair.Key));
 for(const auto& Pair:Adventure->GetObjectField(TEXT("badgeNames"))->Values)Profile.Badges.Add(FString(*Pair.Key));
 for(const auto& Goal:Adventure->GetArrayField(TEXT("goals")))Profile.Flags.Add(TEXT("claim:")+Goal->AsObject()->GetStringField(TEXT("id")));
 for(const auto& Story:Adventure->GetArrayField(TEXT("storyEvents")))Profile.Flags.Add(TEXT("story:")+Story->AsObject()->GetStringField(TEXT("id")));
 const FString Full=NXTJournal::Build(Content,Profile,true);TestTrue(TEXT("Complete journal stays below its independent RPC budget"),!Full.IsEmpty()&&FTCHARToUTF8(*Full).Length()<=32768);
 auto Complete=Decode(Full);if(!Complete)return false;
 TestEqual(TEXT("All visits counted without copying map IDs"),Complete->GetIntegerField(TEXT("visitedCount")),Maps->Values.Num());
 TestFalse(TEXT("No redundant visited identity array"),Complete->HasField(TEXT("visited")));
 TestTrue(TEXT("Authoritative alpha mode included"),Complete->GetBoolField(TEXT("alphaAtlas")));
 for(const auto& Region:Complete->GetArrayField(TEXT("regions"))){TestEqual(TEXT("All regional badges remain displayed"),Region->AsObject()->GetArrayField(TEXT("badges")).Num(),8);TestTrue(TEXT("Completed region has no next gym"),Region->AsObject()->Values.FindChecked(TEXT("nextGym"))->Type==EJson::Null);}
 for(const auto& Goal:Complete->GetArrayField(TEXT("goals"))){TestTrue(TEXT("Claimed goals remain visible"),Goal->AsObject()->GetBoolField(TEXT("claimed")));TestTrue(TEXT("Completed goals show completion"),Goal->AsObject()->GetBoolField(TEXT("complete")));}
 for(const auto& Story:Complete->GetArrayField(TEXT("story")))TestTrue(TEXT("Cleared story preserved"),Story->AsObject()->GetBoolField(TEXT("cleared")));
 // Isolate the real Unreal dialogue adapter with a synthetic catalog entry.
 auto TestRoot=MakeShared<FJsonObject>(),Dialogue=MakeShared<FJsonObject>(),Entries=MakeShared<FJsonObject>(),Entry=MakeShared<FJsonObject>();TestRoot->SetObjectField(TEXT("species"),Species);TestRoot->SetObjectField(TEXT("npcDialogue"),Dialogue);Dialogue->SetObjectField(TEXT("entries"),Entries);Entries->SetObjectField(TEXT("kanto_test:1"),Entry);Entry->SetStringField(TEXT("message"),TEXT("Hello {PLAYER}! {PARTY_MON_1} plays {VERSION}."));
 FNXTCreature Lead;Lead.Species=TEXT("fr_25");Profile.Party={Lead};FString Message;
 TestTrue(TEXT("Native adapter accepts source-region fallback"),NXTDialogue::TryRender(TestRoot,Profile,TEXT("kanto_test"),1,Message));
 TestEqual(TEXT("Native adapter substitutes owner, partner and region"),Message,FString(TEXT("Hello Owner! Pikachu plays FireRed.")));
 Entry->SetStringField(TEXT("sourceRegion"),TEXT("johto"));TestFalse(TEXT("Wrong source region rejected"),NXTDialogue::TryRender(TestRoot,Profile,TEXT("kanto_test"),1,Message));
 Entry->SetField(TEXT("sourceRegion"),MakeShared<FJsonValueNull>());TestFalse(TEXT("Mistyped source region rejected"),NXTDialogue::TryRender(TestRoot,Profile,TEXT("kanto_test"),1,Message));
 return true;
}
#endif
