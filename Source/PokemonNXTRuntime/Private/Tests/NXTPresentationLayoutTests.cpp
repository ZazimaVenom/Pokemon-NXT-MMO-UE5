#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Dom/JsonValue.h"
#include "NXTNameplateRules.h"
#include "NXTUIRules.h"
#include "NXTBattleFraming.h"
#include "NXTWorldData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTPresentationLayoutTest,"PokemonNXT.Interface.PresentationLayout",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNXTPresentationLayoutTest::RunTest(const FString& Parameters)
{
 // SlateRenderer.h also forward-declares a global Rect.
 NXTNameplateRules::Rect First{},Second{};
 TestTrue(TEXT("A centred plate stays above the head"),NXTNameplateRules::Place(400,400,120,32,800,600,1.,nullptr,0,First)&&First.Y+First.H<400);
 TestTrue(TEXT("A second name moves out of the first name's bounds"),NXTNameplateRules::Place(405,403,120,32,800,600,1.,&First,1,Second)&&!First.Touches(Second));
 TestFalse(TEXT("No floating label at the viewport edge"),NXTNameplateRules::Place(-40,400,120,32,800,600,1.,nullptr,0,Second));
 const auto Field=NXTUIRules::Fit(1280.,720.,96.);
 TestTrue(TEXT("A wrapped dock leaves the card above it"),360.+Field.CardY+Field.CardHeight*.5<=720.-136.);
 TestEqual(TEXT("Skip a disabled party member"),NXTUIRules::BattleSelection(0,4,0,1,[](int I){return I!=2;}),3);
 TestEqual(TEXT("Locked battle has no keyboard choice"),NXTUIRules::BattleSelection(-1,4,0,1,[](int){return false;}),-1);
 const auto Bounds=UNXTWorldData::LoadData(TEXT("battle_sprite_bounds.json"));
 if(!TestTrue(TEXT("Sprite framing catalog is installed"),Bounds.IsValid()))return false;
 const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
 for(const TCHAR* Path:{TEXT("pokemon/kanto/6_back.png"),TEXT("pokemon/kanto/25_front.png"),TEXT("items/kanto/4.png")})
 {
  if(!TestTrue(FString(TEXT("Valid sprite bounds for "))+Path,Bounds->TryGetArrayField(Path,Values)&&Values&&Values->Num()==6))return false;
  for(int Side=0;Side<2;++Side)
  {
   const auto& V=*Values;
   const auto R=NXTBattleFraming::Place(Side==0,false,V[0]->AsNumber(),V[1]->AsNumber(),V[2]->AsNumber(),V[3]->AsNumber(),V[4]->AsNumber(),V[5]->AsNumber());
   const double Feet=R.Y+V[3]->AsNumber()*R.H/V[5]->AsNumber();
   TestTrue(TEXT("Sprite ends inside the clearing"),FMath::Abs(Feet-(Side==0?416.:220.))<.01);
  }
 }
 return true;
}
#endif
