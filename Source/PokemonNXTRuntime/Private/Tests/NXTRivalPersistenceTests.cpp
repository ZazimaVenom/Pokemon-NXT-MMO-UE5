#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTRivalSubsystem.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformFileManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTRivalPersistenceTest,"PokemonNXT.Rivals.Persistence",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTRivalPersistenceTest::RunTest(const FString& Parameters)
{
 const FString Folder=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Automation/PokemonNXTRivals"),FGuid::NewGuid().ToString(EGuidFormats::Digits));
 const FString Path=FPaths::Combine(Folder,TEXT("current.json"));
 TArray<FNXTRivalRecord> Records;
 for (int32 Id=1;Id<=UNXTRivalSubsystem::MaxPopulation;++Id)
 {
  FNXTRivalRecord R;R.Id=Id;R.Profile.DisplayName=FString::Printf(TEXT("NXTBot%04d"),Id);
  R.Profile.Bag.Add(TEXT("pokeball"),999);R.NextAction=1800000000;R.NextTravel=1800000060;
  for (int32 I=0;I<6;++I)
  {
   FNXTCreature C;C.Id=FString::Printf(TEXT("%d-%d"),Id,I);C.HP=C.MaxHP=9999;
   C.Level=100;C.Experience=MAX_int32;C.Moves={1,2,3,4};C.PP={99,99,99,99};R.Profile.Party.Add(C);
   R.Profile.Party.Last().IVs.Init(31,6);R.Profile.Party.Last().EVs={255,255,0,0,0,0};
   R.Profile.Party.Last().PendingMoves.Init(65535,100);
  }
  Records.Add(R);
 }
 auto First=UNXTRivalSubsystem::WriteSnapshot(Path,Records);
 if (!TestTrue(TEXT("Real native codec writes 5000 maximum-party records"),First.bSuccess)) return false;
 auto& FileSystem=FPlatformFileManager::Get().GetPlatformFile();
 TestTrue(TEXT("Current index is small"),FileSystem.FileSize(*Path)<1024);
 for(int32 S=0;S<50;++S)
 {
  const FString Shard=FPaths::Combine(Folder,FString::Printf(TEXT("rivals_%02d.json"),S));
  TestTrue(TEXT("Each current shard stays below 25 MiB"),FileSystem.FileSize(*Shard)>0&&FileSystem.FileSize(*Shard)<=int64(NXTRivalRules::MaxShardBytes));
 }
 for (int32 Pass=1;Pass<=5;++Pass)
 {
  for (auto& R : Records) {R.Wins=Pass;R.NextAction+=60;}
  auto Save=UNXTRivalSubsystem::WriteSnapshot(Path,Records);
  TestTrue(TEXT("Repeated atomic replacement succeeds"),Save.bSuccess);
  TestEqual(TEXT("Repeated snapshots do not append history"),Save.Bytes,First.Bytes);
 }
 TArray<FNXTRivalRecord> Loaded;FString Error;
 TestTrue(TEXT("Real native codec reads 5000 records"),UNXTRivalSubsystem::ReadSnapshot(Path,Loaded,Error));
 TestEqual(TEXT("Population survives reload"),Loaded.Num(),5000);
 if (Loaded.Num()==5000)
 {
  TestEqual(TEXT("Final record state survives"),Loaded.Last().Wins,5);
  TestEqual(TEXT("Six-member team survives"),Loaded.Last().Profile.Party.Num(),6);
  TestEqual(TEXT("IVs survive reload"),Loaded.Last().Profile.Party[0].IVs[0],31);
  TestEqual(TEXT("EVs survive reload"),Loaded.Last().Profile.Party[0].EVs[1],255);
  TestEqual(TEXT("Pending moves survive reload"),Loaded.Last().Profile.Party[0].PendingMoves.Num(),100);
 }
 // Full baseline collection capacity is preserved without a population-wide
 // 12000-creature limitation. Exercise all 120 detailed identities in one record.
 TArray<FNXTRivalRecord> Collection;Collection.Add(Records[0]);
 for(int32 I=0;I<114;++I){auto C=Collection[0].Profile.Party[0];C.Id=FString::Printf(TEXT("stored-%d"),I);C.Personality=4294967295ll;C.PPUps={3,2,1,0};C.OriginalTrainer=TEXT("NXTBot0001");C.CaptureBall=TEXT("pokeball");Collection[0].Profile.Storage.Add(C);}
 const FString CollectionPath=FPaths::Combine(Folder,TEXT("Collection/current.json"));
 TestTrue(TEXT("120 detailed owned creatures can be saved"),UNXTRivalSubsystem::WriteSnapshot(CollectionPath,Collection).bSuccess);
 TArray<FNXTRivalRecord> RestoredCollection;
 TestTrue(TEXT("120 detailed creatures survive reload"),UNXTRivalSubsystem::ReadSnapshot(CollectionPath,RestoredCollection,Error));
 if(RestoredCollection.Num()==1)
 {
  TestEqual(TEXT("Storage holds remaining 114 owned creatures"),RestoredCollection[0].Profile.Storage.Num(),114);
  TestEqual(TEXT("Personality survives compact codec"),RestoredCollection[0].Profile.Storage[0].Personality,int64(4294967295ull));
  TestEqual(TEXT("PP Ups survive compact codec"),RestoredCollection[0].Profile.Storage[0].PPUps[0],3);
 }
 // Reproduce both sides of the population commit boundary using actual native
 // JSON files. The existing committed prefix must remain readable after a kill
 // between replacing the final partial shard and replacing the small index.
 const FString CrashPath=FPaths::Combine(Folder,TEXT("Crash/current.json"));
 const FString CrashShard=FPaths::Combine(Folder,TEXT("Crash/rivals_00.json"));
 TArray<FNXTRivalRecord> Growing;Growing.Add(Records[0]);Growing[0].Wins=41;
 TestTrue(TEXT("Initial partial shard writes"),UNXTRivalSubsystem::WriteSnapshot(CrashPath,Growing).bSuccess);
 FString OldIndex,ExpandedIndex,FullShard;
 FFileHelper::LoadFileToString(OldIndex,*CrashPath);
 Growing.Add(Records[1]);Growing[1].Wins=42;
 TestTrue(TEXT("Expansion writes second identity"),UNXTRivalSubsystem::WriteSnapshot(CrashPath,Growing).bSuccess);
 FFileHelper::LoadFileToString(ExpandedIndex,*CrashPath);FFileHelper::LoadFileToString(FullShard,*CrashShard);
 FFileHelper::SaveStringToFile(OldIndex,*CrashPath);
 TArray<FNXTRivalRecord> Recovered;
 TestTrue(TEXT("Interrupted expansion reads committed prefix"),UNXTRivalSubsystem::ReadSnapshot(CrashPath,Recovered,Error));
 TestEqual(TEXT("Uncommitted expansion tail is excluded"),Recovered.Num(),1);
 if(Recovered.Num()==1)TestEqual(TEXT("Committed progression survives expansion interruption"),Recovered[0].Wins,41);
 FFileHelper::SaveStringToFile(ExpandedIndex,*CrashPath);Growing.SetNum(1);
 TestTrue(TEXT("Explicit codec shrink commits safely"),UNXTRivalSubsystem::WriteSnapshot(CrashPath,Growing).bSuccess);
 FFileHelper::SaveStringToFile(FullShard,*CrashShard);
 TestTrue(TEXT("Interrupted shrink reads old intact prefix"),UNXTRivalSubsystem::ReadSnapshot(CrashPath,Recovered,Error));
 TestEqual(TEXT("Smaller committed population stays smaller"),Recovered.Num(),1);
 const FString InvalidTail=FullShard.Replace(TEXT("\"id\":2"),TEXT("\"id\":3"));
 FFileHelper::SaveStringToFile(InvalidTail,*CrashShard);
 TestFalse(TEXT("Corrupt uncommitted tail still fails validation"),UNXTRivalSubsystem::ReadSnapshot(CrashPath,Recovered,Error));
 TestEqual(TEXT("Failed read preserves caller's previous state"),Recovered.Num(),1);
 TestTrue(TEXT("Valid smaller state restored"),UNXTRivalSubsystem::WriteSnapshot(CrashPath,Growing).bSuccess);
 FFileHelper::SaveStringToFile(ExpandedIndex,*CrashPath);
 TestFalse(TEXT("Missing committed rival never passes recovery"),UNXTRivalSubsystem::ReadSnapshot(CrashPath,Recovered,Error));
 FString Before,After;FFileHelper::LoadFileToString(Before,*Path);
 Records[0].Profile.Party.Add(Records[0].Profile.Party[0]);
 TestFalse(TEXT("Oversized party is rejected"),UNXTRivalSubsystem::WriteSnapshot(Path,Records).bSuccess);
 FFileHelper::LoadFileToString(After,*Path);TestEqual(TEXT("Rejected write preserves current save"),After,Before);
 Records[0].Profile.Party.Pop();
 Records[0].Id=2;
 const auto InvalidIdentity=UNXTRivalSubsystem::WriteSnapshot(Path,Records);
 TestFalse(TEXT("Duplicate/out-of-order identity is rejected"),InvalidIdentity.bSuccess);
 TestFalse(TEXT("Rejected identity includes actionable error"),InvalidIdentity.Error.IsEmpty());
 Records[0].Id=1;Records.Add(Records[0]);
 TestFalse(TEXT("5001 records are rejected"),UNXTRivalSubsystem::WriteSnapshot(Path,Records).bSuccess);
 FFileHelper::SaveStringToFile(TEXT("{broken"),*Path);
 Loaded.Empty();
 TestFalse(TEXT("Malformed current file fails closed"),UNXTRivalSubsystem::ReadSnapshot(Path,Loaded,Error));
 TestEqual(TEXT("Corruption does not seed replacement records"),Loaded.Num(),0);
 auto& Files=FPlatformFileManager::Get().GetPlatformFile();
 TestFalse(TEXT("No temp remains after successful writes"),Files.FileExists(*(Path+TEXT(".tmp"))));
 Files.DeleteDirectoryRecursively(*Folder);
 return true;
}
#endif
