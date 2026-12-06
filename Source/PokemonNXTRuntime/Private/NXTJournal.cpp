#include "NXTJournal.h"
#include "NXTFieldGameplay.h"
#include "NXTWorldData.h"
#include "NXTSettings.h"
#include "Engine/World.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace NXTJournal
{
using J=TSharedPtr<FJsonObject>;using V=TSharedPtr<FJsonValue>;
static J Obj(const J& Parent,const FString& Key){const J* Result=nullptr;return Parent&&Parent->TryGetObjectField(Key,Result)?*Result:nullptr;}
static TArray<V> Array(const J& Parent,const FString& Key){const TArray<V>* Result=nullptr;return Parent&&Parent->TryGetArrayField(Key,Result)?*Result:TArray<V>();}
static FString String(const J& Parent,const FString& Key,const FString& Default=FString()){FString Result;return Parent&&Parent->TryGetStringField(Key,Result)?Result:Default;}
static int32 Number(const J& Parent,const FString& Key,int32 Default=0){double Result=0;return Parent&&Parent->TryGetNumberField(Key,Result)?int32(Result):Default;}
static bool Flag(const FNXTProfile& Profile,const FString& Key){return Profile.Flags.Contains(Key);}
static int32 PrefixCount(const FNXTProfile& Profile,const FString& Prefix){int32 Count=0;for(const auto& Key:Profile.Flags)Count+=Key.StartsWith(Prefix)?1:0;return Count;}
static V Value(const J& Object){return MakeShared<FJsonValueObject>(Object);}
int32 GoalCurrent(const FNXTProfile& P,const J& Goal)
{
 const FString Metric=String(Goal,TEXT("metric"));if(Metric==TEXT("caught")||Metric==TEXT("seen")||Metric==TEXT("visited"))return PrefixCount(P,Metric+TEXT(":"));
 if(Metric==TEXT("trainers"))return PrefixCount(P,TEXT("trainer:"));
 if(Metric==TEXT("badges")){const FString Region=String(Goal,TEXT("region"));int32 Count=0;for(const auto& Badge:P.Badges)if(Region.IsEmpty()||Badge.StartsWith(Region+TEXT("_")))++Count;return Count;}
 return 0;
}
}

FString NXTJournal::Build(const J& Content,const FNXTProfile& P,bool bAlphaAtlas)
{
 if(!Content)return {};
 const auto Rules=Obj(Content,TEXT("adventure")),Rom=Obj(Content,TEXT("adventureRom"));
 const auto Gyms=Array(Rom,TEXT("gyms")),GoalDefinitions=Array(Rules,TEXT("goals")),StoryDefinitions=Array(Rules,TEXT("storyEvents")),UnlockDefinitions=Array(Rules,TEXT("unlocks"));
 // No incomplete journal is published if a custom catalog exceeds the
 // protocol's bounded definition count or final byte budget.
 if(Gyms.Num()>64||GoalDefinitions.Num()>128||StoryDefinitions.Num()>64||UnlockDefinitions.Num()>128)return {};
 auto Root=MakeShared<FJsonObject>();Root->SetNumberField(TEXT("schema"),1);Root->SetStringField(TEXT("map"),P.MapId);
 Root->SetNumberField(TEXT("visitedCount"),PrefixCount(P,TEXT("visited:")));Root->SetNumberField(TEXT("seenCount"),PrefixCount(P,TEXT("seen:")));Root->SetNumberField(TEXT("caughtCount"),PrefixCount(P,TEXT("caught:")));Root->SetNumberField(TEXT("stored"),P.Storage.Num());
 Root->SetBoolField(TEXT("alphaAtlas"),bAlphaAtlas);
 auto Trainers=MakeShared<FJsonObject>();Trainers->SetNumberField(TEXT("count"),PrefixCount(P,TEXT("trainer:")));Root->SetObjectField(TEXT("trainers"),Trainers);
 TArray<V> Regions;
 for(const FString& Region:TArray<FString>{TEXT("kanto"),TEXT("johto")})
 {
  auto Entry=MakeShared<FJsonObject>();Entry->SetStringField(TEXT("id"),Region);Entry->SetStringField(TEXT("name"),Region==TEXT("kanto")?TEXT("Kanto / FireRed"):TEXT("Johto / Crystal encounters"));
  TArray<J> RegionalGyms;for(const auto& Value:Gyms){const auto Gym=Value->AsObject();if(String(Gym,TEXT("source"),String(Gym,TEXT("region")).ToLower())==Region)RegionalGyms.Add(Gym);}
  RegionalGyms.Sort([](const J& A,const J& B){return Number(A,TEXT("order"))<Number(B,TEXT("order"));});
  TArray<V> Badges;J Next;const auto Labels=Obj(Rules,TEXT("badgeNames"));
  for(const auto& Gym:RegionalGyms)
  {
   const int32 Order=Number(Gym,TEXT("order"));const FString Id=Region+TEXT("_")+FString::FromInt(Order);const bool Earned=P.Badges.Contains(Id);
   auto Badge=MakeShared<FJsonObject>();Badge->SetStringField(TEXT("id"),Id);Badge->SetStringField(TEXT("name"),String(Labels,Id,TEXT("Badge ")+FString::FromInt(Order)).Left(128));Badge->SetStringField(TEXT("leader"),String(Gym,TEXT("name")).Left(128));Badge->SetStringField(TEXT("map"),String(Gym,TEXT("map")));Badge->SetNumberField(TEXT("order"),Order);Badge->SetBoolField(TEXT("earned"),Earned);Badges.Add(Value(Badge));if(!Earned&&!Next)Next=Badge;
  }
  Entry->SetArrayField(TEXT("badges"),Badges);if(Next)Entry->SetObjectField(TEXT("nextGym"),Next);else Entry->SetField(TEXT("nextGym"),MakeShared<FJsonValueNull>());Regions.Add(Value(Entry));
 }
 Root->SetArrayField(TEXT("regions"),Regions);
 TArray<V> Goals;
 for(const auto& Definition:GoalDefinitions)
 {
  const auto G=Definition->AsObject();const FString Id=String(G,TEXT("id"));const int32 Current=GoalCurrent(P,G),Target=Number(G,TEXT("target"));
  auto Goal=MakeShared<FJsonObject>();Goal->SetStringField(TEXT("id"),Id);Goal->SetStringField(TEXT("title"),String(G,TEXT("title"),Id).Left(160));Goal->SetStringField(TEXT("description"),String(G,TEXT("description")).Left(1024));Goal->SetNumberField(TEXT("current"),FMath::Clamp(Current,0,FMath::Max(0,Target)));Goal->SetNumberField(TEXT("target"),Target);Goal->SetBoolField(TEXT("complete"),Current>=Target);Goal->SetBoolField(TEXT("claimed"),Flag(P,TEXT("claim:")+Id));
  const auto SourceReward=Obj(G,TEXT("reward")),SourceItems=Obj(SourceReward,TEXT("items"));auto Reward=MakeShared<FJsonObject>(),Items=MakeShared<FJsonObject>();Reward->SetNumberField(TEXT("money"),Number(SourceReward,TEXT("money")));
  if(SourceItems){if(SourceItems->Values.Num()>32)return {};for(const auto& Pair:SourceItems->Values)Items->SetNumberField(FString(*Pair.Key),Pair.Value->AsNumber());}
  Reward->SetObjectField(TEXT("items"),Items);Goal->SetObjectField(TEXT("reward"),Reward);Goals.Add(Value(Goal));
 }
 Root->SetArrayField(TEXT("goals"),Goals);
 auto Licence=[&](const TCHAR* Id,const TCHAR* Move,const TCHAR* Region,const TCHAR* Badge,const TCHAR* BadgeName,const TCHAR* Leader,const TCHAR* City)
 {
  auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("id"),Id);Row->SetStringField(TEXT("move"),Move);Row->SetStringField(TEXT("region"),Region);Row->SetStringField(TEXT("badge"),Badge);Row->SetStringField(TEXT("badgeName"),BadgeName);Row->SetStringField(TEXT("leader"),Leader);Row->SetStringField(TEXT("city"),City);Row->SetBoolField(TEXT("unlocked"),P.Badges.Contains(Badge));return Value(Row);
 };
 Root->SetArrayField(TEXT("fieldMoves"),{Licence(TEXT("cut_kanto"),TEXT("Cut"),TEXT("kanto"),TEXT("kanto_2"),TEXT("Cascade Badge"),TEXT("Misty"),TEXT("Cerulean City")),Licence(TEXT("cut_johto"),TEXT("Cut"),TEXT("johto"),TEXT("johto_2"),TEXT("Hive Badge"),TEXT("Bugsy"),TEXT("Azalea Town"))});
 Root->SetArrayField(TEXT("surfLicences"),{Licence(TEXT("surf_kanto"),TEXT("Surf"),TEXT("kanto"),TEXT("kanto_5"),TEXT("Soul Badge"),TEXT("Koga"),TEXT("Fuchsia City")),Licence(TEXT("surf_johto"),TEXT("Surf"),TEXT("johto"),TEXT("johto_4"),TEXT("Fog Badge"),TEXT("Morty"),TEXT("Ecruteak City"))});
 TArray<V> Story;
 for(const auto& Definition:StoryDefinitions)
 {
  const auto E=Definition->AsObject();const FString Id=String(E,TEXT("id")),Badge=String(E,TEXT("requiredBadge")),Item=String(E,TEXT("requiredItem"));const bool Done=Flag(P,TEXT("story:")+Id),BadgeEarned=Badge.IsEmpty()||P.Badges.Contains(Badge),ItemOwned=Item.IsEmpty()||P.Bag.FindRef(Item)>0;
  auto Row=MakeShared<FJsonObject>();for(const FString& Key:TArray<FString>{TEXT("id"),TEXT("title"),TEXT("map"),TEXT("description"),TEXT("requiredBadge"),TEXT("requiredBadgeName"),TEXT("leader"),TEXT("city"),TEXT("requiredItem"),TEXT("itemName")})Row->SetStringField(Key,String(E,Key).Left(Key==TEXT("description")?1024:160));
  Row->SetBoolField(TEXT("cleared"),Done);Row->SetBoolField(TEXT("ready"),!Done&&BadgeEarned&&ItemOwned);Row->SetBoolField(TEXT("badgeEarned"),BadgeEarned);Row->SetBoolField(TEXT("itemOwned"),ItemOwned);Story.Add(Value(Row));
 }
 Root->SetArrayField(TEXT("story"),Story);
 TArray<V> Unlocks;
 for(const auto& Definition:UnlockDefinitions)
 {
  const auto Rule=Definition->AsObject();bool Earned=P.Badges.Num()>=Number(Rule,TEXT("badgeCount"));for(const auto& Badge:Array(Rule,TEXT("badges")))Earned&=P.Badges.Contains(Badge->AsString());if(Earned)Unlocks.Add(MakeShared<FJsonValueString>(String(Rule,TEXT("id"))));
 }
 Root->SetArrayField(TEXT("unlocks"),Unlocks);
 FString Result;FJsonSerializer::Serialize(Root,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result));
 return FTCHARToUTF8(*Result).Length()<=32768?Result:FString();
}

FString UNXTFieldGameplay::BuildJournalState(const FNXTProfile& P)const
{
 if(!GetWorld()||GetWorld()->GetNetMode()==NM_Client||!Data())return {};
 return NXTJournal::Build(Data()->Root,P,GetDefault<UNXTSettings>()->bAllowAlphaAtlas);
}
