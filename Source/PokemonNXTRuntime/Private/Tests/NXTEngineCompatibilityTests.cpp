#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/Parse.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTEngineCompatibilityTests,"PokemonNXT.Setup.EngineCompatibility",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTEngineCompatibilityTests::RunTest(const FString& Parameters)
{
 // These raw strings are the Windows argument shape emitted by the shared
 // PowerShell helper. Unreal FParse reads quoted values after '='.
 const FString Command=TEXT("-ExecCmds=\"Automation RunTest PokemonNXT;Quit\" -Report=\"C:/NXT Project (A,B)/Saved/setup.json\"");
 FString Commands,Report;
 TestTrue(TEXT("Read complete Automation command"),FParse::Value(*Command,TEXT("ExecCmds="),Commands));
 TestEqual(TEXT("Command retains whitespace and queue delimiter"),Commands,FString(TEXT("Automation RunTest PokemonNXT;Quit")));
 TestTrue(TEXT("Read complete setup report path"),FParse::Value(*Command,TEXT("Report="),Report));
 TestEqual(TEXT("Path retains spaces, parentheses and comma"),Report,FString(TEXT("C:/NXT Project (A,B)/Saved/setup.json")));

 // UE5.8 defaults FJsonObject::Values keys to UE::FSharedString. Explicit TCHAR
 // conversion must preserve arbitrary Unicode keys and field-name operations.
 auto Object=MakeShared<FJsonObject>();Object->SetStringField(TEXT("map"),TEXT("johto_1_1"));Object->SetStringField(TEXT("Pokémon"),TEXT("fr_25"));
 auto Copy=MakeShared<FJsonObject>();TArray<FString> Keys;
 for(const auto& Pair:Object->Values){Keys.Add(FString(*Pair.Key));Copy->SetField(*Pair.Key,Pair.Value);}
 TestEqual(TEXT("Two owned FString keys extracted"),Keys.Num(),2);
 TestTrue(TEXT("Unicode key preserved"),Keys.Contains(TEXT("Pokémon")));
 FString Json;TestTrue(TEXT("Serialize copied shared-key object"),FJsonSerializer::Serialize(Copy,TJsonWriterFactory<>::Create(&Json)));
 TSharedPtr<FJsonObject> Loaded;TestTrue(TEXT("Deserialize shared-key object"),FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Loaded));
 if(!Loaded)return false;
 TestEqual(TEXT("Unicode field survives serializer"),Loaded->GetStringField(TEXT("Pokémon")),FString(TEXT("fr_25")));
 for(const auto& Pair:Object->Values)Loaded->RemoveField(*Pair.Key);
 TestEqual(TEXT("All shared-key fields removed"),Loaded->Values.Num(),0);
 return true;
}
#endif
