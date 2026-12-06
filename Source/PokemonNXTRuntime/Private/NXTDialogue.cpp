#include "NXTDialogue.h"
#include "NXTDialogueRules.h"

namespace NXTDialogue
{
static TSharedPtr<FJsonObject> Object(const TSharedPtr<FJsonObject>& Parent,const FString& Key)
{const TSharedPtr<FJsonObject>* Result=nullptr;return Parent&&Parent->TryGetObjectField(Key,Result)?*Result:nullptr;}
bool TryRender(const TSharedPtr<FJsonObject>& Root,const FNXTProfile& Profile,const FString& MapId,int32 ObjectId,FString& Out)
{
 Out.Reset();const auto Entry=Object(Object(Object(Root,TEXT("npcDialogue")),TEXT("entries")),MapId+TEXT(":")+FString::FromInt(ObjectId));
 if(!Entry)return false;
 FString Region,Ignored;if(!MapId.Split(TEXT("_"),&Region,&Ignored))return false;
 FString SourceRegion=Region,Message;if(Entry->HasField(TEXT("sourceRegion"))&&!Entry->TryGetStringField(TEXT("sourceRegion"),SourceRegion))return false;
 if(!NXTDialogueRules::EntryAllowed(TCHAR_TO_UTF8(*MapId),TCHAR_TO_UTF8(*SourceRegion))||!Entry->TryGetStringField(TEXT("message"),Message))return false;
 NXTDialogueRules::Context Context;Context.Player=TCHAR_TO_UTF8(*Profile.DisplayName);Context.Region=TCHAR_TO_UTF8(*Region);
 Context.TradeContext=Message.Contains(TEXT("trade"),ESearchCase::IgnoreCase)||Message.Contains(TEXT("looking for the pokémon"),ESearchCase::IgnoreCase)||Message.Contains(TEXT("looking for the pokemon"),ESearchCase::IgnoreCase);
 const auto Species=Object(Root,TEXT("species"));
 for(int32 I=0;I<FMath::Min(Profile.Party.Num(),6);++I){FString Name;const auto Definition=Object(Species,Profile.Party[I].Species);if(Definition&&Definition->TryGetStringField(TEXT("name"),Name))Context.PartyNames[I]=TCHAR_TO_UTF8(*Name);}
 std::string Result;if(!NXTDialogueRules::Render(TCHAR_TO_UTF8(*Message),Context,Result))return false;
 Out=UTF8_TO_TCHAR(Result.c_str());return true;
}
}
