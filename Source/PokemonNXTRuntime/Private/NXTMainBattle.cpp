#include "NXTMainWidget.h"
#include "NXTBattleLayout.h"
#include "NXTBattlePresentationWidget.h"
#include "NXTPlayerController.h"
#include "NXTWorldData.h"
#include "InputCoreTypes.h"
#include "NXTUIRules.h"
#include "Components/ButtonSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"

namespace NXTCommandDeck
{
const TCHAR* TypeName(int32 Type)
{
 static const TCHAR* Names[]={TEXT("Normal"),TEXT("Fighting"),TEXT("Flying"),TEXT("Poison"),
  TEXT("Ground"),TEXT("Rock"),TEXT("Bug"),TEXT("Ghost"),TEXT("Steel"),TEXT("???"),TEXT("Fire"),
  TEXT("Water"),TEXT("Grass"),TEXT("Electric"),TEXT("Psychic"),TEXT("Ice"),TEXT("Dragon"),
  TEXT("Dark"),TEXT("Fairy")};
 return Type>=0&&Type<static_cast<int32>(UE_ARRAY_COUNT(Names))?Names[Type]:TEXT("");
}

TSharedPtr<FJsonObject> Find(const TSharedPtr<FJsonObject>& Root,const FString& Key)
{
 const TSharedPtr<FJsonObject>* Value=nullptr;
 return Root&&Root->TryGetObjectField(Key,Value)?*Value:nullptr;
}
}

void UNXTMainWidget::BattleScreen(UCanvasPanel* Canvas,const FNXTBattleView& Battle,bool Playing)
{
 using namespace NXTUITheme;
 using namespace NXTBattleLayout;
 auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());
 auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();
 const auto& Mon=Battle.ActiveCreature;
 const bool Duel=Battle.Kind==TEXT("duel");
 const bool Ready=Battle.bActive&&!Playing&&!Battle.bWaiting;
 const FString Identity=Battle.BattleId+FString::Printf(TEXT("/%d/%d"),Battle.Turn,Battle.AudioRevision);
 // Do not retain move/party indices from the previous turn. A notice or
 // unrelated same-revision owner update, however, should leave the page open.
 if(Identity!=BattlePageId)
 {
  BattlePageId=Identity;
  BattlePage.Empty();
  SavedScrollOffset=0;
  bRestoreScroll=false;
 }
 if(!Ready&&BattlePage!=TEXT("log"))BattlePage.Empty();

 // Cover world input, including the letterbox margins on ultrawide displays.
 auto* Screen=WidgetTree->ConstructWidget<UBorder>();
 Screen->SetVisibility(Panel.IsEmpty()?ESlateVisibility::Visible:ESlateVisibility::HitTestInvisible);
 Screen->SetBrushColor(Hex(0x0B182B));
 Screen->SetPadding(FMargin(0));
 auto* Cover=Canvas->AddChildToCanvas(Screen);
 Cover->SetAnchors(FAnchors(0,0,1,1));
 Cover->SetOffsets(FMargin(0));
 Cover->SetZOrder(20);
 auto* Scaler=WidgetTree->ConstructWidget<UScaleBox>();
 Scaler->SetStretch(EStretch::ScaleToFit);
 Screen->AddChild(Scaler);
 auto* Frame=WidgetTree->ConstructWidget<USizeBox>();
 Frame->SetWidthOverride(1280);
 Frame->SetHeightOverride(720);
 auto* Center=CastChecked<UScaleBoxSlot>(Scaler->AddChild(Frame));
 Center->SetHorizontalAlignment(HAlign_Center);
 Center->SetVerticalAlignment(VAlign_Center);
 auto* Board=WidgetTree->ConstructWidget<UCanvasPanel>();
 Frame->AddChild(Board);
 Box(WidgetTree,Board,0,0,1280,720,Ink(),Ink());
 Box(WidgetTree,Board,20,14,7,28,Coral(),Ink(),3);
 const FString Title=Battle.bSafari?TEXT("SAFARI ZONE"):Duel?TEXT("TRAINER DUEL"):Battle.bWild?TEXT("WILD ENCOUNTER"):TEXT("TRAINER BATTLE");
 Label(WidgetTree,Board,Title,40,6,335,44,21,Ivory());
 FString Turn=FString::Printf(TEXT("TURN %02d"),Battle.Turn);
 if(!Battle.Weather.IsEmpty())Turn+=TEXT("   /   ")+Battle.Weather.ToUpper();
 if(!Battle.bWild)Turn+=FString::Printf(TEXT("   /   %d opponents left"),Battle.OpponentRemaining);
 Label(WidgetTree,Board,Turn,390,8,458,40,16,Sun(),HAlign_Center);
 auto Toolbar=[&](float X,const FString& TitleText,const FString& Action,const FString& Arg)
 {
  auto* Control=Button(Board,TitleText,Action,Arg);
  auto* Placement=CastChecked<UCanvasPanelSlot>(Control->Slot);
  Placement->SetPosition(FVector2D(X,7));
  Placement->SetSize(FVector2D(125,42));
 };
 Toolbar(865,BattlePage.IsEmpty()?TEXT("Log"):TEXT("Back"),TEXT("battle_page"),BattlePage.IsEmpty()?TEXT("log"):TEXT(""));
 Toolbar(1000,TEXT("Sound"),TEXT("panel"),TEXT("sound"));
 Toolbar(1135,TEXT("Menu"),TEXT("panel"),TEXT("menu"));
 BattlePresentation->RemoveFromParent();
 At(Board,BattlePresentation,0,56,1280,448);

 // Keep the stage, prompt, and navigation fixed. Only long item/party lists
 // and history scroll, independently of the battle artwork and HP cards.
 Box(WidgetTree,Board,0,504,1280,4,Sun(),Ink());
 Box(WidgetTree,Board,16,522,570,182,Ocean(),Hex(0x87A6BC),16,3);
 const bool Bag=BattlePage==TEXT("bag");
 const bool Fight=BattlePage==TEXT("fight")||BattlePage==TEXT("tera");
 const bool History=BattlePage==TEXT("log");
 const bool Pass=BattlePage.StartsWith(TEXT("pass/"))||BattlePage.StartsWith(TEXT("tera_pass/"));
 FString Prompt;
 if(History)Prompt=TEXT("Battle log");
 else if(!Battle.bActive)Prompt=TEXT("Battle complete");
 else if(Playing)Prompt=TEXT("Resolving turn…");
 else if(Battle.bWaiting)Prompt=TEXT("Waiting for the other trainer…");
 else if(Bag)Prompt=TEXT("Choose an item and target");
 else if(Pass)Prompt=TEXT("Pass to which Pokémon?");
 else if(BattlePage==TEXT("party"))Prompt=TEXT("Switch to which Pokémon?");
 else if(Fight)Prompt=BattlePage==TEXT("tera")?TEXT("Terastallize and attack"):TEXT("Choose a move");
 else if(Battle.bSafari)Prompt=TEXT("What will you do?");
 else Prompt=FString::Printf(TEXT("What will %s do?"),*CreatureName(Mon));
 Label(WidgetTree,Board,Prompt,38,534,522,41,22,Sun());
 auto* Messages=WidgetTree->ConstructWidget<UScrollBox>();
 const bool TeraToggle=Ready&&Fight&&Battle.bCanTera;
 At(Board,Messages,38,580,524,TeraToggle?54:108);
 auto* Lines=WidgetTree->ConstructWidget<UVerticalBox>();
 Messages->AddChild(Lines);
 if(Bag)
 {
  SelectTargets(Lines,true,false);
  if(!PC->GetStatus().IsEmpty())Text(Lines,PC->GetStatus(),14,Mist());
 }
 else
 {
  if(!Battle.Messages.IsEmpty())Text(Lines,Battle.Messages.Last(),17,Ivory());
  if(!PC->GetStatus().IsEmpty()&&(Battle.Messages.IsEmpty()||PC->GetStatus()!=Battle.Messages.Last()))
   Text(Lines,PC->GetStatus(),15,Mist());
  if(PC->GetStatus().IsEmpty()&&Battle.Messages.IsEmpty())
   Text(Lines,Battle.bSafari?TEXT("Catch a Pokémon before it flees."):TEXT("Choose a command to continue."),17,Ivory());
 }
 if(TeraToggle)
 {
  const bool Tera=BattlePage==TEXT("tera");
  auto* Toggle=Button(Board,Tera?TEXT("Use a regular move"):TEXT("Terastallize"),TEXT("battle_page"),Tera?TEXT("fight"):TEXT("tera"));
  auto* Placement=CastChecked<UCanvasPanelSlot>(Toggle->Slot);
  Placement->SetPosition(FVector2D(38,640));
  Placement->SetSize(FVector2D(520,46));
 }
 auto* Options=WidgetTree->ConstructWidget<UScrollBox>();
 ActiveScroll=Options;
 At(Board,Options,598,518,670,192);
 if(History)
 {
  auto* Log=WidgetTree->ConstructWidget<UVerticalBox>();
  Options->AddChild(Log);
  if(Battle.Messages.IsEmpty())Text(Log,TEXT("No battle messages yet."),17,Mist());
  for(int32 I=Battle.Messages.Num()-1;I>=0;--I)Text(Log,Battle.Messages[I],16,I==Battle.Messages.Num()-1?Sun():Ivory());
  return;
 }
 auto* Grid=WidgetTree->ConstructWidget<UUniformGridPanel>();
 BattleGrid=Grid;
 Grid->SetSlotPadding(FMargin(5,5));
 Grid->SetMinDesiredSlotHeight(80);
 Options->AddChild(Grid);
 int32 Count=0;
 auto Choice=[&](const FString& Caption,const FString& Hint,const FString& Action,const FString& Arg,
                 FLinearColor Accent,bool Available=true)
 {
  auto* Key=WidgetTree->ConstructWidget<UNXTActionButton>();
  Key->OwnerScreen=this;
  Key->Action=Action;
  Key->Argument=Arg;
  Key->OnClicked.AddDynamic(Key,&UNXTActionButton::Pressed);
  Key->SetStyle(Buttons(Ocean(),Hex(0x315A79),Hex(0x102337),Accent));
  Key->SetBackgroundColor(FLinearColor::White);
  Key->SetIsEnabled(Ready&&Available);
  auto* Cell=Grid->AddChildToUniformGrid(Key,Count/2,Count%2);
  Cell->SetHorizontalAlignment(HAlign_Fill);
  Cell->SetVerticalAlignment(VAlign_Fill);
  ++Count;
  auto* Stack=WidgetTree->ConstructWidget<UVerticalBox>();
  auto* Interior=CastChecked<UButtonSlot>(Key->AddChild(Stack));
  Interior->SetPadding(FMargin(12,4));
  Interior->SetHorizontalAlignment(HAlign_Fill);
  Interior->SetVerticalAlignment(VAlign_Center);
  auto Line=[&](const FString& Value,int32 Points,FLinearColor Tint)
  {
   auto* Fit=WidgetTree->ConstructWidget<UScaleBox>();
   Fit->SetStretch(EStretch::ScaleToFit);
   Fit->SetStretchDirection(EStretchDirection::DownOnly);
   Stack->AddChildToVerticalBox(Fit);
   auto* Word=WidgetTree->ConstructWidget<UTextBlock>();
   Word->SetText(FText::FromString(Value));
   Word->SetColorAndOpacity(Tint);
   auto Font=Word->GetFont();
   Font.Size=Points;
   Font.TypefaceFontName=FName(TEXT("Bold"));
   Word->SetFont(Font);
   auto* Position=CastChecked<UScaleBoxSlot>(Fit->AddChild(Word));
   Position->SetHorizontalAlignment(HAlign_Center);
   Position->SetVerticalAlignment(VAlign_Center);
  };
  Line(Caption,20,Ivory());
  Line(Hint,13,Accent);
 };

 if(Battle.bSafari)
 {
  Choice(TEXT("Safari Ball"),FString::Printf(TEXT("%d remaining"),Battle.SafariBalls),TEXT("capture"),TEXT("fr_safariball"),Sun(),Battle.SafariBalls>0);
  Choice(TEXT("Bait"),TEXT("Offer food"),TEXT("bait"),TEXT(""),Mint());
  Choice(TEXT("Rock"),TEXT("Throw a rock"),TEXT("rock"),TEXT(""),Hex(0xFF918C));
 }
 else if(Fight)
 {
  const auto Moves=NXTCommandDeck::Find(Data?Data->Root:nullptr,TEXT("moves"));
  const bool Tera=BattlePage==TEXT("tera")&&Battle.bCanTera;
  for(int32 I=0;I<Mon.Moves.Num();++I)
  {
   FString Move=FString::FromInt(Mon.Moves[I]);
   const auto Definition=NXTCommandDeck::Find(Moves,Move);
   int32 Effect=-1,Type=-1;
   if(Definition)
   {
    Definition->TryGetStringField(TEXT("name"),Move);
    Definition->TryGetNumberField(TEXT("effect"),Effect);
    Definition->TryGetNumberField(TEXT("type"),Type);
   }
   const int32 PP=Mon.PP.IsValidIndex(I)?Mon.PP[I]:0;
   const FString Info=FString::Printf(TEXT("%s   /   %d PP"),NXTCommandDeck::TypeName(Type),PP);
   FString Arg=FString::FromInt(I);
   FString Command=Tera?TEXT("tera_move"):TEXT("move");
   if(Effect==127)
   {
    Command=TEXT("battle_page");
    Arg=(Tera?TEXT("tera_pass/"):TEXT("pass/"))+Arg;
   }
   Choice(Move,Info,Command,Arg,Tera?Sun():Mint(),Battle.UsableMoves.Contains(I));
  }
  if(Battle.UsableMoves.IsEmpty())Choice(TEXT("Struggle"),TEXT("No usable moves"),TEXT("move"),TEXT("struggle"),Sun());
 }
 else if(Pass||BattlePage==TEXT("party"))
 {
  const bool Tera=BattlePage.StartsWith(TEXT("tera_pass/"));
  const FString MoveIndex=BattlePage.RightChop(Tera?10:5);
  for(int32 I=0;I<Battle.Party.Num();++I)
  {
   const auto& Ally=Battle.Party[I];
   const bool Current=I==Battle.ActivePartyIndex;
   const FString Info=FString::Printf(TEXT("Lv. %d   /   %d of %d HP%s"),Ally.Level,Ally.HP,Ally.MaxHP,Current?TEXT("   /   Active"):TEXT(""));
   const FString Arg=(Pass?MoveIndex+TEXT(":"):FString())+FString::FromInt(I);
   Choice(CreatureName(Ally),Info,Pass?(Tera?TEXT("tera_move"):TEXT("move")):TEXT("switch"),Arg,Mint(),!Current&&Ally.HP>0);
  }
  // A no-target Baton Pass is still a legal command in the source engine.
  if(Pass)Choice(TEXT("Baton Pass"),TEXT("Automatic target"),Tera?TEXT("tera_move"):TEXT("move"),MoveIndex,Sun());
 }
 else if(Bag&&!Duel)
 {
  const auto Items=NXTCommandDeck::Find(Data?Data->Root:nullptr,TEXT("items"));
  TArray<FString> Keys;
  PC->GetView().Bag.GetKeys(Keys);
  Keys.Sort();
  // Show capture items first in wild encounters, then ordinary battle items.
  for(int32 Group=0;Group<2;++Group)for(const auto& Id:Keys)
  {
   const int32 Amount=PC->GetView().Bag.FindRef(Id);
   const auto Item=NXTCommandDeck::Find(Items,Id);
   const auto Mechanics=NXTCommandDeck::Find(Item,TEXT("mechanics"));
   if(Amount<=0||!Mechanics)continue;
   FString Effect,Name=Id;
   bool Usable=false,SafariOnly=false;
   Item->TryGetStringField(TEXT("name"),Name);
   Mechanics->TryGetStringField(TEXT("effect"),Effect);
   Mechanics->TryGetBoolField(TEXT("battle"),Usable);
   Mechanics->TryGetBoolField(TEXT("safariOnly"),SafariOnly);
   const bool Capture=Effect==TEXT("capture");
   if((Group==0)!=Capture||SafariOnly||Effect==TEXT("tera")||(Capture?!Battle.bWild:!Usable))continue;
   Choice(Name,FString::Printf(TEXT("%s  /  × %d"),Capture?TEXT("Throw"):TEXT("Use"),Amount),Capture?TEXT("capture"):TEXT("item"),Id,Capture?Sun():Mint());
  }
  if(Count==0)Choice(TEXT("Bag empty"),TEXT("No eligible items"),TEXT(""),TEXT(""),Mist(),false);
 }
 else
 {
  Choice(TEXT("FIGHT"),TEXT("Choose a move"),TEXT("battle_page"),TEXT("fight"),Hex(0xFF918C));
  Choice(TEXT("BAG"),Duel?TEXT("Unavailable in duels"):TEXT("Use an item"),TEXT("battle_page"),TEXT("bag"),Sun(),!Duel);
  int32 Healthy=0;
  for(const auto& Ally:Battle.Party)if(Ally.HP>0)++Healthy;
  Choice(TEXT("POKÉMON"),FString::Printf(TEXT("%d of %d ready"),Healthy,Battle.Party.Num()),TEXT("battle_page"),TEXT("party"),Mint());
 }
 if(BattlePage.IsEmpty())
  Choice(Duel?TEXT("CONCEDE"):TEXT("RUN"),Battle.bCanRun?(Duel?TEXT("Leave the duel"):TEXT("Try to escape")):TEXT("Cannot escape"),TEXT("run"),TEXT(""),Hex(0x95C9FF),Battle.bCanRun);
}

bool UNXTMainWidget::HasBattleScreen() const
{
 return (BattlePresentation&&BattlePresentation->IsAnimating())||!BattlePageId.IsEmpty();
}

void UNXTMainWidget::HandleBattleKeys()
{
 auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());
 if(!PC||!Panel.IsEmpty()||!PC->GetBattle().bActive||PC->GetBattle().bWaiting||
    !BattleGrid||!ActiveScroll||!BattlePresentation||BattlePresentation->IsAnimating())return;
 const int32 Count=BattleGrid->GetChildrenCount();
 auto ChoiceAt=[&](int32 Index)->UNXTActionButton*
 {
  return Index>=0&&Index<Count?Cast<UNXTActionButton>(BattleGrid->GetChildAt(Index)):nullptr;
 };
 const int32 DX=PC->WasInputKeyJustPressed(EKeys::Left)?-1:PC->WasInputKeyJustPressed(EKeys::Right)?1:0;
 const int32 DY=PC->WasInputKeyJustPressed(EKeys::Up)?-1:PC->WasInputKeyJustPressed(EKeys::Down)?1:0;
 const bool Confirm=PC->WasInputKeyJustPressed(EKeys::Enter)||PC->WasInputKeyJustPressed(EKeys::SpaceBar);
 if(!DX&&!DY&&!Confirm)return;
 auto* Old=ChoiceAt(BattleCursor);
 // Never execute a command that has not first been highlighted. This also
 // prevents a key carried over from chat from choosing a move on a new turn.
 if(Confirm&&!DX&&!DY&&Old&&Old->GetIsEnabled()){Old->Pressed();return;}
 const int32 Next=NXTUIRules::BattleSelection(BattleCursor,Count,DX,DY,[&](int32 I)
 {
  const auto* Key=ChoiceAt(I);return Key&&Key->GetIsEnabled();
 });
 auto* Selected=ChoiceAt(Next);
 if(!Selected||Selected==Old)return;
 if(Old){auto Style=Old->GetStyle();Style.Normal=BattleCursorBrush;Old->SetStyle(Style);}
 BattleCursor=Next;
 auto Style=Selected->GetStyle();BattleCursorBrush=Style.Normal;
 Style.Normal=NXTUITheme::Round(NXTUITheme::Hex(0x315A79),NXTUITheme::Sun(),8.f,4.f);
 Selected->SetStyle(Style);
 ActiveScroll->ScrollWidgetIntoView(Selected,false,EDescendantScrollDestination::IntoView,3.f);
}
