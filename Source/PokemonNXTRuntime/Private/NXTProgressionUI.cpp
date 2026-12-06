#include "NXTMainWidget.h"
#include "NXTPlayerController.h"
#include "NXTGameplayMath.h"
#include "NXTUIRules.h"
#include "NXTUITheme.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "NXTWorldData.h"
#include "NXTAudioSubsystem.h"
#include "Engine/GameInstance.h"
#include "Blueprint/WidgetTree.h"
#include "Components/VerticalBox.h"
#include "Components/HorizontalBox.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/DateTime.h"

namespace
{
// Journal, activity and inspection use the same frame as the field HUD.
UVerticalBox* RecordCard(UWidgetTree* Tree,UPanelWidget* Parent,FLinearColor Accent)
{
 auto* Frame=Tree->ConstructWidget<UBorder>();
 NXTUITheme::Plate(Frame,NXTUITheme::Ocean(),Accent,11.f,1.5f);
 Frame->SetPadding(FMargin(14,10));
 if(auto* RowSlot=Cast<UVerticalBoxSlot>(Parent->AddChild(Frame)))RowSlot->SetPadding(FMargin(0,4));
 auto* Body=Tree->ConstructWidget<UVerticalBox>();Frame->AddChild(Body);
 return Body;
}
void ProgressLine(UWidgetTree* Tree,UPanelWidget* Parent,float Value,FLinearColor Fill)
{
 auto* Meter=Tree->ConstructWidget<UProgressBar>();
 Meter->SetWidgetStyle(NXTUITheme::Meter());
 Meter->SetPercent(FMath::Clamp(Value,0.f,1.f));Meter->SetFillColorAndOpacity(Fill);
 auto* Track=Tree->ConstructWidget<USizeBox>();Track->SetHeightOverride(10);Track->AddChild(Meter);
 if(auto* RowSlot=Cast<UVerticalBoxSlot>(Parent->AddChild(Track)))RowSlot->SetPadding(FMargin(0,4,0,7));
}
using J=TSharedPtr<FJsonObject>;
J Object(const J& O,const FString& Key){const J* V=nullptr;return O&&O->TryGetObjectField(Key,V)?*V:nullptr;}
const TArray<TSharedPtr<FJsonValue>>& Array(const J& O,const FString& Key){static const TArray<TSharedPtr<FJsonValue>> Empty;const TArray<TSharedPtr<FJsonValue>>* V=nullptr;return O&&O->TryGetArrayField(Key,V)?*V:Empty;}
FString String(const J& O,const FString& Key,const FString& Default=FString()){FString V;return O&&O->TryGetStringField(Key,V)?V:Default;}
int32 Number(const J& O,const FString& Key,int32 Default=0){double V=0;return O&&O->TryGetNumberField(Key,V)?int32(V):Default;}
bool Boolean(const J& O,const FString& Key,bool Default=false){bool V=false;return O&&O->TryGetBoolField(Key,V)?V:Default;}
FString StatusName(NXTUIRules::LearnsetStatus Status)
{
 switch(Status){case NXTUIRules::LearnsetStatus::Known:return TEXT("Known");case NXTUIRules::LearnsetStatus::Pending:return TEXT("Pending choice");case NXTUIRules::LearnsetStatus::Upcoming:return TEXT("Upcoming");case NXTUIRules::LearnsetStatus::Reminder:return TEXT("Move Reminder");default:return TEXT("Reached");}
}
}

void UNXTMainWidget::PokemonProgression(UPanelWidget* Box,const FNXTCreature& C)
{
 const auto Root=GetGameInstance()->GetSubsystem<UNXTWorldData>()->Root;
 const auto Species=Object(Object(Root,TEXT("species")),C.Species),Moves=Object(Root,TEXT("moves"));
 const int32 Growth=Number(Species,TEXT("growth")),Level=FMath::Clamp(C.Level,1,100);
 const int32 Start=NXTMath::GrowthExperience(Level,Growth),Next=NXTMath::GrowthExperience(FMath::Min(100,Level+1),Growth);
 Text(Box,Level>=100?FString::Printf(TEXT("EXP %d · Maximum level"),C.Experience):FString::Printf(TEXT("EXP %d · Next level %d · %d EXP remaining"),C.Experience,Next,FMath::Max(0,Next-C.Experience)),14);
 ProgressLine(WidgetTree,Box,static_cast<float>(NXTUIRules::ExperienceProgress(C.Experience,Start,Next,Level)),NXTUITheme::Hex(0x65CDFF));
 Button(Box,ExpandedCreatureId==C.Id?TEXT("Hide full learnset"):TEXT("View full learnset"),TEXT("pokemon_details"),C.Id);
 if(ExpandedCreatureId!=C.Id)return;
 struct FMoveRow{int32 Level,Move;FString Name;NXTUIRules::LearnsetStatus Status;};TArray<FMoveRow> Rows;
 for(const auto& V:Array(Species,TEXT("learnset")))
 {
  if(!V.IsValid()||V->Type!=EJson::Array)continue;const auto& Pair=V->AsArray();if(Pair.Num()!=2||Pair[0]->Type!=EJson::Number||Pair[1]->Type!=EJson::Number)continue;
  const int32 At=int32(Pair[0]->AsNumber()),Id=int32(Pair[1]->AsNumber());const auto Move=Object(Moves,FString::FromInt(Id));if(At<1||At>100||Id<1||Id>65535||!Move)continue;
  const bool Known=C.Moves.Contains(Id),Pending=C.PendingMoves.Contains(Id),Reminder=At<=Level&&!Known&&!Pending;
  Rows.Add({At,Id,String(Move,TEXT("name")),NXTUIRules::MoveStatus(Known,Pending,At,Level,Reminder)});
 }
 Rows.StableSort([](const FMoveRow& A,const FMoveRow& B){return A.Level<B.Level;});
 const auto* NextMove=Rows.FindByPredicate([](const FMoveRow& R){return R.Status==NXTUIRules::LearnsetStatus::Upcoming;});
 Text(Box,TEXT("LEVEL-UP MOVES"),17,FLinearColor(.98f,.84f,.46f));
 if(NextMove)Text(Box,FString::Printf(TEXT("Next move: %s at Lv.%d"),*NextMove->Name,NextMove->Level),14);
 else Text(Box,Rows.ContainsByPredicate([&](const FMoveRow& R){return R.Level>Level;})?TEXT("All upcoming moves are already known or awaiting a choice."):TEXT("No more level-up moves for this form."),14);
 Text(Box,TEXT("Levels apply to this Pokémon’s current form. Evolution can change its learnset."),12);
 if(!C.PendingMoves.IsEmpty())Text(Box,FString::Printf(TEXT("%d pending move choice%s. Resolve the first choice below to continue."),C.PendingMoves.Num(),C.PendingMoves.Num()==1?TEXT(""):TEXT("s")),13,FLinearColor(.98f,.77f,.28f));
 LearnsetPage=FMath::Clamp(LearnsetPage,0,FMath::Max(0,(Rows.Num()-1)/12));
 for(int32 I=LearnsetPage*12;I<FMath::Min(Rows.Num(),LearnsetPage*12+12);++I)
 {
  const auto& Row=Rows[I];
  auto* Line=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Line);
  auto* MoveLabel=Text(Line,FString::Printf(TEXT("Lv. %d   %s"),Row.Level,*Row.Name),15);
  CastChecked<UHorizontalBoxSlot>(MoveLabel->Slot)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
  const auto Accent=Row.Status==NXTUIRules::LearnsetStatus::Known?NXTUITheme::Mint():
                    Row.Status==NXTUIRules::LearnsetStatus::Pending?NXTUITheme::Sun():NXTUITheme::Mist();
  auto* Label=Text(Line,StatusName(Row.Status),13,Accent);
  Label->SetJustification(ETextJustify::Right);
  CastChecked<UHorizontalBoxSlot>(Label->Slot)->SetVerticalAlignment(VAlign_Center);
 }
 if(Rows.IsEmpty())Text(Box,TEXT("This form has no published level-up moves."),14);
 else Text(Box,FString::Printf(TEXT("Learnset page %d / %d"),LearnsetPage+1,FMath::DivideAndRoundUp(Rows.Num(),12)),12);
 auto* Pages=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Pages);
 if(LearnsetPage>0)Button(Pages,TEXT("Earlier moves"),TEXT("learnset_page"),FString::FromInt(LearnsetPage-1));
 if((LearnsetPage+1)*12<Rows.Num())Button(Pages,TEXT("Later moves"),TEXT("learnset_page"),FString::FromInt(LearnsetPage+1));
 Text(Box,C.PendingMoves.IsEmpty()?TEXT("Forgotten earned moves can be recovered using the reminder controls below."):TEXT("Finish pending choices before using the Move Reminder."),12);
}

void UNXTMainWidget::JournalPanel(UPanelWidget* Box)
{
 auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());J Journal;
 FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(PC->GetJournalState()),Journal);
 Text(Box,TEXT("ADVENTURE JOURNAL"),26,FLinearColor(.98f,.77f,.28f));
 Text(Box,TEXT("Track your Gym badges, field licences and rewards across Kanto and Johto."),14);
 Button(Box,TEXT("Refresh adventure record"),TEXT("journal_refresh"));
 if(!Journal){Text(Box,TEXT("Loading your adventure record…"),15);return;}
 int32 Earned=0,Total=0;for(const auto& V:Array(Journal,TEXT("regions")))for(const auto& B:Array(V->AsObject(),TEXT("badges"))){++Total;Earned+=Boolean(B->AsObject(),TEXT("earned"));}
 auto* Overview=RecordCard(WidgetTree,Box,NXTUITheme::Sun());
 Text(Overview,FString::Printf(TEXT("%d / %d   GYM BADGES"),Earned,Total),18,NXTUITheme::Sun());
 ProgressLine(WidgetTree,Overview,float(Earned)/FMath::Max(1,Total),NXTUITheme::Sun());
 Text(Overview,FString::Printf(TEXT("%d trainers defeated   ·   %d places visited"),Number(Object(Journal,TEXT("trainers")),TEXT("count")),Number(Journal,TEXT("visitedCount"))),14);
 Text(Overview,FString::Printf(TEXT("%d seen   ·   %d caught   ·   %d in storage"),Number(Journal,TEXT("seenCount")),Number(Journal,TEXT("caughtCount")),Number(Journal,TEXT("stored"))),14);
 for(const auto& V:Array(Journal,TEXT("regions")))
 {
  const auto Region=V->AsObject();
  auto* RegionCard=RecordCard(WidgetTree,Box,NXTUITheme::Edge());
  Text(RegionCard,String(Region,TEXT("name")),21,NXTUITheme::Ivory());
  auto* Seals=WidgetTree->ConstructWidget<UHorizontalBox>();RegionCard->AddChild(Seals);
  for(const auto& B:Array(Region,TEXT("badges")))
  {
   const auto Badge=B->AsObject();const bool Has=Boolean(Badge,TEXT("earned"));
   const auto Col=Has?NXTUITheme::Sun():NXTUITheme::Edge();
   auto* Seal=WidgetTree->ConstructWidget<UBorder>();
   NXTUITheme::Plate(Seal,Has?Col:NXTUITheme::Ink(),Col,15.f,1.5f);
   Seal->SetPadding(FMargin(1,4));
   auto* SealSlot=Seals->AddChildToHorizontalBox(Seal);SealSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
   SealSlot->SetPadding(FMargin(2,4,2,7));
   auto* Digit=Text(Seal,FString::FromInt(Number(Badge,TEXT("order"))),14,Has?NXTUITheme::Ink():NXTUITheme::Mist());
   Digit->SetJustification(ETextJustify::Center);
   Seal->SetToolTipText(FText::FromString(String(Badge,TEXT("name"))+TEXT(" · ")+String(Badge,TEXT("leader"))+(Has?TEXT(" · Earned"):TEXT(" · Not earned"))));
  }
  for(const auto& B:Array(Region,TEXT("badges")))
  {
   const auto Badge=B->AsObject();const bool Has=Boolean(Badge,TEXT("earned"));
   Text(RegionCard,FString::Printf(TEXT("%02d   %s   ·   %s%s"),Number(Badge,TEXT("order")),*String(Badge,TEXT("name")),*String(Badge,TEXT("leader")),Has?TEXT("   /   Earned"):TEXT("")),14,Has?NXTUITheme::Mint():NXTUITheme::Mist());
  }
  const auto Next=Object(Region,TEXT("nextGym"));
  Text(RegionCard,Next?TEXT("Next up   /   ")+String(Next,TEXT("name"))+TEXT(" · ")+String(Next,TEXT("leader")):TEXT("All regional Gym badges earned!"),15,NXTUITheme::Sun());
 }
 auto Licence=[&](const FString& Key,const FString& Kind)
 {
  Text(Box,Kind+TEXT(" · REGIONAL LICENCES"),19,FLinearColor(.98f,.84f,.46f));
  for(const auto& V:Array(Journal,Key))
  {
   const auto Row=V->AsObject();const bool Unlocked=Boolean(Row,TEXT("unlocked"));FString Region=String(Row,TEXT("region"));if(!Region.IsEmpty())Region[0]=FChar::ToUpper(Region[0]);
   Text(Box,Region+TEXT(" · ")+(Unlocked?TEXT("UNLOCKED"):TEXT("LOCKED")),16,Unlocked?FLinearColor(.32f,.88f,.64f):FLinearColor(.65f,.74f,.83f));
   Text(Box,Unlocked?(Kind==TEXT("Surf")?TEXT("Bring a Water-type partner to a legal shoreline. No HM move is required."):TEXT("Interact with small Cut trees in this region. Cleared paths stay personal to your trainer.")):TEXT("Defeat ")+String(Row,TEXT("leader"))+TEXT(" in ")+String(Row,TEXT("city"))+TEXT(" and earn the ")+String(Row,TEXT("badgeName"))+TEXT("."),14);
  }
 };
 Licence(TEXT("surfLicences"),TEXT("Surf"));Licence(TEXT("fieldMoves"),TEXT("Cut"));
 if(!Array(Journal,TEXT("story")).IsEmpty())Text(Box,TEXT("STORY PROGRESS"),19,FLinearColor(.98f,.84f,.46f));
 for(const auto& V:Array(Journal,TEXT("story")))
 {
  const auto Row=V->AsObject();const bool Cleared=Boolean(Row,TEXT("cleared")),Ready=Boolean(Row,TEXT("ready")),Badge=Boolean(Row,TEXT("badgeEarned"));
  auto* EntryCard=RecordCard(WidgetTree,Box,Cleared?NXTUITheme::Mint():NXTUITheme::Edge());
  Text(EntryCard,String(Row,TEXT("title")),17);Text(EntryCard,Cleared?TEXT("PATH CLEARED"):Ready?TEXT("READY"):Badge?TEXT("KEY ITEM NEEDED"):TEXT("LOCKED"),13,Cleared||Ready?FLinearColor(.32f,.88f,.64f):FLinearColor(.98f,.77f,.28f));
  FString Detail=String(Row,TEXT("description"));if(!Detail.IsEmpty())Text(EntryCard,Detail,14);
  if(Cleared)Text(EntryCard,TEXT("This obstacle is cleared for your trainer."),14);
  else if(Ready)Text(EntryCard,TEXT("Use ")+String(Row,TEXT("itemName"))+TEXT(" at the story obstacle."),14);
  else if(Badge)Text(EntryCard,TEXT("Obtain ")+String(Row,TEXT("itemName"))+TEXT(" and return to the obstacle."),14);
  else Text(EntryCard,TEXT("Defeat ")+String(Row,TEXT("leader"))+TEXT(" in ")+String(Row,TEXT("city"))+TEXT(" and earn the ")+String(Row,TEXT("requiredBadgeName"))+TEXT("."),14);
 }
 Text(Box,TEXT("ADVENTURE GOALS"),21,FLinearColor(.98f,.84f,.46f));const auto Items=Object(GetGameInstance()->GetSubsystem<UNXTWorldData>()->Root,TEXT("items"));
 for(const auto& V:Array(Journal,TEXT("goals")))
 {
  const auto Goal=V->AsObject(),Reward=Object(Goal,TEXT("reward"));const bool Claimed=Boolean(Goal,TEXT("claimed")),Complete=Boolean(Goal,TEXT("complete"));const int32 Target=FMath::Max(1,Number(Goal,TEXT("target"))),Current=FMath::Clamp(Number(Goal,TEXT("current")),0,Target);
  auto* EntryCard=RecordCard(WidgetTree,Box,Claimed?NXTUITheme::Mint():Complete?NXTUITheme::Sun():NXTUITheme::Edge());
  Text(EntryCard,String(Goal,TEXT("title")),18,FLinearColor(.98f,.84f,.46f));Text(EntryCard,String(Goal,TEXT("description")),14);
  Text(EntryCard,Claimed?TEXT("REWARD CLAIMED"):FString::Printf(TEXT("%d / %d%s"),Current,Target,Complete?TEXT(" · Complete"):TEXT("")),13,Claimed?FLinearColor(.32f,.88f,.64f):FLinearColor(.82f,.88f,.96f));
  ProgressLine(WidgetTree,EntryCard,float(Current)/Target,Claimed?NXTUITheme::Mint():NXTUITheme::Sun());
  TArray<FString> Rewards;if(Number(Reward,TEXT("money"))>0)Rewards.Add(FString::Printf(TEXT("$%d"),Number(Reward,TEXT("money"))));const auto RewardItems=Object(Reward,TEXT("items"));if(RewardItems){TArray<FString> Keys;for(const auto& Pair:RewardItems->Values)Keys.Add(FString(*Pair.Key));Keys.Sort();for(const auto& Key:Keys)Rewards.Add(String(Object(Items,Key),TEXT("name"),Key)+TEXT(" × ")+FString::FromInt(Number(RewardItems,Key)));}
  Text(EntryCard,Rewards.IsEmpty()?TEXT("Adventure milestone"):TEXT("Reward: ")+FString::Join(Rewards,TEXT(" · ")),13);
  Button(EntryCard,Claimed?TEXT("Reward collected"):Complete?TEXT("Claim reward"):TEXT("In progress"),TEXT("field_claim"),String(Goal,TEXT("id")))->SetIsEnabled(Complete&&!Claimed);
 }
 TArray<FString> Unlocks;for(const auto& V:Array(Journal,TEXT("unlocks"))){FString Label=V->AsString();Label.ReplaceInline(TEXT("_"),TEXT(" "));Unlocks.Add(Label);}
 if(!Unlocks.IsEmpty()){Text(Box,TEXT("EXPLORATION UNLOCKS"),18,FLinearColor(.98f,.84f,.46f));Text(Box,FString::Join(Unlocks,TEXT(" · ")),14);}
 Button(Box,TEXT("Open field actions"),TEXT("panel"),TEXT("field"));
}

void UNXTMainWidget::ActivityPanel(UPanelWidget* Box)
{
 const auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());const auto& Page=PC->GetRivalActivityPage();
 Text(Box,TEXT("RIVAL ACTIVITY"),24,FLinearColor(.98f,.77f,.28f));
 auto* Tabs=WidgetTree->ConstructWidget<UWrapBox>();Box->AddChild(Tabs);Button(Tabs,TEXT("Players & rivals"),TEXT("ranked_view"),TEXT("mixed"));Button(Tabs,TEXT("Personal rivalries"),TEXT("ranked_view"),TEXT("personal"));Button(Tabs,TEXT("Activity"),TEXT("ranked_view"),TEXT("activity"));
 Text(Box,TEXT("Recent world activity. The newest page refreshes every three seconds while open. New events replace the oldest entries."),14);
 for(const auto& Entry:Page.Entries)
 {
  auto* EntryCard=RecordCard(WidgetTree,Box,NXTUITheme::Edge());
  Text(EntryCard,Entry.Name,18,FLinearColor(.98f,.84f,.46f));Text(EntryCard,Entry.Summary,15);
  Text(EntryCard,FDateTime::FromUnixTimestamp(Entry.UnixSeconds).ToString(TEXT("%Y-%m-%d %H:%M UTC")),12);
  if(Entry.RatingBefore!=Entry.RatingAfter)Text(EntryCard,FString::Printf(TEXT("Rating %+d · %d → %d"),Entry.RatingAfter-Entry.RatingBefore,Entry.RatingBefore,Entry.RatingAfter),14,Entry.RatingAfter>=Entry.RatingBefore?FLinearColor(.32f,.88f,.64f):FLinearColor(.98f,.48f,.45f));
 }
 if(Page.Entries.IsEmpty())Text(Box,TEXT("Rival activity will appear as trainers explore and compete."),15);
 if(Page.Page>0)Button(Box,TEXT("Newer activity"),TEXT("activity_page"),FString::FromInt(Page.Page-1));if((Page.Page+1)*25<Page.Total)Button(Box,TEXT("Older activity"),TEXT("activity_page"),FString::FromInt(Page.Page+1));Button(Box,TEXT("Refresh activity"),TEXT("activity_page"),TEXT("0"));
}

void UNXTMainWidget::TrainerInspectionPanel(UPanelWidget* Box)
{
 const auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());Text(Box,TEXT("TRAINER"),24,FLinearColor(.98f,.77f,.28f));
 if(!Inspection.bValid){Text(Box,TEXT("That trainer is no longer available nearby."),15);return;}
 auto* EntryCard=RecordCard(WidgetTree,Box,Inspection.bRival?NXTUITheme::Sun():NXTUITheme::Mint());
  Text(EntryCard,Inspection.Name,22);Text(EntryCard,Inspection.bRival?TEXT("Persistent rival trainer"):TEXT("Player trainer"),14);
 Text(EntryCard,Inspection.bBusy?TEXT("Currently busy"):TEXT("Available when nearby"),14);
 if(!Inspection.Species.IsEmpty())
 {
  FNXTCreature Lead;Lead.Species=Inspection.Species;Lead.Variety=Inspection.Variety;Lead.Level=Inspection.Level;CreatureImage(EntryCard,Lead,144);
  Text(EntryCard,TEXT("FIRST PARTNER"),16,FLinearColor(.98f,.84f,.46f));Text(EntryCard,CreatureName(Lead)+TEXT(" · ")+Lead.Variety+FString::Printf(TEXT(" · Lv.%d"),Lead.Level),19);
  Button(Box,TEXT("Play partner cry"),TEXT("dex_cry"),Lead.Species);
 }
 else Text(Box,TEXT("No first partner is visible."),15);
 const bool SameMap=PC->GetView().MapId==Inspection.MapId;
 if(Inspection.bRival)Button(Box,TEXT("Challenge rival"),TEXT("rival"),FString::FromInt(Inspection.RivalId))->SetIsEnabled(SameMap&&!Inspection.bBusy&&Inspection.RivalId>0);
 else if(Inspection.Name!=PC->GetView().DisplayName)
 {Button(Box,TEXT("Invite to trade"),TEXT("invite_trade"),Inspection.Name)->SetIsEnabled(SameMap&&!Inspection.bBusy);Button(Box,TEXT("Challenge to duel"),TEXT("invite_duel"),Inspection.Name)->SetIsEnabled(SameMap&&!Inspection.bBusy);}
 Button(Box,TEXT("Refresh trainer"),Inspection.bRival?TEXT("inspect_rival"):TEXT("inspect_player"),Inspection.Name);
}
