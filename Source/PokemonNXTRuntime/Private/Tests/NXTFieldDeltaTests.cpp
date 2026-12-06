#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTFieldDelta.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTFieldDeltaTest,"PokemonNXT.Network.FieldDeltas",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FNXTFieldDeltaTest::RunTest(const FString&)
{
 auto Previous=MakeShared<FJsonObject>();Previous->SetStringField(TEXT("map"),TEXT("kanto_3_0"));Previous->SetNumberField(TEXT("repelSteps"),250);
 TArray<TSharedPtr<FJsonValue>> Collection;
 for(int32 I=0;I<877;++I)Collection.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("fr_%d"),I+1)));
 Previous->SetArrayField(TEXT("caughtSpecies"),Collection);Previous->SetArrayField(TEXT("seenSpecies"),Collection);
 auto Current=MakeShared<FJsonObject>();Current->Values=Previous->Values;Current->SetNumberField(TEXT("repelSteps"),249);
 auto Patch=NXTFieldDelta::Build(Previous,Current,false);
 TestEqual(TEXT("Walking sends one changed counter"),Patch->Values.Num(),1);
 TestFalse(TEXT("Walking does not resend collected species"),Patch->HasField(TEXT("caughtSpecies")));
 FString Encoded;FJsonSerializer::Serialize(Patch,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Encoded));
 TestTrue(TEXT("Counter-only walking update stays under 64 characters"),Encoded.Len()<64);
 auto Merged=NXTFieldDelta::Merge(Previous,Patch,false);
 TestEqual(TEXT("Counter merged"),Merged->GetIntegerField(TEXT("repelSteps")),249);
 TestEqual(TEXT("Complete collection preserved"),Merged->GetArrayField(TEXT("caughtSpecies")).Num(),877);
 TestEqual(TEXT("Input snapshot remains immutable"),Previous->GetIntegerField(TEXT("repelSteps")),250);
 TestEqual(TEXT("Duplicate view emits nothing"),NXTFieldDelta::Build(Merged,Current,false)->Values.Num(),0);
 Current->RemoveField(TEXT("repelSteps"));Current->SetStringField(TEXT("map"),TEXT("johto_0_0"));
 Patch=NXTFieldDelta::Build(Merged,Current,false);Merged=NXTFieldDelta::Merge(Merged,Patch,false);
 TestFalse(TEXT("Removed property cleared"),Merged->HasField(TEXT("repelSteps")));
 TestEqual(TEXT("Map transition merged"),Merged->GetStringField(TEXT("map")),FString(TEXT("johto_0_0")));
 auto Fresh=MakeShared<FJsonObject>();Fresh->SetStringField(TEXT("map"),TEXT("kanto_3_0"));
 auto Full=NXTFieldDelta::Build(Current,Fresh,true);Merged=NXTFieldDelta::Merge(Merged,Full,true);
 TestEqual(TEXT("Full resync replaces old snapshot"),Merged->Values.Num(),1);
 TestFalse(TEXT("Full replacement never leaks prior account collection"),Merged->HasField(TEXT("caughtSpecies")));
 return true;
}
#endif
