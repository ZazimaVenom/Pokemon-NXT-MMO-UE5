#pragma once
#include "CoreMinimal.h"
#include "NXTTypes.h"

namespace NXTCollectionQuery
{
struct FPage
{
 int32 Number=0,Total=0;
 TArray<int32> Indices;
};
inline bool ValidSearch(const FString& Search)
{
 if(Search.Len()>80)return false;
 for(TCHAR C:Search)if(C<32||C==127)return false;
 return true;
}
inline bool ValidVariety(const FString& Variety)
{
 return Variety==TEXT("all")||Variety==TEXT("normal")||Variety==TEXT("ancient")||Variety==TEXT("metallic")||Variety==TEXT("shiny")||Variety==TEXT("mystic")||Variety==TEXT("shadow");
}
// Return ownership indices, never filtered row numbers. Mutating RPCs still use
// the owner's view revision to reject a collection changed since this query.
inline FPage Select(const TArray<FNXTCreature>& Storage,const FString& Search,const FString& Variety,int32 RequestedPage,TFunctionRef<FString(const FNXTCreature&)> NameFor)
{
 FPage Out;TArray<int32> Matches;
 if(!ValidSearch(Search)||!ValidVariety(Variety))return Out;
 const FString Query=Search.TrimStartAndEnd();
 for(int32 I=0;I<Storage.Num();++I)
 {
  const auto& Creature=Storage[I];if(Variety!=TEXT("all")&&Creature.Variety!=Variety)continue;
  if(!Query.IsEmpty()&&!(NameFor(Creature)+TEXT(" ")+Creature.Species+TEXT(" ")+Creature.Variety).Contains(Query,ESearchCase::IgnoreCase))continue;
  Matches.Add(I);
 }
 Out.Total=Matches.Num();Out.Number=FMath::Clamp(RequestedPage,0,FMath::Max(0,(Out.Total-1)/24));
 const int32 Start=Out.Number*24;for(int32 I=Start;I<FMath::Min(Start+24,Out.Total);++I)Out.Indices.Add(Matches[I]);
 return Out;
}
}
