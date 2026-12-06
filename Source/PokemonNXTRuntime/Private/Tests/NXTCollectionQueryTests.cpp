#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTCollectionQuery.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTCollectionQueryTests,"PokemonNXT.Interface.CollectionQueries",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FNXTCollectionQueryTests::RunTest(const FString&)
{
 TArray<FNXTCreature> Storage;
 for(int32 I=0;I<1000;++I){FNXTCreature C;C.Id=FString::FromInt(I);C.Species=I%2?TEXT("fr_25"):TEXT("fr_1");C.Variety=I%3?TEXT("normal"):TEXT("shiny");Storage.Add(C);}
 auto Name=[](const FNXTCreature& C){return C.Species==TEXT("fr_25")?FString(TEXT("Pikachu")):FString(TEXT("Bulbasaur"));};
 auto First=NXTCollectionQuery::Select(Storage,TEXT(" PIKACHU "),TEXT("shiny"),0,Name);
 TestEqual(TEXT("Search covers all storage, not the current page"),First.Total,167);
 TestEqual(TEXT("Page remains bounded"),First.Indices.Num(),24);
 TestEqual(TEXT("First result retains absolute ownership index"),First.Indices[0],3);
 auto Last=NXTCollectionQuery::Select(Storage,TEXT("Pikachu"),TEXT("shiny"),42,Name);
 TestEqual(TEXT("Out-of-range request clamps after filtering"),Last.Number,6);
 TestEqual(TEXT("Last matching owner is retained"),Last.Indices.Last(),999);
 Storage.RemoveAt(3);
 auto Changed=NXTCollectionQuery::Select(Storage,TEXT("Pikachu"),TEXT("shiny"),0,Name);
 TestEqual(TEXT("Changed collection resolves current indices"),Changed.Indices[0],8);
 TestEqual(TEXT("Changed collection resolves the expected identity"),Storage[Changed.Indices[0]].Id,FString(TEXT("9")));
 auto Empty=NXTCollectionQuery::Select(Storage,TEXT("not present"),TEXT("all"),3,Name);
 TestTrue(TEXT("Empty search results have page zero and no indices"),Empty.Total==0&&Empty.Number==0&&Empty.Indices.IsEmpty());
 TestFalse(TEXT("Oversized queries rejected"),NXTCollectionQuery::ValidSearch(FString::ChrN(81,TCHAR('x'))));
 TestFalse(TEXT("Control characters rejected"),NXTCollectionQuery::ValidSearch(TEXT("name\n")));
 TestFalse(TEXT("Unknown variety rejected"),NXTCollectionQuery::ValidVariety(TEXT("arbitrary")));
 return true;
}
#endif
