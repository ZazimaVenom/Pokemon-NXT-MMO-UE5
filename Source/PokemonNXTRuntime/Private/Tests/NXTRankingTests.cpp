#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "NXTAccountSave.h"
#include "NXTAccountStore.h"
#include "NXTRankingSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTRankingPersistenceTest,"PokemonNXT.Rankings.PersistenceAndCounters",
 EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FNXTRankingPersistenceTest::RunTest(const FString&)
{
 auto* Save=Cast<UNXTAccountSave>(UGameplayStatics::CreateSaveGameObject(UNXTAccountSave::StaticClass()));
 Save->Profile.DisplayName=TEXT("ranking_test");FString Error;
 for(int32 Id=1;Id<=5000;++Id)
 {
  if(!UNXTRankingSubsystem::RecordRivalResult(Save->Profile,Id,Id%2==0,1700000000+Id,Error))
  {AddError(Error);return false;}
 }
 TestTrue(TEXT("All 5000 current rivalries validate"),UNXTAccountStore::ValidateProfile(Save->Profile,Error));
 TArray<uint8> Bytes;TestTrue(TEXT("Host SaveGame serializes personal counters"),UGameplayStatics::SaveGameToMemory(Save,Bytes));
 TestTrue(TEXT("5000 compact records stay below 192 KiB in a minimal account"),Bytes.Num()<192*1024);
 auto* Reload=Cast<UNXTAccountSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
 if(!TestNotNull(TEXT("Host SaveGame reload"),Reload))return false;
 TestEqual(TEXT("All identities preserved"),Reload->Profile.Rivalries.Num(),5000);
 TestEqual(TEXT("Last rival win preserved"),Reload->Profile.Rivalries.FindChecked(5000).HumanWins,1);
 TestEqual(TEXT("First rival loss preserved"),Reload->Profile.Rivalries.FindChecked(1).BotWins,1);
 TestEqual(TEXT("Registered profile preserved"),Reload->Profile.bCompetitiveRegistered,true);
 TestTrue(TEXT("Reload validates"),UNXTAccountStore::ValidateProfile(Reload->Profile,Error));
 FNXTRivalryRecord One;One.Battles=One.HumanWins=One.Rivalry=1;One.LastBattle=1700000000;
 TArray<uint8> Compact;FMemoryWriter Writer(Compact);One.Serialize(Writer);
 TestEqual(TEXT("Fixed current-state serialization is 25 bytes"),Compact.Num(),25);
 Compact[0]=255;FMemoryReader Reader(Compact);FNXTRivalryRecord Bad;Bad.Serialize(Reader);
 TestTrue(TEXT("Unknown record codec fails closed"),Reader.IsError());
 FNXTHumanRankingRecord Human;Human.User=TEXT("ranking_test");Human.Name=TEXT("Ranking Test");Human.Rating=1500;
 Human.Wins=20;Human.Losses=10;Human.Generation=8;Human.UpdatedAt=1700000000;
 TArray<uint8> HumanBytes;FMemoryWriter HumanWriter(HumanBytes);Human.Serialize(HumanWriter);
 TestTrue(TEXT("Human cache record stays below its 185-byte bound"),HumanBytes.Num()<=185&&!HumanWriter.IsError());
 FMemoryReader HumanReader(HumanBytes);FNXTHumanRankingRecord HumanReload;HumanReload.Serialize(HumanReader);
 TestTrue(TEXT("Offline human cache row preserves identity and generation"),!HumanReader.IsError()&&HumanReload.User==Human.User&&HumanReload.Generation==8&&HumanReload.Rating==1500);
 FNXTProfile Before=Reload->Profile;
 TestFalse(TEXT("No 5001st rival accepted"),UNXTRankingSubsystem::RecordRivalResult(Reload->Profile,5001,true,1700010000,Error));
 TestEqual(TEXT("Rejected ID leaves collection bounded"),Reload->Profile.Rivalries.Num(),Before.Rivalries.Num());
 return true;
}
#endif
