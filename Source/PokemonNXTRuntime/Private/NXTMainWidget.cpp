#include "NXTMainWidget.h"
#include "NXTUITheme.h"
#include "NXTTrainerLabels.h"
#include "NXTChoice.h"
#include "Components/ButtonSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "NXTPlayerController.h"
#include "NXTPlayerPawn.h"
#include "NXTSessionService.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "NXTAccountStore.h"
#include "NXTAdminSubsystem.h"
#include "NXTBattlePresentationWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/VerticalBoxSlot.h"
#include "Input/Events.h"
#include "CoreGlobals.h"
#include "InputCoreTypes.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Components/UniformGridPanel.h"
#include "Components/HorizontalBox.h"
#include "Components/WrapBox.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Components/ComboBoxString.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/Slider.h"
#include "Styling/SlateTypes.h"
#include "Misc/DateTime.h"
#include "Engine/Texture2D.h"
#include "NXTGameplay.h"
#include "NXTUIRules.h"
#include "NXTTransport.h"
#include "NXTAudioSubsystem.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformApplicationMisc.h"
namespace
{
 // The same five-layer emblem scales from a HUD party slot to the title mural.
 // Keeping it in Slate means no extra material, texture or font dependency.
 USizeBox* NXTBall(UWidgetTree* Tree,float D,FLinearColor Red,FLinearColor White,FLinearColor Seam)
 {
  auto* Bounds=Tree->ConstructWidget<USizeBox>();
  Bounds->SetWidthOverride(D);Bounds->SetHeightOverride(D);
  Bounds->SetVisibility(ESlateVisibility::HitTestInvisible);
  auto* Art=Tree->ConstructWidget<UCanvasPanel>();Bounds->AddChild(Art);
  auto Layer=[&](float X,float Y,float W,float H,FLinearColor Paint,FVector4 Corners)
  {
   auto* Shape=Tree->ConstructWidget<UBorder>();
   Shape->SetBrush(FSlateRoundedBoxBrush(Paint,Corners,FLinearColor::Transparent,0.f,FVector2f(8,8)));
   auto* ShapeSlot=Art->AddChildToCanvas(Shape);
   ShapeSlot->SetPosition(FVector2D(X*D,Y*D));ShapeSlot->SetSize(FVector2D(W*D,H*D));
  };
  const float R=.42f*D;
  Layer(0,0,1,1,Seam,FVector4(.5f*D,.5f*D,.5f*D,.5f*D));
  Layer(.08f,.08f,.84f,.37f,Red,FVector4(R,R,0,0));
  Layer(.08f,.55f,.84f,.37f,White,FVector4(0,0,R,R));
  Layer(.29f,.29f,.42f,.42f,Seam,FVector4(D,D,D,D));
  Layer(.38f,.38f,.24f,.24f,White,FVector4(D,D,D,D));
  return Bounds;
 }
 // Shared insets separate individual partners, offers and field records in
 // long lists. Content stays in the owning scroll box for keyboard navigation.
 UVerticalBox* NXTInset(UWidgetTree* Tree,UPanelWidget* Parent,FLinearColor EdgeColor=NXTUITheme::Edge())
 {
  auto* Frame=Tree->ConstructWidget<UBorder>();
  NXTUITheme::Plate(Frame,NXTUITheme::Hex(0x1B3450),EdgeColor,11,1.5f);
  Frame->SetPadding(FMargin(13,10));
  if(auto* Cell=Cast<UVerticalBoxSlot>(Parent->AddChild(Frame)))Cell->SetPadding(FMargin(0,6));
  auto* Stack=Tree->ConstructWidget<UVerticalBox>();Frame->AddChild(Stack);
  return Stack;
 }
 UHorizontalBoxSlot* NXTCell(UHorizontalBox* Row,UWidget* Child,bool Fill,FMargin Pad=FMargin(0))
 {
  auto* Cell=Row->AddChildToHorizontalBox(Child);
  Cell->SetSize(FSlateChildSize(Fill?ESlateSizeRule::Fill:ESlateSizeRule::Automatic));
  Cell->SetPadding(Pad);Cell->SetVerticalAlignment(VAlign_Center);
  return Cell;
 }
 void NXTCompactText(UTextBlock* Label)
 {
  Label->SetAutoWrapText(false);
  Label->SetClipping(EWidgetClipping::ClipToBounds);
  Label->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
 }
 bool NXTInputFocused(const UWidget* Widget){return Widget&&(Widget->HasKeyboardFocus()||Widget->HasFocusedDescendants());}
 const TCHAR* NXTVarieties[]={TEXT("all"),TEXT("normal"),TEXT("ancient"),TEXT("metallic"),TEXT("shiny"),TEXT("mystic"),TEXT("shadow")};
 int32 NXTStorageIndex(const ANXTPlayerController* PC,int32 Row){const auto& Indices=PC->GetStoragePageIndices();return Indices.IsValidIndex(Row)?Indices[Row]:INDEX_NONE;}
 FString NXTVarietyKey(int32 Index){return NXTVarieties[FMath::Clamp(Index,0,6)];}
}
UNXTActionButton::UNXTActionButton(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer){InitIsFocusable(false);}
UNXTWorldClickButton::UNXTWorldClickButton(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer){InitIsFocusable(false);}
void UNXTActionButton::Pressed(){if(OwnerScreen)OwnerScreen->Dispatch(Action,Argument);}
TSharedRef<SWidget> UNXTMainWidget::RebuildWidget(){if(!WidgetTree)WidgetTree=NewObject<UWidgetTree>(this);if(!WidgetTree->RootWidget)WidgetTree->RootWidget=WidgetTree->ConstructWidget<UCanvasPanel>();Refresh();return Super::RebuildWidget();}
void UNXTMainWidget::NativeConstruct(){Super::NativeConstruct();if(auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());PC&&!PC->IsJoined())GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>()->PlayTitle();Refresh();SchedulePackageProbe();}
UTextBlock* UNXTMainWidget::Text(UPanelWidget* Parent,const FString& Value,int32 Size,FLinearColor Color)
{
 using namespace NXTUITheme;
 auto* W=WidgetTree->ConstructWidget<UTextBlock>();
 W->SetText(FText::FromString(Value));
 const bool Heading=Size>=20;
 auto Font=W->GetFont();
 Font.Size=Size;
 Font.TypefaceFontName=(Heading||Size==18)?FName(TEXT("Bold")):FName(TEXT("Regular"));
 W->SetFont(Font);W->SetAutoWrapText(true);
 if(Color==FLinearColor(.82f,.88f,.96f))Color=Size<=14?Mist():Ivory();
 if(Color==FLinearColor(.98f,.77f,.28f))Color=Sun();
 W->SetColorAndOpacity(Color);
 if(Heading){W->SetShadowOffset(FVector2D(0,2));W->SetShadowColorAndOpacity(Hex(0x071729,.74f));}
 if(auto* Cell=Cast<UVerticalBoxSlot>(Parent->AddChild(W)))
  Cell->SetPadding(Heading?FMargin(0,6,0,5):FMargin(0,2));
 return W;
}
UNXTActionButton* UNXTMainWidget::Button(UPanelWidget* Parent,const FString& Label,const FString& Action,const FString& Arg)
{
 using namespace NXTUITheme;
 auto* B=WidgetTree->ConstructWidget<UNXTActionButton>();
 B->OwnerScreen=this;B->Action=Action;B->Argument=Arg;
 B->OnClicked.AddDynamic(B,&UNXTActionButton::Pressed);
 const bool Dock=Parent==BottomActions.Get();
 const bool ActiveTab=(Action==TEXT("panel")&&!Arg.IsEmpty()&&Arg==Panel)||
  (Action==TEXT("ranked_view")&&Arg==(bActivityRankings?TEXT("activity"):bPersonalRankings?TEXT("personal"):TEXT("mixed")));
 const bool Primary=ActiveTab||Action==TEXT("host")||Action==TEXT("join")||Action==TEXT("interact")||Action==TEXT("trainer_battle");
 const bool Confirm=Action==TEXT("login")||Action==TEXT("accept")||Action==TEXT("trade_confirm")||Action==TEXT("sound_apply")||Action==TEXT("player_save");
 const bool Exit=Action==TEXT("disconnect")||Action==TEXT("decline")||Action==TEXT("trade_cancel");
 auto Style=Buttons(Ocean(),Hex(0x305578),Hex(0x18344B),Edge());
 if(Primary)Style=Buttons(Sun(),Hex(0xFFE69B),Hex(0xEBA838),Hex(0xFFF0B9));
 else if(Confirm)Style=Buttons(Mint(),Hex(0xA8FADD),Hex(0x35BEA3),Hex(0xB9FFDC));
 else if(Exit)Style=Buttons(Hex(0x683749),Hex(0x924356),Hex(0x532C40),Hex(0xF38081));
 else if(Action==TEXT("rival")||Action==TEXT("invite_duel"))Style=Buttons(Hex(0x853B48),Hex(0xAB4D52),Hex(0x632D42),Coral());
 B->SetStyle(Style);B->SetBackgroundColor(FLinearColor::White);
 auto* Caption=Text(B,Label,Dock?14:15,Primary||Confirm?Ink():Ivory());
 auto Font=Caption->GetFont();Font.TypefaceFontName=FName(TEXT("Bold"));Caption->SetFont(Font);
 Caption->SetJustification(ETextJustify::Center);
 if(Dock)Caption->SetAutoWrapText(false);
 if(auto* Inner=Cast<UButtonSlot>(Caption->Slot))
 {
  Inner->SetHorizontalAlignment(HAlign_Fill);Inner->SetVerticalAlignment(VAlign_Center);
  Inner->SetPadding(Dock?FMargin(11,9):FMargin(12,7));
 }
 auto* Outer=Parent->AddChild(B);
 if(auto* Cell=Cast<UVerticalBoxSlot>(Outer))Cell->SetPadding(FMargin(0,3));
 if(auto* Cell=Cast<UHorizontalBoxSlot>(Outer)){Cell->SetPadding(FMargin(3));Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));}
 return B;
}
UEditableTextBox* UNXTMainWidget::Input(UPanelWidget* Parent,const FString& Hint,const FString& Initial,bool Password)
{
 using namespace NXTUITheme;
 Text(Parent,Hint,14,Mist());
 auto* W=WidgetTree->ConstructWidget<UEditableTextBox>();
 W->SetHintText(FText::FromString(Hint));W->SetText(FText::FromString(Initial));
 W->SetIsPassword(Password);W->SetMinDesiredWidth(0);
 W->SetSelectAllTextWhenFocused(false);W->SetSelectAllTextOnCommit(false);
 auto Style=W->GetWidgetStyle();Style.Padding=FMargin(12,8);Style.TextStyle.Font.Size=16;
 Style.BackgroundImageNormal=Round(Hex(0x0C1C31),Edge(),8,1.5f);
 Style.BackgroundImageHovered=Round(Hex(0x102941),Mint(),8,2);
 Style.BackgroundImageFocused=Round(Hex(0x102941),Sun(),8,2);
 Style.BackgroundColor=FSlateColor(FLinearColor::White);
 Style.ForegroundColor=Style.FocusedForegroundColor=FSlateColor(Ivory());
 Style.TextStyle.ColorAndOpacity=FSlateColor(Ivory());
 Style.TextStyle.SelectedBackgroundColor=FSlateColor(Hex(0x376695));
 W->SetWidgetStyle(Style);
 if(auto* Cell=Cast<UVerticalBoxSlot>(Parent->AddChild(W)))Cell->SetPadding(FMargin(0,2,0,7));
 return W;
}
bool UNXTMainWidget::IsTyping()const{for(const auto& Slider:VolumeInputs)if(NXTInputFocused(Slider))return true;return NXTInputFocused(SearchInput)||NXTInputFocused(CollectionSearchInput)||NXTInputFocused(AdminInput)||NXTInputFocused(FilterInput)||NXTInputFocused(SortInput)||NXTInputFocused(CollectionVarietyInput)||NXTInputFocused(TargetInput)||NXTInputFocused(MoveInput)||NXTInputFocused(QuantityInput)||NXTInputFocused(MailInput)||NXTInputFocused(ChatInput)||NXTInputFocused(TradeMoneyInput)||NXTInputFocused(NameInput)||NXTInputFocused(PasswordInput)||NXTInputFocused(AppearanceInput)||NXTInputFocused(RegionInput)||NXTInputFocused(StarterInput);}
void UNXTMainWidget::OpenPanel(const FString& Name)
{
 auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());if(!PC||!PC->IsJoined())return;
 static const TSet<FString> Allowed={TEXT(""),TEXT("party"),TEXT("bag"),TEXT("journal"),TEXT("dex"),TEXT("atlas"),TEXT("help"),TEXT("chat"),TEXT("sound"),TEXT("rivals"),TEXT("ranked"),TEXT("social"),TEXT("menu")};
 if(!Allowed.Contains(Name)||(PC->GetBattle().bActive&&Name!=TEXT("sound")&&Name!=TEXT("menu")&& !Name.IsEmpty())||(BattlePresentation&&BattlePresentation->IsAnimating()&&Name!=TEXT("sound")&&Name!=TEXT("menu")&& !Name.IsEmpty()))return;
 Dispatch(TEXT("panel"),Name);
}
bool UNXTMainWidget::HandleEscape()
{
 auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());if(!PC||!PC->IsJoined())return false;
 // Slate and the controller can observe the same key in a frame.
 if(LastEscapeFrame==GFrameCounter)return true;LastEscapeFrame=GFrameCounter;
 if(Panel.IsEmpty()&&!BattlePage.IsEmpty()&&(PC->GetBattle().bActive||(BattlePresentation&&BattlePresentation->IsAnimating())))
  Dispatch(TEXT("battle_page"),TEXT(""));
 else Dispatch(TEXT("panel"),Panel.IsEmpty()?TEXT("menu"):TEXT(""));
 UWidgetBlueprintLibrary::SetFocusToGameViewport();return true;
}
FReply UNXTMainWidget::NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Event)
{
 if(Event.GetKey()==EKeys::Escape){if(Event.IsRepeat())return FReply::Handled();if(HandleEscape())return FReply::Handled();}
 return Super::NativeOnPreviewKeyDown(Geometry,Event);
}
void UNXTMainWidget::FocusChat()
{
 OpenPanel(TEXT("chat"));if(Panel==TEXT("chat")){FocusToRestore=TEXT("chat");if(ChatInput)ChatInput->SetKeyboardFocus();}
}
void UNXTMainWidget::ShowTrainerInspection(const FNXTTrainerInspection& View)
{
 auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());if(!PC||!PC->IsJoined()||PC->GetBattle().bActive)return;
 CaptureFilterDrafts();Inspection=View;PC->DismissDialogue();Panel=TEXT("inspect");SavedScrollOffset=0;bRestoreScroll=true;bForceRefresh=true;Refresh();
}
void UNXTMainWidget::ChatCommitted(const FText&,ETextCommit::Type Method)
{
 if(Method==ETextCommit::OnEnter&&ChatInput&&!ChatInput->GetText().IsEmpty())Dispatch(TEXT("send_chat"),ChatChannel==2?TEXT("trade"):TEXT("general"));
}
void UNXTMainWidget::Refresh()
{
 if(!WidgetTree)return;auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());if(!PC)return;
 if(!PC->IsAuthenticated()){AdminDraft.Empty();if(AdminInput)AdminInput->SetText(FText::GetEmpty());ClearAdminOutput();}
 // Notices must not replace the live login form, its cursor, or a partly entered password.
 if(!PC->IsJoined()&&!PC->IsAuthenticated()&&NameInput&&PasswordInput)
 {
  auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>();if(StatusText)StatusText->SetText(FText::FromString(!PC->GetStatus().IsEmpty()?PC->GetStatus():!LocalMessage.IsEmpty()?LocalMessage:Session->Status));return;
 }
 // Preserve live editing controls across owner updates. The deferred refresh
 // runs when focus leaves the input; server actions still validate revisions.
 bool Editing=NXTInputFocused(SearchInput)||NXTInputFocused(CollectionSearchInput)||NXTInputFocused(AdminInput)||NXTInputFocused(FilterInput)||NXTInputFocused(SortInput)||NXTInputFocused(CollectionVarietyInput);
 for(const auto& Slider:VolumeInputs)Editing|=NXTInputFocused(Slider);
 if(PC->IsJoined()&&Editing&&!bForceRefresh&&(!PC->GetBattle().bActive||Panel==TEXT("sound"))){bRefreshRequested=true;return;}
 bForceRefresh=false;bRefreshRequested=false;
 CaptureFilterDrafts();
 RenderedViewRevision=PC->GetClientViewRevision();RenderedStorageGeneration=PC->GetStorageViewGeneration();
 if(NXTInputFocused(SearchInput))FocusToRestore=TEXT("search");else if(NXTInputFocused(CollectionSearchInput))FocusToRestore=TEXT("collection_search");else if(NXTInputFocused(AdminInput))FocusToRestore=TEXT("admin");else if(NXTInputFocused(FilterInput))FocusToRestore=TEXT("filter");else if(NXTInputFocused(SortInput))FocusToRestore=TEXT("sort");else if(NXTInputFocused(CollectionVarietyInput))FocusToRestore=TEXT("collection_variety");
 else if(NXTInputFocused(ChatInput))FocusToRestore=TEXT("chat");else if(NXTInputFocused(TradeMoneyInput))FocusToRestore=TEXT("money");else if(NXTInputFocused(MailInput))FocusToRestore=TEXT("mail");
 else if(NXTInputFocused(TargetInput))FocusToRestore=TEXT("target");else if(NXTInputFocused(MoveInput))FocusToRestore=TEXT("move");else if(NXTInputFocused(QuantityInput))FocusToRestore=TEXT("quantity");else if(NXTInputFocused(AppearanceInput))FocusToRestore=TEXT("appearance");else if(NXTInputFocused(RegionInput))FocusToRestore=TEXT("region");else if(NXTInputFocused(StarterInput))FocusToRestore=TEXT("starter");
 if(ActiveScroll){SavedScrollOffset=ActiveScroll->GetScrollOffset();bRestoreScroll=true;}ActiveScroll=nullptr;
 if(MailInput)MailDraft=MailInput->GetText().ToString();MailInput=nullptr;
 if(ChatInput)ChatDraft=ChatInput->GetText().ToString();if(TradeMoneyInput)MoneyDraft=TradeMoneyInput->GetText().ToString();
 if(TargetInput){TargetSelection=TargetInput->GetSelectedIndex();if(ItemTargetIds.IsValidIndex(TargetSelection))SelectedTargetId=ItemTargetIds[TargetSelection];}if(MoveInput)MoveSelection=MoveInput->GetSelectedIndex();if(QuantityInput)QuantitySelection=QuantityInput->GetSelectedIndex();
 if(AppearanceInput)AppearanceSelection=AppearanceInput->GetSelectedIndex();if(RegionInput)RegionSelection=RegionInput->GetSelectedIndex();if(StarterInput)StarterSelection=StarterInput->GetSelectedIndex();
 VolumeInputs.Empty();VolumeLabels.Empty();SoundContainer=nullptr;
 SearchInput=nullptr;CollectionSearchInput=nullptr;AdminInput=nullptr;FilterInput=nullptr;SortInput=nullptr;CollectionVarietyInput=nullptr;
 ChatInput=nullptr;TradeMoneyInput=nullptr;TargetInput=nullptr;MoveInput=nullptr;QuantityInput=nullptr;
 NameInput=nullptr;PasswordInput=nullptr;AppearanceInput=nullptr;RegionInput=nullptr;StarterInput=nullptr;LocationText=nullptr;StatusText=nullptr;MenuSlot=nullptr;BattleMenuSlot=nullptr;BattleGrid=nullptr;BattleCursor=INDEX_NONE;CardSlot=nullptr;BottomActions=nullptr;
 if(AdminOutputText){AdminOutputText->SetText(FText::GetEmpty());AdminOutputText=nullptr;}
 auto* Canvas=Cast<UCanvasPanel>(WidgetTree->RootWidget);if(!Canvas){Canvas=WidgetTree->ConstructWidget<UCanvasPanel>();WidgetTree->RootWidget=Canvas;}if(BattlePresentation)BattlePresentation->RemoveFromParent();Canvas->ClearChildren();
 if(PC->IsJoined()){Game(Canvas);UpdateLayout(GetCachedGeometry().GetLocalSize());return;}
 using namespace NXTUITheme;
 // Two oversized tone-on-tone Poké Balls frame the central trainer pass.
 auto* Back=WidgetTree->ConstructWidget<UBorder>();
 Plate(Back,Hex(0x102C45),Hex(0x102C45),0,0);
 auto* BSlot=Canvas->AddChildToCanvas(Back);BSlot->SetAnchors(FAnchors(0,0,1,1));BSlot->SetOffsets(FMargin(0));
 for(int32 I=0;I<2;++I)
 {
  const float D=I?560.f:720.f;
  auto* Motif=NXTBall(WidgetTree,D,Hex(0x19435B),Hex(0x163954),Hex(0x0F253E));
  Motif->SetRenderTransformAngle(I?24.f:-24.f);
  auto* ArtSlot=Canvas->AddChildToCanvas(Motif);
  ArtSlot->SetAnchors(FAnchors(I?.95f:.05f,I?.09f:.91f));ArtSlot->SetAlignment(FVector2D(.5,.5));
  ArtSlot->SetPosition(FVector2D::ZeroVector);ArtSlot->SetSize(FVector2D(D,D));
 }
 auto* PanelBorder=WidgetTree->ConstructWidget<UBorder>();
 Plate(PanelBorder,Ink(),Hex(0x7198B4),20,3);PanelBorder->SetPadding(FMargin(18,16));
 MenuSlot=Canvas->AddChildToCanvas(PanelBorder);MenuSlot->SetAnchors(FAnchors(.5f,.5f));
 MenuSlot->SetAlignment(FVector2D(.5,.5));MenuSlot->SetPosition(FVector2D::ZeroVector);MenuSlot->SetSize(FVector2D(760,760));
 auto* Pass=WidgetTree->ConstructWidget<UVerticalBox>();PanelBorder->AddChild(Pass);
 auto* Scroll=WidgetTree->ConstructWidget<UScrollBox>();ActiveScroll=Scroll;
 Pass->AddChildToVerticalBox(Scroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
 auto* Content=WidgetTree->ConstructWidget<UVerticalBox>();Scroll->AddChild(Content);
 auto* Banner=NXTInset(WidgetTree,Content,Hex(0x5483A4));
 auto* Identity=WidgetTree->ConstructWidget<UHorizontalBox>();Banner->AddChild(Identity);
 auto* Mark=NXTBall(WidgetTree,58,Coral(),Ivory(),Hex(0x09172B));Mark->SetRenderTransformAngle(-18.f);
 NXTCell(Identity,Mark,false,FMargin(0,0,13,0));
 auto* Wordmark=WidgetTree->ConstructWidget<UVerticalBox>();NXTCell(Identity,Wordmark,true);
 auto* Title=Text(Wordmark,TEXT("POKÉMON  NXT"),31,Sun());
 Title->SetShadowColorAndOpacity(Hex(0x075E96));Title->SetShadowOffset(FVector2D(1,3));
 Text(Wordmark,GetDefault<UNXTSettings>()->ServerName,14,Mint());
 FNXTCreature Mascot;Mascot.Species=TEXT("fr_25");CreatureImage(Identity,Mascot,86);
 if(PC->IsAuthenticated())Lobby(Content);else Menu(Content);
 auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>();
 const FString Message=!PC->GetStatus().IsEmpty()?PC->GetStatus():!LocalMessage.IsEmpty()?LocalMessage:Session->Status;
 // Connection errors must stay visible when a small window needs to scroll.
 StatusText=Text(Pass,Message,15,Sun());
 UpdateLayout(GetCachedGeometry().GetLocalSize());
}
void UNXTMainWidget::Menu(UPanelWidget* Parent)
{
 using namespace NXTUITheme;
 const auto* S=GetDefault<UNXTSettings>();auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>();
 NameInput=Input(Parent,TEXT("Trainer account"),Session->Username);
 PasswordInput=Input(Parent,TEXT("Password · 10–128 characters"),TEXT(""),true);
 auto* Local=NXTInset(WidgetTree,Parent,Sun());
 Text(Local,TEXT("Host your game"),20,Sun());
 Text(Local,TEXT("Play on this computer and invite friends. This host saves everyone's progress."),14);
 auto* HostRow=WidgetTree->ConstructWidget<UHorizontalBox>();Local->AddChild(HostRow);
 Button(HostRow,TEXT("Host & create account"),TEXT("host_register"));Button(HostRow,TEXT("Host & play"),TEXT("host"));
 auto* Remote=NXTInset(WidgetTree,Parent,Mint());
 Text(Remote,TEXT("Join a friend"),20,Mint());
 Text(Remote,TEXT("Server   ")+S->PublicHost+TEXT(":")+FString::FromInt(S->GamePort),14);
 auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Remote->AddChild(Row);
 Button(Row,TEXT("Join & create account"),TEXT("register"));Button(Row,TEXT("Join & log in"),TEXT("login"));
 SoundSection(Parent);
}
void UNXTMainWidget::Lobby(UPanelWidget* Parent)
{
 auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());Text(Parent,TEXT("Welcome, ")+PC->GetView().DisplayName,26);
 if(PC->GetView().Party.IsEmpty())
 {
  Text(Parent,TEXT("Choose your trainer and first partner. Start in either region with any of these six Pokémon."),15);
  auto* Partners=WidgetTree->ConstructWidget<UWrapBox>();
  Partners->SetHorizontalAlignment(HAlign_Center);Partners->SetInnerSlotPadding(FVector2D(5,4));Parent->AddChild(Partners);
  for(const auto* ID:{TEXT("fr_1"),TEXT("fr_4"),TEXT("fr_7"),TEXT("fr_152"),TEXT("fr_155"),TEXT("fr_158")})
  {
   FNXTCreature Partner;Partner.Species=ID;
   auto* Tile=WidgetTree->ConstructWidget<UVerticalBox>();Partners->AddChild(Tile);
   CreatureImage(Tile,Partner,72);
   Text(Tile,CreatureName(Partner),12,NXTUITheme::Mint())->SetJustification(ETextJustify::Center);
  }
  Text(Parent,TEXT("Trainer"),14);
  AppearanceInput=WidgetTree->ConstructWidget<UNXTChoice>();AppearanceInput->AddOption(TEXT("Red"));AppearanceInput->AddOption(TEXT("Leaf"));AppearanceInput->SetSelectedIndex(FMath::Clamp(AppearanceSelection,0,1));Parent->AddChild(AppearanceInput);
  Text(Parent,TEXT("Home region"),14);
  RegionInput=WidgetTree->ConstructWidget<UNXTChoice>();RegionInput->AddOption(TEXT("Kanto"));RegionInput->AddOption(TEXT("Johto"));RegionInput->SetSelectedIndex(FMath::Clamp(RegionSelection,0,1));Parent->AddChild(RegionInput);
  Text(Parent,TEXT("First partner"),14);
  StarterInput=WidgetTree->ConstructWidget<UNXTChoice>();Parent->AddChild(StarterInput);const int32 SavedStarter=StarterSelection;RegionChanged(RegionInput->GetSelectedOption(),ESelectInfo::Direct);StarterInput->SetSelectedIndex(FMath::Clamp(SavedStarter,0,5));RegionInput->OnSelectionChanged.AddDynamic(this,&UNXTMainWidget::RegionChanged);
 }
 Button(Parent,TEXT("Join public world"),TEXT("join"));Button(Parent,TEXT("Disconnect"),TEXT("disconnect"));SoundSection(Parent);
 if(PC->HasAuthority()&&PC->IsLocalController())
 {
  Text(Parent,TEXT("Host administration"),22);Text(Parent,TEXT("Configured server: ")+GetDefault<UNXTSettings>()->PublicHost+TEXT(":")+FString::FromInt(GetDefault<UNXTSettings>()->GamePort),14);Button(Parent,TEXT("Copy server address"),TEXT("copy_join"));Button(Parent,TEXT("Save host accounts"),TEXT("save"));AdminPanel(Parent);
 }
}
void UNXTMainWidget::Game(UCanvasPanel* Canvas)
{
 auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());const auto& Profile=PC->GetView();const auto& ActualBattle=PC->GetBattle();
 if(!BattlePresentation)BattlePresentation=CreateWidget<UNXTBattlePresentationWidget>(PC);
 BattlePresentation->SetSnapshot(ActualBattle);const bool Playing=BattlePresentation->IsAnimating();bBattleAnimationWasActive=Playing;const auto& Battle=ActualBattle.BattleId.IsEmpty()&&Playing?BattlePresentation->GetSnapshot():ActualBattle;
 using namespace NXTUITheme;
 if(Battle.bActive||Playing)
 {
  // Keep the presentation ticking while the trainer is looking at settings.
  // The modal consumes input, and field buttons are never built over a battle.
  if(Panel!=TEXT("sound")&&Panel!=TEXT("menu"))Panel.Empty();
  BattleScreen(Canvas,Battle,Playing);
  if(!Panel.IsEmpty())
  {
   auto* Scrim=WidgetTree->ConstructWidget<UBorder>();
   Scrim->SetVisibility(ESlateVisibility::Visible);
   Scrim->SetBrushColor(Hex(0x071528,.79f));
   auto* Shade=Canvas->AddChildToCanvas(Scrim);Shade->SetAnchors(FAnchors(0,0,1,1));Shade->SetOffsets(FMargin(0));Shade->SetZOrder(30);
   auto* Dialog=WidgetTree->ConstructWidget<UBorder>();Plate(Dialog,Ink(),Sun(),14,2);
   Dialog->SetPadding(FMargin(20,14));
   auto* Center=Canvas->AddChildToCanvas(Dialog);Center->SetZOrder(31);
   Center->SetAnchors(FAnchors(.5f,.5f));Center->SetAlignment(FVector2D(.5,.5));
   Center->SetPosition(FVector2D::ZeroVector);
   Center->SetSize(FVector2D(520,400));BattleMenuSlot=Center;
   auto* Stack=WidgetTree->ConstructWidget<UVerticalBox>();Dialog->AddChild(Stack);
   Button(Stack,TEXT("Return to battle   [Esc]"),TEXT("panel"),TEXT(""));
   auto* MenuScroll=WidgetTree->ConstructWidget<UScrollBox>();
   Stack->AddChildToVerticalBox(MenuScroll)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
   auto* Sheet=WidgetTree->ConstructWidget<UVerticalBox>();MenuScroll->AddChild(Sheet);
   ActiveScroll=MenuScroll;
   if(Panel==TEXT("sound"))SoundPanel(Sheet);
   else
   {
    Text(Sheet,TEXT("BATTLE MENU"),24,Sun());
    Text(Sheet,TEXT("The battle continues while this menu is open."),15);
    if(GetDefault<UNXTSettings>()->bEnableGameShortcuts)Text(Sheet,TEXT("Arrows to select   ·   Enter to confirm   ·   Esc to go back"),14,Mint());
    Button(Sheet,TEXT("Sound settings"),TEXT("panel"),TEXT("sound"));
    if(PC->HasAuthority())Button(Sheet,TEXT("Save host accounts"),TEXT("save"));
    Button(Sheet,PC->HasAuthority()?TEXT("Save & stop hosting"):TEXT("Disconnect"),TEXT("disconnect"));
   }
  }
  return;
 }
 BattlePage.Empty();BattlePageId.Empty();
 // A dedicated non-focusable backplate receives only world clicks. HUD and
 // panel widgets are later siblings above it and consume their own input.
 auto* WorldClick=WidgetTree->ConstructWidget<UNXTWorldClickButton>();WorldClick->OwnerScreen=this;WorldClick->Action=TEXT("world_inspect");WorldClick->OnClicked.AddDynamic(WorldClick,&UNXTActionButton::Pressed);
 FButtonStyle Invisible;Invisible.Normal.DrawAs=Invisible.Hovered.DrawAs=Invisible.Pressed.DrawAs=Invisible.Disabled.DrawAs=ESlateBrushDrawType::NoDrawType;WorldClick->SetStyle(Invisible);
 auto* WorldSlot=Canvas->AddChildToCanvas(WorldClick);WorldSlot->SetAnchors(FAnchors(0,0,1,1));WorldSlot->SetOffsets(FMargin(0));WorldSlot->SetZOrder(-100);
 if(!TrainerLabels)TrainerLabels=CreateWidget<UNXTTrainerLabels>(PC);
 if(TrainerLabels)TrainerLabels->Attach(Canvas);
 auto* Top=WidgetTree->ConstructWidget<UBorder>();Plate(Top,Hex(0x13253D,.96f),Edge(),14,2);
 Top->SetPadding(FMargin(14,6));
 auto* TSlot=Canvas->AddChildToCanvas(Top);TSlot->SetAnchors(FAnchors(0,0,1,0));TSlot->SetOffsets(FMargin(16,16,16,80));
 auto* Header=WidgetTree->ConstructWidget<UHorizontalBox>();Top->AddChild(Header);
 auto* Crest=NXTBall(WidgetTree,42,Coral(),Ivory(),Hex(0x09172B));Crest->SetRenderTransformAngle(-18.f);
 NXTCell(Header,Crest,false,FMargin(0,0,12,0));
 auto* TopBox=WidgetTree->ConstructWidget<UVerticalBox>();NXTCell(Header,TopBox,true);
 LocationText=Text(TopBox,Profile.DisplayName,18,Sun());NXTCompactText(LocationText);
 StatusText=Text(TopBox,PC->GetStatus(),14,Ivory());NXTCompactText(StatusText);
 StatusText->SetToolTipText(FText::FromString(PC->GetStatus()));
 auto* Roster=WidgetTree->ConstructWidget<UHorizontalBox>();NXTCell(Header,Roster,false,FMargin(8,0,0,0));
 for(int32 I=0;I<6;++I)
 {
  const bool Present=Profile.Party.IsValidIndex(I);
  const bool Ready=Present&&Profile.Party[I].HP>0;
  auto* Token=NXTBall(WidgetTree,19,Ready?Coral():Present?Hex(0x8D7385):Ocean(),Ready?Ivory():Present?Mist():Edge(),Hex(0x09172B));
  NXTCell(Roster,Token,false,FMargin(1,0));
 }
 auto* Bottom=WidgetTree->ConstructWidget<UWrapBox>();BottomActions=Bottom;
 Bottom->SetExplicitWrapSize(true);Bottom->SetWrapSize(960);Bottom->SetInnerSlotPadding(FVector2D(5,5));Bottom->SetHorizontalAlignment(HAlign_Center);
 auto* BS=Canvas->AddChildToCanvas(Bottom);BS->SetAnchors(FAnchors(.5,1));BS->SetAlignment(FVector2D(.5,1));BS->SetAutoSize(true);BS->SetPosition(FVector2D(0,-20));
 Button(Bottom,TEXT("Interact [E]"),TEXT("interact"));Button(Bottom,TEXT("Search"),TEXT("encounter"));Button(Bottom,TEXT("Party"),TEXT("panel"),TEXT("party"));Button(Bottom,TEXT("Bag"),TEXT("panel"),TEXT("bag"));Button(Bottom,TEXT("Shop"),TEXT("panel"),TEXT("shop"));Button(Bottom,TEXT("Surf"),TEXT("action"),TEXT("surf"));Button(Bottom,TEXT("Rivals"),TEXT("panel"),TEXT("rivals"));Button(Bottom,TEXT("Sound"),TEXT("panel"),TEXT("sound"));Button(Bottom,TEXT("Menu [Esc]"),TEXT("panel"),TEXT("menu"));Button(Bottom,PC->HasAuthority()?TEXT("Save & leave"):TEXT("Leave game"),TEXT("disconnect"));Button(Bottom,TEXT("Zoom +"),TEXT("zoom_in"));Button(Bottom,TEXT("Zoom −"),TEXT("zoom_out"));
 if(!PC->GetDialogue().IsEmpty())Panel=TEXT("dialogue");
 if(!PC->GetInviteState().IsEmpty())Panel=TEXT("invite");if(!PC->GetTradeState().IsEmpty())Panel=TEXT("trade");
 if(Panel.IsEmpty())return;
 auto* Card=WidgetTree->ConstructWidget<UBorder>();Plate(Card,Hex(0x13253D,.985f),Hex(0x7198B4),16,2.5f);
 Card->SetPadding(FMargin(16,12));
 auto* CS=Canvas->AddChildToCanvas(Card);CardSlot=CS;CS->SetAnchors(FAnchors(1,.5));CS->SetAlignment(FVector2D(1,.5));CS->SetPosition(FVector2D(-24,0));CS->SetSize(FVector2D(540,600));
 auto* CardLayout=WidgetTree->ConstructWidget<UVerticalBox>();Card->AddChild(CardLayout);
 auto* Strip=WidgetTree->ConstructWidget<UHorizontalBox>();CardLayout->AddChild(Strip);
 NXTCell(Strip,NXTBall(WidgetTree,24,Coral(),Ivory(),Hex(0x09172B)),false,FMargin(2,0,9,0));
 auto* Tag=WidgetTree->ConstructWidget<UVerticalBox>();NXTCell(Strip,Tag,true);
 const bool Community=Panel==TEXT("chat")||Panel==TEXT("invite")||Panel==TEXT("trade")||Panel==TEXT("social")||Panel==TEXT("ranked")||Panel==TEXT("rivals");
 const bool Options=Panel==TEXT("menu")||Panel==TEXT("sound")||Panel==TEXT("admin")||Panel==TEXT("help");
 Text(Tag,Community?TEXT("LINK CLUB"):Options?TEXT("SYSTEM"):TEXT("TRAINER"),13,Mint());
 auto* CloseButton=Button(Strip,TEXT("Close  [Esc]"),TEXT("panel"),TEXT(""));
 if(auto* CloseCell=Cast<UHorizontalBoxSlot>(CloseButton->Slot))CloseCell->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
 auto* Scroll=WidgetTree->ConstructWidget<UScrollBox>();ActiveScroll=Scroll;
 auto* ScrollSlot=CardLayout->AddChildToVerticalBox(Scroll);ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
 ScrollSlot->SetPadding(FMargin(0,5,0,0));
 auto* Box=WidgetTree->ConstructWidget<UVerticalBox>();Scroll->AddChild(Box);
 if(Panel==TEXT("ranked")||Panel==TEXT("dialogue")||Panel==TEXT("field")||Panel==TEXT("storage")||Panel==TEXT("chat")||Panel==TEXT("social")||Panel==TEXT("trade")||Panel==TEXT("invite")||Panel==TEXT("dex")||Panel==TEXT("atlas")||Panel==TEXT("help")||Panel==TEXT("journal")||Panel==TEXT("inspect")){ExtendedPanel(Box,Panel);}
 else if(Panel==TEXT("shop")){ShopPanel(Box);}
 else if(Panel==TEXT("admin")){AdminPanel(Box);}
 else if(Panel==TEXT("sound")){SoundPanel(Box);}

 else if(Panel==TEXT("rivals"))
 {
  Text(Box,TEXT("NEARBY RIVALS"),26,FLinearColor(.98f,.77f,.28f));
  Text(Box,FString::Printf(TEXT("Your rating: %d · %d wins · %d losses"),Profile.CompetitiveRating,Profile.CompetitiveWins,Profile.CompetitiveLosses),16);Text(Box,TEXT("Approach a rival to challenge their current team."),15);
  for(const auto& Rival:PC->GetRivals())
  {
   auto* Record=NXTInset(WidgetTree,Box,Rival.bBusy?Edge():Mint());
   Text(Record,Rival.Name,20,Ivory());
   Text(Record,FString::Printf(TEXT("%s  ·  Rating %d"),*Rival.Tier,Rival.Rating),14,Rival.bBusy?Mist():Mint());
   auto* ButtonsRow=WidgetTree->ConstructWidget<UHorizontalBox>();Record->AddChild(ButtonsRow);
   Button(ButtonsRow,TEXT("First partner"),TEXT("inspect_rival"),Rival.Name);
   Button(ButtonsRow,Rival.bBusy?TEXT("In battle"):TEXT("Challenge"),TEXT("rival"),FString::FromInt(Rival.Id))->SetIsEnabled(!Rival.bBusy);
  }
  Button(Box,TEXT("Refresh nearby rivals"),TEXT("refresh_rivals"));Button(Box,TEXT("Browse ranked rival ladder"),TEXT("panel"),TEXT("ranked"));
 }
 else if(Panel==TEXT("party")){PartyPanel(Box);}

 else if(Panel==TEXT("bag")){BagPanel(Box);}

 else
 {
  Text(Box,TEXT("WORLD MENU"),26,Sun());
  Button(Box,TEXT("Save my character"),TEXT("player_save"));
  auto PairOfLinks=[&](const TCHAR* A,const TCHAR* PageA,const TCHAR* B,const TCHAR* PageB)
  {
   auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Row);
   Button(Row,A,TEXT("panel"),PageA);Button(Row,B,TEXT("panel"),PageB);
  };
  PairOfLinks(TEXT("Field & travel"),TEXT("field"),TEXT("Journal [J]"),TEXT("journal"));
  PairOfLinks(TEXT("Storage"),TEXT("storage"),TEXT("Pokédex [G]"),TEXT("dex"));
  PairOfLinks(TEXT("World atlas [M]"),TEXT("atlas"),TEXT("Guide [H]"),TEXT("help"));
  PairOfLinks(TEXT("Chat [Enter]"),TEXT("chat"),TEXT("Trade & duel"),TEXT("social"));
  auto* Controls=NXTInset(WidgetTree,Box);
  Text(Controls,TEXT("Field controls"),18,Mint());
  Text(Controls,TEXT("WASD / arrows  ·  Move     E  ·  Interact\nClick a trainer to inspect their team.\nP  ·  Party     B  ·  Bag     + / −  ·  Zoom\nF11  ·  Fullscreen     Esc  ·  Close or open menu"),14);
  Text(Controls,TEXT("Your character saves on the host."),13);
  if(PC->HasAuthority()&&PC->IsLocalController()){Button(Box,TEXT("Copy server address"),TEXT("copy_join"));Button(Box,TEXT("Save host accounts"),TEXT("save"));Button(Box,TEXT("Host administration"),TEXT("panel"),TEXT("admin"));}
  Button(Box,PC->HasAuthority()?TEXT("Save & stop hosting"):TEXT("Disconnect"),TEXT("disconnect"));
 }
}
void UNXTMainWidget::NativeTick(const FGeometry& Geometry,float DeltaTime)
{
 Super::NativeTick(Geometry,DeltaTime);
 if(bBattleAnimationWasActive&&BattlePresentation&&!BattlePresentation->IsAnimating()){bBattleAnimationWasActive=false;bRefreshRequested=true;}
 for(int32 I=0;I<VolumeInputs.Num()&&I<VolumeLabels.Num();++I)if(VolumeInputs[I]&&VolumeLabels[I])VolumeLabels[I]->SetText(FText::FromString(FString::FromInt(FMath::RoundToInt(VolumeInputs[I]->GetValue()*100))+TEXT("%")));
 if(bRefreshRequested){bRefreshRequested=false;Refresh();}
 UpdateLayout(Geometry.GetLocalSize());
 if(bRestoreScroll&&ActiveScroll){ActiveScroll->SetScrollOffset(SavedScrollOffset);bRestoreScroll=false;}
 if(!FocusToRestore.IsEmpty())
 {
  UWidget* Restore=nullptr;if(FocusToRestore==TEXT("search"))Restore=SearchInput;else if(FocusToRestore==TEXT("collection_search"))Restore=CollectionSearchInput;else if(FocusToRestore==TEXT("admin"))Restore=AdminInput;else if(FocusToRestore==TEXT("filter"))Restore=FilterInput;else if(FocusToRestore==TEXT("sort"))Restore=SortInput;else if(FocusToRestore==TEXT("collection_variety"))Restore=CollectionVarietyInput;else if(FocusToRestore==TEXT("chat"))Restore=ChatInput;else if(FocusToRestore==TEXT("mail"))Restore=MailInput;else if(FocusToRestore==TEXT("money"))Restore=TradeMoneyInput;else if(FocusToRestore==TEXT("target"))Restore=TargetInput;else if(FocusToRestore==TEXT("move"))Restore=MoveInput;else if(FocusToRestore==TEXT("quantity"))Restore=QuantityInput;else if(FocusToRestore==TEXT("appearance"))Restore=AppearanceInput;else if(FocusToRestore==TEXT("region"))Restore=RegionInput;else if(FocusToRestore==TEXT("starter"))Restore=StarterInput;if(Restore)Restore->SetKeyboardFocus();FocusToRestore.Empty();
 }
 auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());if(!PC)return;
 // Refresh only the visible newest feed page. Older pages remain stable while
 // reading, and inactive panels create no background activity requests.
 if(PC->IsJoined()&&Panel==TEXT("ranked")&&bActivityRankings&&PC->GetRivalActivityPage().Page==0&&!PC->GetBattle().bActive&&!(BattlePresentation&&BattlePresentation->IsAnimating()))
 {ActivityRefreshElapsed+=DeltaTime;if(ActivityRefreshElapsed>=3.f){ActivityRefreshElapsed=0;PC->ServerRivalActivityQuery(0);}}
 else ActivityRefreshElapsed=0;
 if(LocationText)if(auto* Pawn=Cast<ANXTPlayerPawn>(PC->GetPawn())){FString Name=Pawn->MapId;auto Def=GetGameInstance()->GetSubsystem<UNXTWorldData>()->Map(Name);if(Def)Name=Def->GetStringField(TEXT("name"));LocationText->SetText(FText::FromString(FString::Printf(TEXT("%s  ·  %s  ·  $%d"),*PC->GetView().DisplayName,*Name,PC->GetView().Money)));}
 if(StatusText&&!PC->IsAuthenticated()){auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>();if(!Session->Status.IsEmpty()&&PC->GetStatus().IsEmpty())StatusText->SetText(FText::FromString(Session->Status));}
}
void UNXTMainWidget::UpdateLayout(const FVector2D& Size)
{
 if(Size.X<=0||Size.Y<=0)return;
 const auto Layout=NXTUIRules::Fit(Size.X,Size.Y,BottomActions?BottomActions->GetDesiredSize().Y:40.0);
 if(BattleMenuSlot)BattleMenuSlot->SetSize(FVector2D(FMath::Min(520.,Layout.MenuWidth),FMath::Min(Panel==TEXT("sound")?700.:325.,Layout.MenuHeight)));
 if(MenuSlot)MenuSlot->SetSize(FVector2D(Layout.MenuWidth,Layout.MenuHeight));
 if(BottomActions)BottomActions->SetWrapSize(static_cast<float>(Layout.WrapWidth));
 if(CardSlot){CardSlot->SetSize(FVector2D(Layout.CardWidth,Layout.CardHeight));CardSlot->SetPosition(FVector2D(Layout.CardX,Layout.CardY));}
}
void UNXTMainWidget::Submit(bool Register,bool Host)
{
 if(!NameInput||!PasswordInput)return;
 auto* Session=GetGameInstance()->GetSubsystem<UNXTSessionService>();
 if(Session->bPendingLogin)return;
 if(BattlePresentation)BattlePresentation->ResetPresentation();
 FString Error;
 FString Secret=PasswordInput->GetText().ToString();const FString Name=NameInput->GetText().ToString();
 // The session reads the configured server itself. The menu cannot override it.
 const bool OK=Session->Connect(TEXT(""),Name,Secret,TEXT(""),Register,Host,Error);
 if(OK)PasswordInput->SetText(FText::GetEmpty());
 if(!Secret.IsEmpty())FMemory::Memzero(Secret.GetCharArray().GetData(),Secret.GetCharArray().Num()*sizeof(TCHAR));Secret.Empty();
 LocalMessage=OK?(Host?TEXT("Starting your hosted game…"):TEXT("Connecting to the host…")):Error;
 if(StatusText)StatusText->SetText(FText::FromString(LocalMessage));
}
void UNXTMainWidget::Dispatch(const FString& Action,const FString& Argument)
{
 auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());if(!PC)return;CaptureFilterDrafts();
 // Never attach the newest owner revision to an old rendered slot index. A
 // storage query can replace indices without advancing the owner revision.
 // Rebuild while retaining drafts, then require a new, deliberate click.
 if(PC->IsJoined()&&NXTUIRules::RequiresCurrentView(TCHAR_TO_UTF8(*Action))&&!NXTUIRules::ViewIsCurrent(RenderedViewRevision,PC->GetClientViewRevision(),RenderedStorageGeneration,PC->GetStorageViewGeneration()))
 {
  bForceRefresh=true;PC->ClientNotice_Implementation(TEXT("Your Pokémon or storage view changed. Review the refreshed view and choose the action again."));return;
 }
 GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>()->PlayCue(Action==TEXT("panel")?TEXT("ui_open"):TEXT("ui_select"),PC->GetView().MapId);
 if(Action==TEXT("battle_page"))
 {
  BattlePage=Argument;ActiveScroll=nullptr;SavedScrollOffset=0;bRestoreScroll=false;
  FocusToRestore.Empty();bForceRefresh=true;Refresh();
  UWidgetBlueprintLibrary::SetFocusToGameViewport();
  return;
 }
 const bool TargetAction=Action==TEXT("item")||Action==TEXT("item_evolve")||Action==TEXT("give")||Action==TEXT("give_mail")||Action==TEXT("give_reserve_selected")||Action==TEXT("feed_block")||Action==TEXT("swap_storage_selected");
 if(TargetAction&&SelectedItemTarget().IsEmpty()){PC->ClientNotice_Implementation(TEXT("Select a target Pokémon before confirming this action."));return;}
 if(Action==TEXT("login"))Submit(false,false);else if(Action==TEXT("register"))Submit(true,false);else if(Action==TEXT("host"))Submit(false,true);else if(Action==TEXT("host_register"))Submit(true,true);
 else if(Action==TEXT("disconnect")){if(BattlePresentation)BattlePresentation->ResetPresentation();AdminDraft.Empty();ClearAdminOutput();PC->CloseAccount();GetGameInstance()->GetSubsystem<UNXTSessionService>()->ReturnToMenu();}
 else if(Action==TEXT("join")){AdminDraft.Empty();ClearAdminOutput();static const TArray<FString> IDs={TEXT("fr_1"),TEXT("fr_4"),TEXT("fr_7"),TEXT("fr_152"),TEXT("fr_155"),TEXT("fr_158")};int32 Index=StarterInput?StarterInput->GetSelectedIndex():0;PC->RequestJoin(RegionInput?RegionInput->GetSelectedOption():TEXT("Kanto"),IDs[FMath::Clamp(Index,0,5)],AppearanceInput&&AppearanceInput->GetSelectedIndex()==1?TEXT("leaf"):TEXT("red"));}
 else if(Action==TEXT("panel")){PC->DismissDialogue();if(Panel==TEXT("admin")&&Argument!=TEXT("admin")){AdminDraft.Empty();ClearAdminOutput();if(AdminInput)AdminInput->SetText(FText::GetEmpty());}Panel=Argument;bForceRefresh=true;SearchInput=nullptr;FilterInput=nullptr;SortInput=nullptr;ActiveScroll=nullptr;SavedScrollOffset=0;bRestoreScroll=true;FocusToRestore.Empty();if(Panel==TEXT("rivals"))PC->ServerRequestRivals();if(Panel==TEXT("bag"))PC->ServerReserveQuery(0,BagSearch,BagSort);if(Panel==TEXT("storage"))PC->ServerStorageQuery(0,CollectionSearch,NXTVarietyKey(CollectionVariety));if(Panel==TEXT("ranked")){if(bActivityRankings)PC->ServerRivalActivityQuery(0);else PC->ServerRankingQuery(0,bPersonalRankings);}if(Panel==TEXT("journal"))PC->ServerJournalQuery();if(Panel==TEXT("social"))PC->ServerSocial(TEXT("roster"),TEXT(""),TEXT(""),0);Refresh();if(Argument.IsEmpty())UWidgetBlueprintLibrary::SetFocusToGameViewport();}
 else if(Action==TEXT("filter_apply")||Action==TEXT("filter_clear"))
 {
  const bool Clear=Action==TEXT("filter_clear");
  if(Panel==TEXT("bag")){if(Clear){BagDraft.Empty();if(SearchInput)SearchInput->SetText(FText::GetEmpty());}BagSearch=BagDraft.TrimStartAndEnd().Left(80);PC->ServerReserveQuery(0,BagSearch,BagSort);}
  else if(Panel==TEXT("dex")){if(Clear){DexDraft.Empty();if(SearchInput)SearchInput->SetText(FText::GetEmpty());}DexSearch=DexDraft.TrimStartAndEnd().Left(80);DexPage=0;}
  else if(Panel==TEXT("atlas")){if(Clear){AtlasDraft.Empty();if(SearchInput)SearchInput->SetText(FText::GetEmpty());}AtlasSearch=AtlasDraft.TrimStartAndEnd().Left(80);AtlasPage=0;}
  ActiveScroll=nullptr;SavedScrollOffset=0;bRestoreScroll=true;Refresh();
 }
 else if(Action==TEXT("collection_apply")||Action==TEXT("collection_clear"))
 {
  if(Action==TEXT("collection_clear")){CollectionDraft.Empty();CollectionVariety=CollectionVarietyDraft=0;if(CollectionSearchInput)CollectionSearchInput->SetText(FText::GetEmpty());if(CollectionVarietyInput)CollectionVarietyInput->SetSelectedIndex(0);}
  CollectionSearch=CollectionDraft.TrimStartAndEnd().Left(80);CollectionVariety=CollectionVarietyDraft;PC->ServerStorageQuery(0,CollectionSearch,NXTVarietyKey(CollectionVariety));Refresh();
 }
 else if(Action==TEXT("chat_filter")){Refresh();}
 else if(Action==TEXT("chat_mute")){const FString Name=Argument.ToLower();if(Name.Len()<=24&&Name!=PC->GetView().DisplayName.ToLower()&&MutedNames.Num()<1000)MutedNames.Add(Name);Refresh();}
 else if(Action==TEXT("chat_unmute")){MutedNames.Remove(Argument.ToLower());Refresh();}
 else if(Action==TEXT("toggle_sound")){bSoundExpanded=!bSoundExpanded;if(SoundContainer)SoundContainer->SetVisibility(bSoundExpanded?ESlateVisibility::Visible:ESlateVisibility::Collapsed);}
 else if(Action==TEXT("sound_apply")||Action==TEXT("sound_toggle")||Action==TEXT("sound_reset"))
 {
  auto* Audio=GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>();FString Error;bool Saved=false;
  if(Action==TEXT("sound_reset")){Saved=Audio->ResetPreferences(Error);AudioDraft=Audio->GetPreferences();}
  else{if(Action==TEXT("sound_toggle")){if(Argument==TEXT("muted"))AudioDraft.bMuted=!AudioDraft.bMuted;else if(Argument==TEXT("unfocused"))AudioDraft.bMuteUnfocused=!AudioDraft.bMuteUnfocused;else if(Argument==TEXT("lowhp"))AudioDraft.bLowHP=!AudioDraft.bLowHP;else if(Argument==TEXT("chat"))AudioDraft.bChat=!AudioDraft.bChat;}Saved=Audio->SetPreferences(AudioDraft,Error);}
  SoundResult=Saved?TEXT("Sound settings saved on this computer."):Error;VolumeInputs.Empty();VolumeLabels.Empty();
  if(!PC->IsJoined()&&SoundContainer){auto* Container=SoundContainer.Get();VolumeInputs.Empty();VolumeLabels.Empty();Container->ClearChildren();SoundPanel(Container);}else Refresh();
 }
 else if(Action==TEXT("admin_execute"))
 {
  if(!PC->HasAuthority()||!PC->IsLocalController())return;
  const FString Command=AdminDraft.TrimStartAndEnd().Left(1024);AdminDraft.Empty();if(AdminInput)AdminInput->SetText(FText::GetEmpty());
  ClearAdminOutput();AdminResult=GetGameInstance()->GetSubsystem<UNXTAdminSubsystem>()->ExecuteHostCommand(PC,Command).Left(32768);Refresh();
 }
 else if(Action==TEXT("admin_clear")){AdminDraft.Empty();ClearAdminOutput();if(AdminInput)AdminInput->SetText(FText::GetEmpty());Refresh();}
 else if(Action==TEXT("refresh_rivals"))PC->ServerRequestRivals();
 else if(Action==TEXT("ranked_page"))PC->ServerRankingQuery(FCString::Atoi(*Argument),bPersonalRankings);
 else if(Action==TEXT("ranked_view")){bActivityRankings=Argument==TEXT("activity");bPersonalRankings=Argument==TEXT("personal");if(bActivityRankings)PC->ServerRivalActivityQuery(0);else PC->ServerRankingQuery(0,bPersonalRankings);Refresh();}
 else if(Action==TEXT("activity_page"))PC->ServerRivalActivityQuery(FCString::Atoi(*Argument));
 else if(Action==TEXT("journal_refresh"))PC->ServerJournalQuery();
 else if(Action==TEXT("pokemon_details")){ExpandedCreatureId=ExpandedCreatureId==Argument?FString():Argument;LearnsetPage=0;Refresh();}
 else if(Action==TEXT("learnset_page")){LearnsetPage=FMath::Clamp(FCString::Atoi(*Argument),0,100);Refresh();}
 else if(Action==TEXT("world_inspect"))PC->InspectTrainerAtCursor();
 else if(Action==TEXT("zoom_in")||Action==TEXT("zoom_out"))PC->AdjustCameraZoom(Action==TEXT("zoom_in")?1:-1);
 else if(Action==TEXT("inspect_player")||Action==TEXT("inspect_rival"))PC->RequestTrainerInspectionByName(Argument,Action==TEXT("inspect_rival"));
 else if(Action==TEXT("interact"))PC->InteractNearest();
 else if(Action==TEXT("action"))PC->SendAction(Argument);
 else if(Action==TEXT("player_save"))PC->SendAction(TEXT("save"));
 else if(Action==TEXT("swap_storage_selected"))PC->SendAction(TEXT("swap_storage"),SelectedItemTarget()+TEXT(":")+Argument);
 else if(Action==TEXT("save")&&PC->HasAuthority()){auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();Store->FlushPendingSaves();PC->ClientNotice_Implementation(Store->GetLastPersistenceError().IsEmpty()?TEXT("Host accounts saved."):Store->GetLastPersistenceError());}
 else if(Action==TEXT("catch"))PC->SendAction(TEXT("capture"),Argument);
 else if(Action==TEXT("lead"))PC->SendAction(TEXT("switch"),Argument);
 else if(Action==TEXT("item"))PC->SendAction(TEXT("use_item"),Argument+TEXT(":")+SelectedItemTarget()+TEXT(":")+FString::FromInt(MoveInput?MoveInput->GetSelectedIndex():0));
 else if(Action==TEXT("item_evolve")){FString Key,Into;if(Argument.Split(TEXT("|"),&Key,&Into))PC->SendAction(TEXT("use_item"),Key+TEXT(":")+SelectedItemTarget()+TEXT(":")+Into);}
 else if(Action==TEXT("remember_selected"))PC->SendAction(TEXT("remember"),Argument+TEXT(":")+FString::FromInt(MoveInput?MoveInput->GetSelectedIndex():0));
 else if(Action==TEXT("give_mail")){FString Arg=Argument+TEXT(":")+SelectedItemTarget();if(MailInput&&!MailInput->GetText().IsEmpty())Arg+=TEXT(":")+MailInput->GetText().ToString();PC->SendAction(TEXT("give_item"),Arg);}
 else if(Action==TEXT("give_reserve_selected"))PC->SendAction(TEXT("give_reserve"),Argument+TEXT(":")+SelectedItemTarget());
 else if(Action==TEXT("feed_block")){FString Target=SelectedItemTarget();const bool Stored=Target.RemoveFromStart(TEXT("s"));PC->SendAction(TEXT("field_service"),TEXT("pokeblockcas|feed|")+Argument+(Stored?TEXT("|storage|"):TEXT("|party|"))+Target);}
 else if(Action==TEXT("buy_selected")||Action==TEXT("sell_selected"))PC->SendAction(Action==TEXT("buy_selected")?TEXT("buy"):TEXT("sell"),Argument+TEXT(":")+(QuantityInput?QuantityInput->GetSelectedOption():TEXT("1")));
 else if(Action==TEXT("give"))PC->SendAction(TEXT("give_item"),Argument+TEXT(":")+SelectedItemTarget());
 else if(Action==TEXT("bag_pocket")){BagPocket=FMath::Clamp(FCString::Atoi(*Argument),0,5);BagDraft.Empty();BagSearch.Empty();if(FilterInput)FilterInput->SetSelectedIndex(BagPocket);if(SearchInput)SearchInput->SetText(FText::GetEmpty());PC->ServerReserveQuery(0,BagSearch,BagSort);Refresh();}
 else if(Action==TEXT("field_reserve_page"))PC->ServerReserveQuery(FCString::Atoi(*Argument),BagSearch,BagSort);
 else if(Action==TEXT("storage_page"))PC->ServerStoragePage(FCString::Atoi(*Argument));
 else if(Action==TEXT("atlas_page")){AtlasPage=FMath::Clamp(FCString::Atoi(*Argument),0,39);Refresh();}
 else if(Action==TEXT("atlas_travel")){PC->SendAction(TEXT("field_travel"),Argument);}
 else if(Action==TEXT("dex_cry")){GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>()->PlayCry(Argument);}
 else if(Action==TEXT("dex_page")){DexPage=FMath::Clamp(FCString::Atoi(*Argument),0,36);Refresh();}
 else if(Action==TEXT("send_chat")){if(ChatInput){const FString Message=ChatInput->GetText().ToString();ChatInput->SetText(FText::GetEmpty());ChatDraft.Empty();PC->ServerSocial(TEXT("chat"),Message,Argument,0);}}
 else if(Action==TEXT("invite_trade")||Action==TEXT("invite_duel"))PC->ServerSocial(TEXT("invite"),Argument,Action==TEXT("invite_trade")?TEXT("trade"):TEXT("challenge"),0);
 else if(Action==TEXT("accept")||Action==TEXT("decline"))PC->ServerSocial(Action,Argument,TEXT(""),0);
 else if(Action.StartsWith(TEXT("trade_")))TradeDispatch(Action,Argument);
 else if(Action==TEXT("field_command")){TSharedPtr<FJsonObject> O;if(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Argument),O)&&O)PC->SendAction(O->GetStringField(TEXT("action")),O->GetStringField(TEXT("arg")));}
 else if(Action==TEXT("copy_join")&&PC->HasAuthority()&&PC->IsLocalController()){FString Code,Error;const auto* S=GetDefault<UNXTSettings>();if(GetGameInstance()->GetSubsystem<UNXTTransport>()->MakeJoinCode(S->PublicHost+TEXT(":")+FString::FromInt(S->GamePort),Code,Error)){FPlatformApplicationMisc::ClipboardCopy(*Code);PC->ClientNotice_Implementation(TEXT("Configured server address copied."));}else PC->ClientNotice_Implementation(Error);}
 else if(Action==TEXT("trainer_battle")){PC->DismissDialogue();PC->SendAction(Action,Argument);}
 else PC->SendAction(Action,Argument);
}

void UNXTMainWidget::CreatureImage(UPanelWidget* Parent,const FNXTCreature& Creature,float Size)
{
 auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();if(!Data->Root)return;
 const TSharedPtr<FJsonObject>* Species=nullptr;if(!Data->Root->GetObjectField(TEXT("species"))->TryGetObjectField(Creature.Species,Species))return;
 FString File;(*Species)->TryGetStringField(TEXT("front"),File);const TSharedPtr<FJsonObject>* Varieties=nullptr;const TSharedPtr<FJsonObject>* Variety=nullptr;
 if((*Species)->TryGetObjectField(TEXT("varieties"),Varieties)&&(*Varieties)->TryGetObjectField(Creature.Variety,Variety))(*Variety)->TryGetStringField(TEXT("front"),File);
 const TArray<TSharedPtr<FJsonValue>>* ArtBox=nullptr;
 const auto& Art=Data->GetSpriteBounds();
 if(Art&&Art->TryGetArrayField(File,ArtBox)&&ArtBox->IsEmpty())File=TEXT("items/kanto/4.png");
 auto* Texture=LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(File));if(!Texture)return;
 auto* Image=WidgetTree->ConstructWidget<UImage>();Image->SetBrushFromTexture(Texture);
 auto* Bounds=WidgetTree->ConstructWidget<USizeBox>();Bounds->SetWidthOverride(Size);Bounds->SetHeightOverride(Size);
 Bounds->AddChild(Image);Bounds->SetVisibility(ESlateVisibility::HitTestInvisible);
 auto* Outer=Parent->AddChild(Bounds);
 if(auto* Cell=Cast<UVerticalBoxSlot>(Outer))Cell->SetHorizontalAlignment(HAlign_Center);
 if(auto* Cell=Cast<UHorizontalBoxSlot>(Outer))Cell->SetVerticalAlignment(VAlign_Center);
}
void UNXTMainWidget::RegionChanged(FString,ESelectInfo::Type)
{
 if(!StarterInput)return;const int32 Previous=StarterInput->GetSelectedIndex();if(StarterInput->GetOptionCount()!=6){StarterInput->ClearOptions();for(const auto* Name:{TEXT("Bulbasaur"),TEXT("Charmander"),TEXT("Squirtle"),TEXT("Chikorita"),TEXT("Cyndaquil"),TEXT("Totodile")})StarterInput->AddOption(Name);}StarterInput->SetSelectedIndex(FMath::Clamp(Previous<0?StarterSelection:Previous,0,5));
}
namespace
{
 TSharedPtr<FJsonObject> NXTUIJson(const FString& S){TSharedPtr<FJsonObject> O;if(!S.IsEmpty())FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(S),O);return O;}
 FString NXTUIEncode(const TSharedPtr<FJsonObject>& O){FString S;if(O)FJsonSerializer::Serialize(O.ToSharedRef(),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&S));return S;}
}
FString UNXTMainWidget::CreatureName(const FNXTCreature& C)const
{
 auto* D=GetGameInstance()->GetSubsystem<UNXTWorldData>();const TSharedPtr<FJsonObject>* S=nullptr;return D&&D->Root&&D->Root->GetObjectField(TEXT("species"))->TryGetObjectField(C.Species,S)?(*S)->GetStringField(TEXT("name")):C.Species;
}
void UNXTMainWidget::SelectTargets(UPanelWidget* Box,bool Moves,bool Quantity)
{
 const auto* PC=Cast<ANXTPlayerController>(GetOwningPlayer());if(!PC)return;
 Text(Box,TEXT("Target Pokémon"),14);TargetPicker(Box,false);
 if(Moves){Text(Box,TEXT("Move slot for PP items"),14);MoveInput=WidgetTree->ConstructWidget<UNXTChoice>();for(int32 I=0;I<4;++I)MoveInput->AddOption(TEXT("Move ")+FString::FromInt(I+1));MoveInput->SetSelectedIndex(FMath::Clamp(MoveSelection,0,3));Box->AddChild(MoveInput);}
 if(Quantity){QuantityInput=WidgetTree->ConstructWidget<UNXTChoice>();for(auto V:{TEXT("1"),TEXT("5"),TEXT("10"),TEXT("25"),TEXT("99")})QuantityInput->AddOption(V);QuantityInput->SetSelectedIndex(FMath::Clamp(QuantitySelection,0,4));Box->AddChild(QuantityInput);}
}
void UNXTMainWidget::ShowCommands(UPanelWidget* Box)
{
 auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());auto State=NXTUIJson(PC->GetFieldState());if(!State){Text(Box,TEXT("Waiting for your field actions…"));return;}
 const TArray<TSharedPtr<FJsonValue>>* Commands=nullptr;if(!State->TryGetArrayField(TEXT("commands"),Commands))return;
 for(auto V:*Commands){auto O=V->AsObject();if(!O)continue;FString Label,Reason;O->TryGetStringField(TEXT("label"),Label);O->TryGetStringField(TEXT("reason"),Reason);bool Enabled=true;O->TryGetBoolField(TEXT("enabled"),Enabled);auto* B=Button(Box,Label,TEXT("field_command"),NXTUIEncode(O));B->SetIsEnabled(Enabled);if(!Enabled&&!Reason.IsEmpty())Text(Box,Reason,13,FLinearColor(.65f,.72f,.8f));}
}
void UNXTMainWidget::ExtendedPanel(UPanelWidget* Box,const FString& Kind)
{
 auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();const auto& Profile=PC->GetView();
 if(Kind==TEXT("journal")){JournalPanel(Box);return;}
 if(Kind==TEXT("inspect")){TrainerInspectionPanel(Box);return;}
 if(Kind==TEXT("ranked"))
 {
  if(bActivityRankings){ActivityPanel(Box);return;}
  const auto& Page=PC->GetRankingPage();Text(Box,bPersonalRankings?TEXT("YOUR RIVALRIES"):TEXT("WORLD RANKINGS"),24,FLinearColor(.98f,.77f,.28f));Text(Box,FString::Printf(TEXT("Your rating %d · %d wins · %d losses"),Profile.CompetitiveRating,Profile.CompetitiveWins,Profile.CompetitiveLosses));
  if(Page.HumanRank>0)Text(Box,FString::Printf(TEXT("Your position in the combined ladder: #%d"),Page.HumanRank),16);
  auto* Tabs=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Tabs);Button(Tabs,TEXT("Players & rivals"),TEXT("ranked_view"),TEXT("mixed"));Button(Tabs,TEXT("Personal rivalries"),TEXT("ranked_view"),TEXT("personal"));Button(Tabs,TEXT("Activity"),TEXT("ranked_view"),TEXT("activity"));
  Text(Box,FString::Printf(TEXT("%d persistent rivals · Average rating %.0f · Top rating %d"),Page.RivalPopulation,Page.AverageRivalRating,Page.TopRivalRating),13);
  Text(Box,FString::Printf(TEXT("Rival results: %lld wins · %lld losses"),static_cast<long long>(Page.TotalRivalWins),static_cast<long long>(Page.TotalRivalLosses)),13);
  auto TrainerRow=[&](const FNXTRankedEntry& R,int32 Rank){auto* Record=NXTInset(WidgetTree,Box,Rank<=3?NXTUITheme::Sun():NXTUITheme::Edge());Text(Record,FString::Printf(TEXT("#%d  %s · %s · %d"),Rank,*R.Name,*R.Tier,R.Rating),18);Text(Record,FString::Printf(TEXT("%s · %d wins · %d losses"),R.bAutonomous?TEXT("Rival trainer"):TEXT("Player"),R.Wins,R.Losses),14);if(R.bAutonomous){Text(Record,FString::Printf(TEXT("%d Pokémon owned"),R.Owned),13);Button(Record,R.bBusy?TEXT("In battle"):TEXT("Ranked challenge"),TEXT("rival"),FString::FromInt(R.RivalId))->SetIsEnabled(!R.bBusy&&R.RivalId>0);}else if(R.Name!=Profile.DisplayName)Text(Record,TEXT("Meet this player nearby to trade or challenge."),13);return Record;};
  if(Page.bPersonal!=bPersonalRankings){Text(Box,TEXT("Loading the selected ranking view…"),15);return;}
  int32 Rank=Page.Page*25+1;
  if(bPersonalRankings){for(const auto& R:Page.Rivalries){auto* Record=TrainerRow(R.Trainer,Rank++);Text(Record,FString::Printf(TEXT("Your rivalry: %d battles · %d wins · %d losses · Rivalry %d"),R.Battles,R.HumanWins,R.BotWins,R.Rivalry),15,FLinearColor(.74f,.87f,.98f));if(R.LastBattle>0)Text(Record,TEXT("Last battle: ")+FDateTime::FromUnixTimestamp(R.LastBattle).ToString(TEXT("%Y-%m-%d %H:%M UTC")),12);}if(Page.Rivalries.IsEmpty())Text(Box,TEXT("Challenge rival trainers to build your personal rivalry records."),15);}
  else{for(const auto& R:Page.Entries)TrainerRow(R,Rank++);if(Page.Entries.IsEmpty())Text(Box,TEXT("No ranked trainers are available yet."),15);}
  if(Page.Page>0)Button(Box,TEXT("Previous"),TEXT("ranked_page"),FString::FromInt(Page.Page-1));if((Page.Page+1)*25<Page.Total)Button(Box,TEXT("Next"),TEXT("ranked_page"),FString::FromInt(Page.Page+1));Button(Box,TEXT("Refresh rankings"),TEXT("ranked_page"),FString::FromInt(Page.Page));return;
 }
 if(Kind==TEXT("dialogue"))
 {
  auto Trainer=NXTUIJson(PC->GetTrainerPreview());
  Text(Box,Trainer?Trainer->GetStringField(TEXT("name")):TEXT("CONVERSATION"),24,NXTUITheme::Sun());
  auto* Speech=WidgetTree->ConstructWidget<UBorder>();NXTUITheme::Plate(Speech,NXTUITheme::Ivory(),NXTUITheme::Hex(0xE8AD51),12,3);
  Speech->SetPadding(FMargin(16,13));Box->AddChild(Speech);
  Text(Speech,PC->GetDialogue(),17,NXTUITheme::Ink());
  if(Trainer)
  {
   for(auto V:Trainer->GetArrayField(TEXT("team")))
   {
    auto O=V->AsObject();FNXTCreature C;C.Species=O->GetStringField(TEXT("species"));
    auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Row);
    CreatureImage(Row,C,68);
    auto* NameBlock=WidgetTree->ConstructWidget<UVerticalBox>();NXTCell(Row,NameBlock,true,FMargin(10,0));
    Text(NameBlock,CreatureName(C)+TEXT(" · Lv.")+FString::FromInt(O->GetIntegerField(TEXT("level"))),17);
   }
   Button(Box,TEXT("Challenge trainer"),TEXT("trainer_battle"),FString::FromInt(Trainer->GetIntegerField(TEXT("object"))));
  }
  else ShowCommands(Box);
  return;
 }
 if(Kind==TEXT("field")){Text(Box,TEXT("FIELD ACTIONS"),26,FLinearColor(.98f,.77f,.28f));Button(Box,TEXT("Open Adventure Journal"),TEXT("panel"),TEXT("journal"));ShowCommands(Box);return;}
 if(Kind==TEXT("help"))
 {
  Text(Box,TEXT("CONTROLS & ADVENTURE GUIDE"),24,FLinearColor(.98f,.77f,.28f));
  const TCHAR* Titles[]={TEXT("Explore"),TEXT("Your partners"),TEXT("Varieties"),TEXT("Battles"),TEXT("Travel"),TEXT("Surf"),TEXT("Cut"),TEXT("Route 36"),TEXT("Trade & duel"),TEXT("Saving"),TEXT("Chat & sound")};
  const TCHAR* Notes[]={TEXT("Use WASD or arrows to move, E for nearby people, pickups or switches, and click a trainer to inspect their first partner. Use +/− to zoom, F11 for fullscreen, P for party, B for Bag, M for atlas, J for journal, G for Pokédex, H for this guide and Enter for chat. Search for wild Pokémon on encounter terrain."),TEXT("Party shows moves, stats, held items and earned growth choices. Changing your lead changes your follower. Visit a Pokémon Center PC or nurse to deposit, withdraw and exchange stored partners."),TEXT("Normal, Ancient, Metallic, Shiny, Mystic and Shadow identities persist through captures, trading and evolution. Search your collection by variety; followers use their normal field sprites with variety markers."),TEXT("Choose a move, switch partners or use an allowed item. Throw balls in wild encounters. Friendly player duels preserve your adventure party and Bag; conceding gives the opponent the win."),TEXT("Earn two Gym badges to unlock Travel Pass waypoints. The atlas lets you return to discovered outdoor destinations and either starting town. Enter interiors through their doors."),TEXT("Kanto requires Koga’s Soul Badge; Johto requires Morty’s Fog Badge. Bring a Water-type partner to a legal shoreline and select Surf. No HM move is needed. Step onto land to dismount."),TEXT("Defeat Misty in Kanto or Bugsy in Johto to unlock that region’s Cut ability. Interact with a small Cut tree. Cleared obstacles belong to your character only."),TEXT("Whitney’s Plain Badge earns your SquirtBottle. Use it at the odd tree on Route 36, then defeat or capture Sudowoodo to clear your personal path."),TEXT("Open Nearby trainers to invite someone close by to trade or duel. Trades require both trainers to lock and confirm the same offer. Rival rankings show player and bot results plus your personal rivalry records."),TEXT("Progress saves on the host. Save my character requests another save; reconnect with the same account to continue. Your computer does not own the server’s account data."),TEXT("Chat can display General, Trade or both. Mute/unmute only changes your local session. Sound controls provide your own master/music/effects/cry mix and focus, low-HP and chat options.")};
  for(int32 I=0;I<static_cast<int32>(UE_ARRAY_COUNT(Titles));++I)
  {
   auto* Topic=NXTInset(WidgetTree,Box);
   Text(Topic,Titles[I],18,NXTUITheme::Mint());Text(Topic,Notes[I],14);
  }return;
 }
 if(Kind==TEXT("atlas"))
 {
  auto Field=NXTUIJson(PC->GetFieldState());bool AlphaAtlas=false;if(Field)Field->TryGetBoolField(TEXT("alphaAtlas"),AlphaAtlas);
  Text(Box,TEXT("WORLD ATLAS"),26,FLinearColor(.98f,.77f,.28f));Text(Box,AlphaAtlas?TEXT("Free exploration is enabled by this host. Travel to any available map."):Profile.Badges.Num()>=2?TEXT("Use discovered outdoor waypoints or either starting town. Enter interiors through their doors."):TEXT("Explore on foot and earn two Gym badges to unlock waypoint travel."),14);
  SearchInput=Input(Box,TEXT("Search a town, route, cave or map ID"),AtlasDraft);FilterInput=WidgetTree->ConstructWidget<UNXTChoice>();for(auto Label:{TEXT("Towns & routes"),TEXT("Kanto · FireRed"),TEXT("Johto / Sigma"),TEXT("All extracted maps")})FilterInput->AddOption(Label);FilterInput->SetSelectedIndex(AtlasRegion);Box->AddChild(FilterInput);Button(Box,TEXT("Search atlas"),TEXT("filter_apply"));Button(Box,TEXT("Clear search"),TEXT("filter_clear"));
  TSet<FString> Visited;const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;if(Field&&Field->TryGetArrayField(TEXT("visited"),Rows))for(const auto& V:*Rows)Visited.Add(V->AsString());TArray<FString> IDs;if(Data->Root)for(const auto& Pair:Data->Root->GetObjectField(TEXT("maps"))->Values){const FString Id(*Pair.Key);auto M=Pair.Value->AsObject();if(!M)continue;double Type=0;M->TryGetNumberField(TEXT("mapType"),Type);bool Playable=true;M->TryGetBoolField(TEXT("playable"),Playable);FString Name;M->TryGetStringField(TEXT("name"),Name);if((AtlasRegion!=3&&!Playable)||(AtlasRegion==0&&(Type<1||Type>3))||(AtlasRegion==1&&!Id.StartsWith(TEXT("kanto_")))||(AtlasRegion==2&&!Id.StartsWith(TEXT("johto_")))||(!AtlasSearch.IsEmpty()&&!(Name+TEXT(" ")+Id).Contains(AtlasSearch,ESearchCase::IgnoreCase)))continue;IDs.Add(Id);}
  auto Home=[](const FString& Id){return Id==TEXT("kanto_3_0")||Id==TEXT("johto_3_0");};IDs.Sort([&](const FString& A,const FString& B){if(Home(A)!=Home(B))return Home(A);const int32 Order=Data->Map(A)->GetStringField(TEXT("name")).Compare(Data->Map(B)->GetStringField(TEXT("name")),ESearchCase::IgnoreCase);return Order?Order<0:A<B;});AtlasPage=FMath::Clamp(AtlasPage,0,FMath::Max(0,(IDs.Num()-1)/24));Text(Box,FString::Printf(TEXT("%d destinations · Page %d"),IDs.Num(),AtlasPage+1),14);
  for(int32 I=AtlasPage*24;I<FMath::Min(AtlasPage*24+24,IDs.Num());++I){const FString& Id=IDs[I];auto M=Data->Map(Id);double Type=0;M->TryGetNumberField(TEXT("mapType"),Type);bool Playable=true;M->TryGetBoolField(TEXT("playable"),Playable);const bool Outdoors=Type>=1&&Type<=3,Known=Visited.Contains(Id)||Home(Id),Allowed=Playable&&(AlphaAtlas||(Outdoors&&Known&&Profile.Badges.Num()>=2));auto* Destination=NXTInset(WidgetTree,Box,Allowed?NXTUITheme::Mint():NXTUITheme::Edge());Text(Destination,M->GetStringField(TEXT("name")),19,FLinearColor(.98f,.84f,.46f));Text(Destination,(Id.StartsWith(TEXT("kanto_"))?TEXT("Kanto · "):TEXT("Johto / Sigma · "))+Id,12);Text(Destination,!Playable?TEXT("Unavailable"):AlphaAtlas?TEXT("Free exploration available"):!Outdoors?TEXT("Enter through its door"):!Known?TEXT("Not yet visited"):Profile.Badges.Num()<2?TEXT("Discovered · Travel Pass required"):TEXT("Waypoint ready"),14);Button(Destination,TEXT("Travel to waypoint"),TEXT("atlas_travel"),Id)->SetIsEnabled(Allowed);}
  if(IDs.IsEmpty())Text(Box,TEXT("No destinations match this search."),15);if(AtlasPage>0)Button(Box,TEXT("Previous page"),TEXT("atlas_page"),FString::FromInt(AtlasPage-1));if((AtlasPage+1)*24<IDs.Num())Button(Box,TEXT("Next page"),TEXT("atlas_page"),FString::FromInt(AtlasPage+1));return;
 }
 if(Kind==TEXT("storage"))
 {
  Text(Box,TEXT("POKÉMON STORAGE"),26,FLinearColor(.98f,.77f,.28f));Text(Box,TEXT("Stand by a Pokémon Center PC or nurse to withdraw or deposit."),15);CollectionControls(Box);
  const int32 Page=PC->GetStoragePageNumber();Text(Box,FString::Printf(TEXT("%d matching stored Pokémon · Page %d"),PC->GetStorageTotal(),Page+1));
  for(int32 I=0;I<PC->GetStoragePage().Num();++I)
  {
   const int32 Index=NXTStorageIndex(PC,I);if(Index==INDEX_NONE)continue;
   const auto& C=PC->GetStoragePage()[I];
   auto* Record=NXTInset(WidgetTree,Box);
   auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Record->AddChild(Row);
   CreatureImage(Row,C,68);
   auto* Info=WidgetTree->ConstructWidget<UVerticalBox>();NXTCell(Row,Info,true,FMargin(9,0));
   Text(Info,CreatureName(C)+TEXT(" · Lv.")+FString::FromInt(C.Level),18);
   Text(Info,FString::Printf(TEXT("PC %d   ·   %s"),Index+1,*C.Variety),14,NXTUITheme::Mint());
   auto* Withdraw=Button(Row,TEXT("Withdraw"),TEXT("withdraw"),FString::FromInt(Index));
   if(auto* Cell=Cast<UHorizontalBoxSlot>(Withdraw->Slot))Cell->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
  }
  if(PC->GetStoragePage().IsEmpty())Text(Box,TEXT("No stored Pokémon match this view."),15);
  if(Page>0)Button(Box,TEXT("Previous page"),TEXT("storage_page"),FString::FromInt(Page-1));if((Page+1)*24<PC->GetStorageTotal())Button(Box,TEXT("Next page"),TEXT("storage_page"),FString::FromInt(Page+1));Button(Box,TEXT("Refresh storage"),TEXT("storage_page"),FString::FromInt(Page));return;
 }
 if(Kind==TEXT("dex"))
 {
  Text(Box,TEXT("POKÉDEX"),26,FLinearColor(.98f,.77f,.28f));if(!Data->Root)return;auto Catalog=Data->Root->GetObjectField(TEXT("species"));
  SearchInput=Input(Box,TEXT("Search discovered Pokémon"),DexDraft);FilterInput=WidgetTree->ConstructWidget<UNXTChoice>();for(auto Label:{TEXT("All discoveries"),TEXT("Caught"),TEXT("Seen, not caught")})FilterInput->AddOption(Label);FilterInput->SetSelectedIndex(DexFilter);Box->AddChild(FilterInput);
  SortInput=WidgetTree->ConstructWidget<UNXTChoice>();SortInput->AddOption(TEXT("All varieties"));for(int32 I=1;I<7;++I)SortInput->AddOption(NXTVarieties[I]);SortInput->SetSelectedIndex(DexVariety);Box->AddChild(SortInput);Button(Box,TEXT("Apply Pokédex filters"),TEXT("filter_apply"));Button(Box,TEXT("Clear search"),TEXT("filter_clear"));
  auto Field=NXTUIJson(PC->GetFieldState());TSet<FString> Seen,Caught;const TArray<TSharedPtr<FJsonValue>>* List=nullptr;if(Field&&Field->TryGetArrayField(TEXT("seenSpecies"),List))for(auto V:*List)Seen.Add(V->AsString());if(Field&&Field->TryGetArrayField(TEXT("caughtSpecies"),List))for(auto V:*List){Caught.Add(V->AsString());Seen.Add(V->AsString());}
  const TSharedPtr<FJsonObject>* SeenMasks=nullptr;const TSharedPtr<FJsonObject>* CaughtMasks=nullptr;if(Field){Field->TryGetObjectField(TEXT("seenVarieties"),SeenMasks);Field->TryGetObjectField(TEXT("caughtVarieties"),CaughtMasks);}
  TArray<FString> Keys;for(const auto& Entry:Catalog->Values){const FString Key(*Entry.Key);double SM=0,CM=0;if(SeenMasks)(*SeenMasks)->TryGetNumberField(Key,SM);if(CaughtMasks)(*CaughtMasks)->TryGetNumberField(Key,CM);FString Name;Entry.Value->AsObject()->TryGetStringField(TEXT("name"),Name);if(NXTUIRules::DexVisible(Seen.Contains(Key),Caught.Contains(Key),DexFilter,uint32(SM),uint32(CM),DexVariety)&&(DexSearch.IsEmpty()||(Name+TEXT(" ")+Key).Contains(DexSearch,ESearchCase::IgnoreCase)))Keys.Add(Key);}
  Keys.Sort([&](const FString& A,const FString& B){return Catalog->GetObjectField(A)->GetStringField(TEXT("name")).Compare(Catalog->GetObjectField(B)->GetStringField(TEXT("name")),ESearchCase::IgnoreCase)<0;});DexPage=FMath::Clamp(DexPage,0,FMath::Max(0,(Keys.Num()-1)/24));const int32 Start=DexPage*24;
  Text(Box,FString::Printf(TEXT("%d seen · %d caught · %d matching discoveries"),Seen.Num(),Caught.Num(),Keys.Num()),16);if(Keys.IsEmpty())Text(Box,TEXT("No discoveries match. Explore the world or change your filters."),15);
  for(int32 I=Start;I<FMath::Min(Start+24,Keys.Num());++I)
  {
   FNXTCreature C;C.Species=Keys[I];
   const bool Owned=Caught.Contains(C.Species);
   auto* Record=NXTInset(WidgetTree,Box,Owned?NXTUITheme::Mint():NXTUITheme::Edge());
   auto* Head=WidgetTree->ConstructWidget<UHorizontalBox>();Record->AddChild(Head);CreatureImage(Head,C,76);
   auto* Details=WidgetTree->ConstructWidget<UVerticalBox>();NXTCell(Head,Details,true,FMargin(8,0));
   Text(Details,CreatureName(C),18);Text(Details,Owned?TEXT("Caught"):TEXT("Seen"),14,Owned?NXTUITheme::Mint():NXTUITheme::Mist());
   auto* Cry=Button(Head,TEXT("Play cry"),TEXT("dex_cry"),C.Species);
   if(auto* Cell=Cast<UHorizontalBoxSlot>(Cry->Slot))Cell->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
   const auto S=Catalog->GetObjectField(C.Species);const TSharedPtr<FJsonObject>* Varieties=nullptr;
   if(S->TryGetObjectField(TEXT("varieties"),Varieties))
   {
    auto* Row=WidgetTree->ConstructWidget<UWrapBox>();Row->SetInnerSlotPadding(FVector2D(8,4));Record->AddChild(Row);
    double SeenMask=0,CaughtMask=0;
    if(SeenMasks)(*SeenMasks)->TryGetNumberField(C.Species,SeenMask);
    if(CaughtMasks)(*CaughtMasks)->TryGetNumberField(C.Species,CaughtMask);
    for(int32 Bit=0;Bit<6;++Bit)
    {
     if(((int32(SeenMask)|int32(CaughtMask))&(1<<Bit))==0)continue;
     auto* Entry=WidgetTree->ConstructWidget<UVerticalBox>();Row->AddChild(Entry);
     C.Variety=NXTVarieties[Bit+1];CreatureImage(Entry,C,48);
     Text(Entry,C.Variety+((int32(CaughtMask)&(1<<Bit))?TEXT(" ●"):TEXT(" ○")),11)->SetJustification(ETextJustify::Center);
    }
   }
  }
  if(DexPage>0)Button(Box,TEXT("Previous page"),TEXT("dex_page"),FString::FromInt(DexPage-1));if(Start+24<Keys.Num())Button(Box,TEXT("Next page"),TEXT("dex_page"),FString::FromInt(DexPage+1));return;
 }
 if(Kind==TEXT("chat"))
 {
  Text(Box,TEXT("WORLD CHAT"),26,FLinearColor(.98f,.77f,.28f));FilterInput=WidgetTree->ConstructWidget<UNXTChoice>();for(auto Label:{TEXT("All channels"),TEXT("General"),TEXT("Trade")})FilterInput->AddOption(Label);FilterInput->SetSelectedIndex(ChatChannel);Box->AddChild(FilterInput);Button(Box,TEXT("Show channel"),TEXT("chat_filter"));
  TSet<FString> Senders;for(const auto& S:PC->GetChatMessages()){auto O=NXTUIJson(S);if(!O)continue;const FString Name=O->GetStringField(TEXT("name")),Channel=O->GetStringField(TEXT("channel"));if(MutedNames.Contains(Name.ToLower())||(ChatChannel==1&&Channel!=TEXT("general"))||(ChatChannel==2&&Channel!=TEXT("trade")))continue;auto* Message=NXTInset(WidgetTree,Box,Channel==TEXT("trade")?NXTUITheme::Sun():NXTUITheme::Edge());Text(Message,Name+TEXT("   ·   ")+Channel.ToUpper(),13,Channel==TEXT("trade")?NXTUITheme::Sun():NXTUITheme::Mint());Text(Message,O->GetStringField(TEXT("message")),15);if(Name!=Profile.DisplayName)Senders.Add(Name);}
  ChatInput=Input(Box,TEXT("Message · maximum 240 characters"),ChatDraft);ChatInput->OnTextCommitted.AddDynamic(this,&UNXTMainWidget::ChatCommitted);auto* Channels=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Channels);Button(Channels,TEXT("Send to General"),TEXT("send_chat"),TEXT("general"));Button(Channels,TEXT("Send to Trade"),TEXT("send_chat"),TEXT("trade"));
  Text(Box,TEXT("Local chat controls"),18);TArray<FString> Names=Senders.Array();Names.Sort();for(const auto& Name:Names)Button(Box,TEXT("Mute ")+Name,TEXT("chat_mute"),Name);Names=MutedNames.Array();Names.Sort();for(const auto& Name:Names)Button(Box,TEXT("Unmute ")+Name,TEXT("chat_unmute"),Name);if(MutedNames.IsEmpty())Text(Box,TEXT("No trainers muted. Muting affects this local session only."),13);return;
 }
 if(Kind==TEXT("social"))
 {
  Text(Box,TEXT("NEARBY TRAINERS"),26,FLinearColor(.98f,.77f,.28f));Text(Box,TEXT("Trade or challenge a nearby available trainer."),15);auto O=NXTUIJson(PC->GetRosterState());const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
  if(O&&O->TryGetArrayField(TEXT("players"),Rows))for(auto V:*Rows)
  {
   auto R=V->AsObject();if(!R)continue;
   const FString Name=R->GetStringField(TEXT("name"));bool Busy=false;R->TryGetBoolField(TEXT("busy"),Busy);
   auto* Record=NXTInset(WidgetTree,Box);
   Text(Record,Name+(Busy?TEXT("  ·  Busy"):TEXT("")),18,Busy?NXTUITheme::Mist():NXTUITheme::Mint());
   Button(Record,TEXT("View first partner"),TEXT("inspect_player"),Name);
   auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Record->AddChild(Row);
   Button(Row,TEXT("Invite to trade"),TEXT("invite_trade"),Name)->SetIsEnabled(!Busy);
   Button(Row,TEXT("Challenge to duel"),TEXT("invite_duel"),Name)->SetIsEnabled(!Busy);
  }
  Button(Box,TEXT("Refresh nearby trainers"),TEXT("panel"),TEXT("social"));return;
 }
 if(Kind==TEXT("invite"))
 {
  auto O=NXTUIJson(PC->GetInviteState());if(!O)return;Text(Box,TEXT("TRAINER INVITATION"),26,FLinearColor(.98f,.77f,.28f));Text(Box,O->GetStringField(TEXT("name"))+TEXT(" invited you to ")+O->GetStringField(TEXT("kind"))+TEXT("."));Button(Box,TEXT("Accept"),TEXT("accept"),O->GetStringField(TEXT("id")));Button(Box,TEXT("Decline"),TEXT("decline"),O->GetStringField(TEXT("id")));return;
 }
 if(Kind==TEXT("trade"))
 {
  auto O=NXTUIJson(PC->GetTradeState());if(!O)return;Text(Box,TEXT("TRADE WITH ")+O->GetStringField(TEXT("other")),24,FLinearColor(.98f,.77f,.28f));
  Text(Box,TEXT("Both trainers lock the offer, then confirm the same exchange. Changing an offer clears both confirmations."),14);
  const TArray<TSharedPtr<FJsonValue>>* Offers=nullptr;
  if(O->TryGetArrayField(TEXT("offers"),Offers))for(const auto& V:*Offers)
  {
   const auto F=V->AsObject();const bool You=F->GetBoolField(TEXT("you"));
   auto* Offer=NXTInset(WidgetTree,Box,You?NXTUITheme::Mint():NXTUITheme::Sun());
   Text(Offer,You?TEXT("You offer"):TEXT("They offer"),20,You?NXTUITheme::Mint():NXTUITheme::Sun());
   Text(Offer,TEXT("Money   $")+FString::FromInt(F->GetIntegerField(TEXT("money"))),16);
   for(const auto& M:F->GetArrayField(TEXT("pokemon")))
   {
    const auto C=M->AsObject();FNXTCreature Mon;
    Mon.Species=C->GetStringField(TEXT("species"));Mon.Variety=C->GetStringField(TEXT("variety"));Mon.Level=C->GetIntegerField(TEXT("level"));
    auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Offer->AddChild(Row);CreatureImage(Row,Mon,64);
    auto* Info=WidgetTree->ConstructWidget<UVerticalBox>();NXTCell(Row,Info,true,FMargin(8,0));
    Text(Info,CreatureName(Mon)+TEXT(" · Lv.")+FString::FromInt(Mon.Level),17);
    Text(Info,Mon.Variety+TEXT(" · ")+Mon.Species,13);
   }
   for(const auto& Pair:F->GetObjectField(TEXT("items"))->Values)Text(Offer,FString(*Pair.Key)+TEXT(" × ")+FString::FromInt(Pair.Value->AsNumber()),15);
  }
  Text(Box,TEXT("Add or remove a party Pokémon"),18);for(const auto& C:Profile.Party)Button(Box,CreatureName(C)+TEXT(" · ")+C.Variety+TEXT(" · Lv.")+FString::FromInt(C.Level),TEXT("trade_pokemon"),C.Id);
  Text(Box,TEXT("Add or remove a stored Pokémon"),18);for(const auto& C:PC->GetStoragePage())Button(Box,CreatureName(C)+TEXT(" · Lv.")+FString::FromInt(C.Level),TEXT("trade_pokemon"),C.Id);Button(Box,TEXT("Load next storage page"),TEXT("storage_page"),FString::FromInt((PC->GetStoragePageNumber()+1)*24<PC->GetStorageTotal()?PC->GetStoragePageNumber()+1:0));
  MoneyDraft=MoneyDraft.Left(9);TradeMoneyInput=Input(Box,TEXT("Money offered"),MoneyDraft);Button(Box,TEXT("Set offered money"),TEXT("trade_money"));
  Text(Box,TEXT("Item offer quantity"),14);QuantityInput=WidgetTree->ConstructWidget<UNXTChoice>();for(auto Value:{TEXT("1"),TEXT("5"),TEXT("10"),TEXT("25"),TEXT("99"),TEXT("250"),TEXT("999")})QuantityInput->AddOption(Value);QuantityInput->SetSelectedIndex(FMath::Clamp(QuantitySelection,0,6));Box->AddChild(QuantityInput);
  for(auto Pair:Profile.Bag)if(Pair.Value>0){Button(Box,TEXT("Offer selected quantity: ")+Pair.Key+TEXT(" (owned ")+FString::FromInt(Pair.Value)+TEXT(")"),TEXT("trade_item_selected"),Pair.Key);Button(Box,TEXT("Remove ")+Pair.Key+TEXT(" from offer"),TEXT("trade_item"),Pair.Key+TEXT(":0"));}
  Button(Box,TEXT("Lock my offer"),TEXT("trade_lock"));auto* Confirm=Button(Box,TEXT("Confirm reviewed exchange"),TEXT("trade_confirm"));Confirm->SetIsEnabled(O->GetBoolField(TEXT("youReady"))&&O->GetBoolField(TEXT("otherReady")));Button(Box,TEXT("Cancel trade"),TEXT("trade_cancel"));
 }
}
void UNXTMainWidget::TradeDispatch(const FString& Action,const FString& Argument)
{
 auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());auto O=NXTUIJson(PC->GetTradeState());if(!O)return;FString ActualAction=Action,Arg=Argument;if(Action==TEXT("trade_item_selected")){ActualAction=TEXT("trade_item");Arg+=TEXT(":")+(QuantityInput?QuantityInput->GetSelectedOption():TEXT("1"));}if(Action==TEXT("trade_money"))Arg=TradeMoneyInput?TradeMoneyInput->GetText().ToString():TEXT("0");PC->ServerSocial(ActualAction,Arg,O->GetStringField(TEXT("id"))+TEXT("|")+O->GetStringField(TEXT("digest")),O->GetIntegerField(TEXT("revision")));
}

namespace NXTItemUI
{
using J=TSharedPtr<FJsonObject>;
J Object(const J& O,const FString& K){const J* V=nullptr;return O&&O->TryGetObjectField(K,V)?*V:nullptr;}
const TArray<TSharedPtr<FJsonValue>>& Array(const J& O,const FString& K){static const TArray<TSharedPtr<FJsonValue>> Empty;const TArray<TSharedPtr<FJsonValue>>* V=nullptr;return O&&O->TryGetArrayField(K,V)?*V:Empty;}
FString String(const J& O,const FString& K,const FString& D=FString()){FString S;return O&&O->TryGetStringField(K,S)?S:D;}
int32 Number(const J& O,const FString& K,int32 D=0){double N=0;return O&&O->TryGetNumberField(K,N)?static_cast<int32>(N):D;}
bool Boolean(const J& O,const FString& K,bool D=false){bool B=false;return O&&O->TryGetBoolField(K,B)?B:D;}
FString AbilityName(int32 Id){static const TCHAR* Names[]={TEXT("None"),TEXT("Stench"),TEXT("Drizzle"),TEXT("Speed Boost"),TEXT("Battle Armor"),TEXT("Sturdy"),TEXT("Damp"),TEXT("Limber"),TEXT("Sand Veil"),TEXT("Static"),TEXT("Volt Absorb"),TEXT("Water Absorb"),TEXT("Oblivious"),TEXT("Cloud Nine"),TEXT("Compound Eyes"),TEXT("Insomnia"),TEXT("Color Change"),TEXT("Immunity"),TEXT("Flash Fire"),TEXT("Shield Dust"),TEXT("Own Tempo"),TEXT("Suction Cups"),TEXT("Intimidate"),TEXT("Shadow Tag"),TEXT("Rough Skin"),TEXT("Wonder Guard"),TEXT("Levitate"),TEXT("Effect Spore"),TEXT("Synchronize"),TEXT("Clear Body"),TEXT("Natural Cure"),TEXT("Lightning Rod"),TEXT("Serene Grace"),TEXT("Swift Swim"),TEXT("Chlorophyll"),TEXT("Illuminate"),TEXT("Trace"),TEXT("Huge Power"),TEXT("Poison Point"),TEXT("Inner Focus"),TEXT("Magma Armor"),TEXT("Water Veil"),TEXT("Magnet Pull"),TEXT("Soundproof"),TEXT("Rain Dish"),TEXT("Sand Stream"),TEXT("Pressure"),TEXT("Thick Fat"),TEXT("Early Bird"),TEXT("Flame Body"),TEXT("Run Away"),TEXT("Keen Eye"),TEXT("Hyper Cutter"),TEXT("Pickup"),TEXT("Truant"),TEXT("Hustle"),TEXT("Cute Charm"),TEXT("Plus"),TEXT("Minus"),TEXT("Forecast"),TEXT("Sticky Hold"),TEXT("Shed Skin"),TEXT("Guts"),TEXT("Marvel Scale"),TEXT("Liquid Ooze"),TEXT("Overgrow"),TEXT("Blaze"),TEXT("Torrent"),TEXT("Swarm"),TEXT("Rock Head"),TEXT("Drought"),TEXT("Arena Trap"),TEXT("Vital Spirit"),TEXT("White Smoke"),TEXT("Pure Power"),TEXT("Shell Armor"),TEXT("Cacophony"),TEXT("Air Lock")};return Id>=0&&Id<static_cast<int32>(UE_ARRAY_COUNT(Names))?FString(Names[Id]):TEXT("Ability ")+FString::FromInt(Id);}
FString Six(const TArray<int32>& V){TArray<FString> Words;for(int32 I=0;I<6;++I)Words.Add(FString::FromInt(V.IsValidIndex(I)?V[I]:0));return FString::Join(Words,TEXT(" / "));}
}
void UNXTMainWidget::ItemTargetChanged(FString,ESelectInfo::Type)
{
 if(TargetInput){TargetSelection=TargetInput->GetSelectedIndex();if(ItemTargetIds.IsValidIndex(TargetSelection))SelectedTargetId=ItemTargetIds[TargetSelection];}
 // Rebuild after the combobox finishes broadcasting its selection delegate.
 if(Panel==TEXT("bag"))bRefreshRequested=true;
}
FString UNXTMainWidget::SelectedItemTarget()const
{
 const int32 I=TargetInput?TargetInput->GetSelectedIndex():INDEX_NONE;return ItemTargetTokens.IsValidIndex(I)?ItemTargetTokens[I]:FString();
}
void UNXTMainWidget::TargetPicker(UPanelWidget* Box,bool IncludeStorage)
{
 const auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());const auto& Team=PC->GetBattle().bActive?PC->GetBattle().Party:PC->GetView().Party;
 ItemTargetTokens.Empty();ItemTargetIds.Empty();TargetInput=WidgetTree->ConstructWidget<UNXTChoice>();
 for(int32 I=0;I<Team.Num();++I){TargetInput->AddOption(FString::Printf(TEXT("Party %d · %s · Lv.%d"),I+1,*CreatureName(Team[I]),Team[I].Level));ItemTargetTokens.Add(FString::FromInt(I));ItemTargetIds.Add(Team[I].Id);}
 if(IncludeStorage&&!PC->GetBattle().bActive){for(int32 I=0;I<PC->GetStoragePage().Num();++I){const int32 Index=NXTStorageIndex(PC,I);if(Index==INDEX_NONE)continue;const auto& C=PC->GetStoragePage()[I];TargetInput->AddOption(FString::Printf(TEXT("PC %d · %s · Lv.%d"),Index+1,*CreatureName(C),C.Level));ItemTargetTokens.Add(TEXT("s")+FString::FromInt(Index));ItemTargetIds.Add(C.Id);}}
 const int32 Selected=NXTUIRules::TargetIndex(ItemTargetIds,SelectedTargetId,!SelectedTargetId.IsEmpty());
 if(Selected!=INDEX_NONE){TargetInput->SetSelectedIndex(Selected);SelectedTargetId=ItemTargetIds[Selected];}else TargetInput->ClearSelection();
 TargetSelection=Selected;TargetInput->OnSelectionChanged.AddDynamic(this,&UNXTMainWidget::ItemTargetChanged);Box->AddChild(TargetInput);
 if(Selected==INDEX_NONE)Text(Box,TEXT("Select a target Pokémon. Your previous target is not in this view."),13);
}
void UNXTMainWidget::CaptureFilterDrafts()
{
 if(SearchInput){if(Panel==TEXT("bag"))BagDraft=SearchInput->GetText().ToString().Left(80);else if(Panel==TEXT("dex"))DexDraft=SearchInput->GetText().ToString().Left(80);else if(Panel==TEXT("atlas"))AtlasDraft=SearchInput->GetText().ToString().Left(80);}
 if(FilterInput){if(Panel==TEXT("bag"))BagPocket=FMath::Clamp(FilterInput->GetSelectedIndex(),0,5);else if(Panel==TEXT("dex"))DexFilter=FMath::Clamp(FilterInput->GetSelectedIndex(),0,2);else if(Panel==TEXT("chat"))ChatChannel=FMath::Clamp(FilterInput->GetSelectedIndex(),0,2);else if(Panel==TEXT("atlas"))AtlasRegion=FMath::Clamp(FilterInput->GetSelectedIndex(),0,3);}
 if(SortInput){if(Panel==TEXT("bag"))BagSort=FMath::Clamp(SortInput->GetSelectedIndex(),0,2);else if(Panel==TEXT("dex"))DexVariety=FMath::Clamp(SortInput->GetSelectedIndex(),0,6);}
 if(CollectionSearchInput)CollectionDraft=CollectionSearchInput->GetText().ToString().Left(80);
 if(CollectionVarietyInput)CollectionVarietyDraft=FMath::Clamp(CollectionVarietyInput->GetSelectedIndex(),0,6);
 if(AdminInput)AdminDraft=AdminInput->GetText().ToString().Left(1024);
 if(VolumeInputs.Num()==4){AudioDraft.Master=VolumeInputs[0]->GetValue();AudioDraft.Music=VolumeInputs[1]->GetValue();AudioDraft.Effects=VolumeInputs[2]->GetValue();AudioDraft.Cries=VolumeInputs[3]->GetValue();}
}
void UNXTMainWidget::CollectionControls(UPanelWidget* Box)
{
 CollectionSearchInput=Input(Box,TEXT("Find owned Pokémon by name, species or variety"),CollectionDraft);
 CollectionVarietyInput=WidgetTree->ConstructWidget<UNXTChoice>();CollectionVarietyInput->AddOption(TEXT("All varieties"));
 for(int32 I=1;I<7;++I){FString Label=NXTVarieties[I];Label[0]=FChar::ToUpper(Label[0]);CollectionVarietyInput->AddOption(Label);}
 CollectionVarietyInput->SetSelectedIndex(CollectionVarietyDraft);Box->AddChild(CollectionVarietyInput);
 auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Row);Button(Row,TEXT("Search collection"),TEXT("collection_apply"));Button(Row,TEXT("Clear filters"),TEXT("collection_clear"));
 if(!CollectionSearch.IsEmpty()||CollectionVariety>0)Text(Box,TEXT("Showing matching Pokémon. PC searches cover your entire stored collection."),13);
}
void UNXTMainWidget::SoundSection(UPanelWidget* Box)
{
 Button(Box,TEXT("Sound settings"),TEXT("toggle_sound"));auto* Section=WidgetTree->ConstructWidget<UVerticalBox>();Box->AddChild(Section);SoundContainer=Section;SoundPanel(Section);Section->SetVisibility(bSoundExpanded?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
}
void UNXTMainWidget::SoundPanel(UPanelWidget* Box)
{
 auto* Audio=GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>();if(!bSoundDraftLoaded){AudioDraft=Audio->GetPreferences();SoundResult=Audio->GetPreferenceMessage();bSoundDraftLoaded=true;}
 Text(Box,TEXT("SOUND"),26,FLinearColor(.98f,.77f,.28f));Text(Box,TEXT("Adjust your own mix. These preferences apply to this computer."),14);
 const TCHAR* Names[]={TEXT("Master"),TEXT("Music"),TEXT("Effects"),TEXT("Pokémon cries")};const float Values[]={AudioDraft.Master,AudioDraft.Music,AudioDraft.Effects,AudioDraft.Cries};
 using namespace NXTUITheme;
 VolumeInputs.Empty();VolumeLabels.Empty();
 for(int32 I=0;I<4;++I)
 {
  auto* Line=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Line);
  auto* Title=Text(Line,Names[I],16);if(auto* Cell=Cast<UHorizontalBoxSlot>(Title->Slot)){Cell->SetSize(FSlateChildSize(ESlateSizeRule::Fill));Cell->SetPadding(FMargin(0,8,0,3));}
  auto* ValueLabel=Text(Line,FString::FromInt(FMath::RoundToInt(Values[I]*100))+TEXT("%"),15,Mint());
  if(auto* Cell=Cast<UHorizontalBoxSlot>(ValueLabel->Slot))Cell->SetPadding(FMargin(0,8,0,3));
  VolumeLabels.Add(ValueLabel);
  auto* Slider=WidgetTree->ConstructWidget<USlider>();auto Rail=Slider->GetWidgetStyle();
  Rail.BarThickness=7.f;
  Rail.NormalBarImage=Round(Hex(0x376281),Edge(),4,1);
  Rail.HoveredBarImage=Round(Hex(0x467D9D),Mint(),4,1);
  Rail.NormalThumbImage=FSlateRoundedBoxBrush(Sun(),10.f,Ivory(),2.f,FVector2f(20,20));
  Rail.HoveredThumbImage=FSlateRoundedBoxBrush(Mint(),10.f,Ivory(),2.f,FVector2f(20,20));
  Slider->SetWidgetStyle(Rail);Slider->SetSliderBarColor(FLinearColor::White);Slider->SetSliderHandleColor(FLinearColor::White);
  Slider->SetMinValue(0);Slider->SetMaxValue(1);Slider->SetStepSize(.01f);Slider->SetValue(Values[I]);
  Box->AddChild(Slider);VolumeInputs.Add(Slider);
 }
 Button(Box,TEXT("Apply volumes"),TEXT("sound_apply"));Button(Box,AudioDraft.bMuted?TEXT("Unmute all sound"):TEXT("Mute all sound"),TEXT("sound_toggle"),TEXT("muted"));Button(Box,AudioDraft.bMuteUnfocused?TEXT("Mute when unfocused: On"):TEXT("Mute when unfocused: Off"),TEXT("sound_toggle"),TEXT("unfocused"));Button(Box,AudioDraft.bLowHP?TEXT("Low-HP warning: On"):TEXT("Low-HP warning: Off"),TEXT("sound_toggle"),TEXT("lowhp"));Button(Box,AudioDraft.bChat?TEXT("Chat notification: On"):TEXT("Chat notification: Off"),TEXT("sound_toggle"),TEXT("chat"));Button(Box,TEXT("Reset sound defaults"),TEXT("sound_reset"));if(!SoundResult.IsEmpty())Text(Box,SoundResult,14,FLinearColor(.98f,.77f,.28f));
}
void UNXTMainWidget::ClearAdminOutput()
{
 if(!AdminResult.IsEmpty())FMemory::Memzero(AdminResult.GetCharArray().GetData(),AdminResult.GetCharArray().Num()*sizeof(TCHAR));AdminResult.Empty();if(AdminOutputText)AdminOutputText->SetText(FText::GetEmpty());AdminOutputText=nullptr;
}
void UNXTMainWidget::AdminPanel(UPanelWidget* Box)
{
 auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());if(!PC->HasAuthority()||!PC->IsLocalController())return;
 Text(Box,TEXT("HOST ADMINISTRATION"),24,FLinearColor(.98f,.77f,.28f));Text(Box,TEXT("Enter help to list commands. Changes that need confirmation return a preview and confirmation token."),14);
 AdminInput=Input(Box,TEXT("Host command"),AdminDraft);
 auto* Row=WidgetTree->ConstructWidget<UHorizontalBox>();Box->AddChild(Row);Button(Row,TEXT("Run command"),TEXT("admin_execute"));Button(Row,TEXT("Clear output"),TEXT("admin_clear"));
 if(!AdminResult.IsEmpty())AdminOutputText=Text(Box,AdminResult,14);
}
void UNXTMainWidget::PartyPanel(UPanelWidget* Box)
{
 using namespace NXTItemUI;auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());const auto& P=PC->GetView();auto Root=GetGameInstance()->GetSubsystem<UNXTWorldData>()->Root;auto* Gameplay=GetGameInstance()->GetSubsystem<UNXTGameplay>();
 Text(Box,TEXT("YOUR PARTY"),26,FLinearColor(.98f,.77f,.28f));CollectionControls(Box);Text(Box,TEXT("Review a partner, arrange your party, or choose a newly earned move."),14);Button(Box,TEXT("Heal at nearby nurse"),TEXT("heal"));Button(Box,TEXT("Open Pokémon storage"),TEXT("panel"),TEXT("storage"));
 Text(Box,TEXT("Party slot for PC exchanges"),14);TargetPicker(Box,false);
 Text(Box,TEXT("Move slot for reminders"),14);MoveInput=WidgetTree->ConstructWidget<UNXTChoice>();for(int32 I=0;I<4;++I)MoveInput->AddOption(TEXT("Move ")+FString::FromInt(I+1));MoveInput->SetSelectedIndex(FMath::Clamp(MoveSelection,0,3));Box->AddChild(MoveInput);
 static const TCHAR* Natures[]={TEXT("Hardy"),TEXT("Lonely"),TEXT("Brave"),TEXT("Adamant"),TEXT("Naughty"),TEXT("Bold"),TEXT("Docile"),TEXT("Relaxed"),TEXT("Impish"),TEXT("Lax"),TEXT("Timid"),TEXT("Hasty"),TEXT("Serious"),TEXT("Jolly"),TEXT("Naive"),TEXT("Modest"),TEXT("Mild"),TEXT("Quiet"),TEXT("Bashful"),TEXT("Rash"),TEXT("Calm"),TEXT("Gentle"),TEXT("Sassy"),TEXT("Careful"),TEXT("Quirky")};
 Button(Box,TEXT("Load / refresh stored summaries"),TEXT("storage_page"),FString::FromInt(PC->GetStoragePageNumber()));if(PC->GetStoragePageNumber()>0)Button(Box,TEXT("Previous stored summaries"),TEXT("storage_page"),FString::FromInt(PC->GetStoragePageNumber()-1));if((PC->GetStoragePageNumber()+1)*24<PC->GetStorageTotal())Button(Box,TEXT("Next stored summaries"),TEXT("storage_page"),FString::FromInt(PC->GetStoragePageNumber()+1));
 for(int32 I=0;I<P.Party.Num()+PC->GetStoragePage().Num();++I)
 {
  const bool Stored=I>=P.Party.Num();const int32 StoredIndex=Stored?NXTStorageIndex(PC,I-P.Party.Num()):INDEX_NONE;if(Stored&&StoredIndex==INDEX_NONE)continue;const auto& C=Stored?PC->GetStoragePage()[I-P.Party.Num()]:P.Party[I];if((!CollectionSearch.IsEmpty()&&!(CreatureName(C)+TEXT(" ")+C.Species+TEXT(" ")+C.Variety).Contains(CollectionSearch,ESearchCase::IgnoreCase))||(CollectionVariety>0&&C.Variety!=NXTVarietyKey(CollectionVariety)))continue;const auto S=Object(Object(Root,TEXT("species")),C.Species);const FString Token=Stored?TEXT("s")+FString::FromInt(StoredIndex):FString::FromInt(I);auto* Record=NXTInset(WidgetTree,Box,Stored?NXTUITheme::Edge():I==0?NXTUITheme::Sun():NXTUITheme::Mint());
  if(Stored)Text(Record,TEXT("PC slot ")+FString::FromInt(StoredIndex+1),16);const int32 Ratio=Number(S,TEXT("genderRatio"),255);const FString Gender=Ratio==255?TEXT("Genderless"):Ratio==254?TEXT("Female"):Ratio==0?TEXT("Male"):(C.Personality&255)<Ratio?TEXT("Female"):TEXT("Male");
  auto* Head=WidgetTree->ConstructWidget<UHorizontalBox>();Record->AddChild(Head);CreatureImage(Head,C,88);
  auto* Partner=WidgetTree->ConstructWidget<UVerticalBox>();NXTCell(Head,Partner,true,FMargin(10,0,0,0));
  Text(Partner,CreatureName(C)+FString::Printf(TEXT("  ·  Lv.%d"),C.Level),20,NXTUITheme::Sun());
  const FString Position=Stored?FString(TEXT("Stored")):I==0?FString(TEXT("Lead")):TEXT("Party ")+FString::FromInt(I+1);
  Text(Partner,Position+TEXT("  ·  ")+C.Variety,14);
  const float HP=FMath::Clamp(float(C.HP)/FMath::Max(1,C.MaxHP),0.f,1.f);
  Text(Partner,FString::Printf(TEXT("HP %d / %d  ·  %s"),C.HP,C.MaxHP,C.HP==0?TEXT("Fainted"):C.Status.IsEmpty()?TEXT("Healthy"):*C.Status),14,NXTUITheme::Ivory());
  auto* Meter=WidgetTree->ConstructWidget<UProgressBar>();Meter->SetWidgetStyle(NXTUITheme::Meter());Meter->SetPercent(HP);
  Meter->SetFillColorAndOpacity(HP>.5f?NXTUITheme::Mint():HP>.2f?NXTUITheme::Sun():NXTUITheme::Coral());
  auto* Rail=WidgetTree->ConstructWidget<USizeBox>();Rail->SetHeightOverride(10);Rail->AddChild(Meter);Partner->AddChild(Rail);
  Text(Record,FString::Printf(TEXT("%s · %s nature · Friendship %d"),*Gender,Natures[FMath::Clamp(C.Nature,0,24)],C.Friendship),14);
  PokemonProgression(Record,C);Text(Record,TEXT("Original trainer: ")+C.OriginalTrainer,13);TArray<int32> Stats;for(int32 N=0;N<6;++N)Stats.Add(Gameplay->CreatureStatValue(C,N));Text(Record,TEXT("HP / Attack / Defense / Speed / Sp. Atk / Sp. Def\nStats  ")+Six(Stats)+TEXT("\nIVs    ")+Six(C.IVs)+TEXT("\nEVs    ")+Six(C.EVs),13);
  const auto& Abilities=Array(S,TEXT("abilities"));const int32 AbilitySlot=Abilities.Num()>1&&Abilities[1]->AsNumber()>0?FMath::Clamp(C.AbilitySlot,0,1):0;if(Abilities.IsValidIndex(AbilitySlot))Text(Record,TEXT("Ability: ")+AbilityName(Abilities[AbilitySlot]->AsNumber()),13);
  for(int32 MoveSlot=0;MoveSlot<C.Moves.Num();++MoveSlot){const auto M=Object(Object(Root,TEXT("moves")),FString::FromInt(C.Moves[MoveSlot]));Text(Record,FString::Printf(TEXT("%d. %s · PP %d/%d"),MoveSlot+1,*String(M,TEXT("name")),C.PP.IsValidIndex(MoveSlot)?C.PP[MoveSlot]:0,Gameplay->PPMax(C,MoveSlot)),15);}
  auto* Actions=WidgetTree->ConstructWidget<UHorizontalBox>();Record->AddChild(Actions);if(Stored){Button(Actions,TEXT("Withdraw at PC"),TEXT("withdraw"),FString::FromInt(StoredIndex));Button(Record,TEXT("Exchange with selected party slot at PC"),TEXT("swap_storage_selected"),FString::FromInt(StoredIndex));}else{auto* Lead=Button(Actions,TEXT("Set lead"),TEXT("lead"),Token);Lead->SetIsEnabled(I!=0);Button(Actions,TEXT("Deposit"),TEXT("deposit"),Token);auto* Order=WidgetTree->ConstructWidget<UHorizontalBox>();Record->AddChild(Order);Button(Order,TEXT("Move earlier"),TEXT("swap"),Token+TEXT(":")+FString::FromInt(FMath::Max(0,I-1)))->SetIsEnabled(I>0);Button(Order,TEXT("Move later"),TEXT("swap"),Token+TEXT(":")+FString::FromInt(I+1))->SetIsEnabled(I+1<P.Party.Num());}
  if(C.HeldItemId>0||!C.HeldItem.IsEmpty()){const auto Held=Object(Object(Root,TEXT("items")),C.HeldItem);Text(Record,TEXT("Holding: ")+String(Held,TEXT("name"),C.HeldSource+TEXT(" item ")+FString::FromInt(C.HeldItemId)),15);if(!C.HeldMail.IsEmpty())Text(Record,TEXT("Mail: ")+C.HeldMail,14);Button(Record,TEXT("Take held item"),TEXT("take_item"),Token);}
  if(!C.PendingMoves.IsEmpty())
  {
   const auto Move=Object(Object(Root,TEXT("moves")),FString::FromInt(C.PendingMoves[0]));Text(Record,TEXT("New move: ")+String(Move,TEXT("name")),18,FLinearColor(.98f,.77f,.28f));for(int32 MoveSlot=0;MoveSlot<=FMath::Min(3,C.Moves.Num());++MoveSlot){const FString Old=C.Moves.IsValidIndex(MoveSlot)?String(Object(Object(Root,TEXT("moves")),FString::FromInt(C.Moves[MoveSlot])),TEXT("name")):TEXT("empty slot");Button(Record,TEXT("Learn in place of ")+Old,TEXT("learn"),Token+TEXT(":")+FString::FromInt(MoveSlot));}Button(Record,TEXT("Decline this move"),TEXT("learn"),Token+TEXT(":skip"));
  }
  TSet<int32> ReminderSeen;if(!C.PendingMoves.IsEmpty())Text(Record,TEXT("Resolve your new move choices to use the move reminder."),13);else for(auto V:Array(S,TEXT("learnset"))){const auto& Row=V->AsArray();if(Row.Num()!=2)continue;const int32 L=Row[0]->AsNumber(),Mid=Row[1]->AsNumber();if(L<1||L>C.Level||C.Moves.Contains(Mid)||C.PendingMoves.Contains(Mid)||ReminderSeen.Contains(Mid))continue;ReminderSeen.Add(Mid);Button(Record,TEXT("Remember ")+String(Object(Object(Root,TEXT("moves")),FString::FromInt(Mid)),TEXT("name"))+TEXT(" → selected slot"),TEXT("remember_selected"),Token+TEXT(":")+FString::FromInt(Mid));}
  auto Rules=Array(Object(Object(Root,TEXT("adventureRom")),TEXT("evolutions")),C.Species);Rules.Append(Array(Object(Object(Root,TEXT("itemMechanics")),TEXT("evolutions")),C.Species));TSet<FString> Seen;const bool Prevent=Boolean(Gameplay->HeldRule(C),TEXT("preventEvolution"));
  for(auto V:Rules){const auto R=V->AsObject();const FString Method=String(R,TEXT("method")),Target=String(R,TEXT("target")),Item=String(R,TEXT("item"));const auto TargetDef=Object(Object(Root,TEXT("species")),Target);if(!TargetDef||Target==C.Species||Seen.Contains(Target)||Prevent)continue;const bool Eligible=(Method==TEXT("level")&&Number(R,TEXT("level"))>0&&Number(R,TEXT("level"))<=C.Level)||(Method==TEXT("friendship")&&C.Friendship>=220)||(Method==TEXT("stone")&&Boolean(Object(Object(Root,TEXT("items")),Item),TEXT("evolutionStone")))||((Method==TEXT("trade")||(Method==TEXT("tradeItem")&&C.HeldItem==Item))&&C.PendingTradeEvolutions.Contains(C.Species+TEXT("|")+Target+TEXT("|")+Method));if(!Eligible)continue;Seen.Add(Target);const bool Paused=C.DeferredEvolutions.Contains(Target);Text(Record,TEXT("Evolution: ")+String(TargetDef,TEXT("name"))+(Paused?TEXT(" · paused"):TEXT("")),17);if(Method==TEXT("stone"))Text(Record,TEXT("Requires ")+String(Object(Object(Root,TEXT("items")),Item),TEXT("name"),Item),13);auto* Evolve=Button(Record,TEXT("Evolve now"),TEXT("evolve"),Token+TEXT(":")+Target);Evolve->SetIsEnabled(!Paused&&(Method!=TEXT("stone")||P.Bag.FindRef(Item)>0));Button(Record,Paused?TEXT("Resume evolution"):TEXT("Pause evolution"),Paused?TEXT("resume_evolution"):TEXT("defer_evolution"),Token+TEXT(":")+Target);}
 }
}
namespace
{
 // Art is optional in the Johto item records. Match a Kanto icon only by
 // equivalent name, never by a region-specific numeric ID.
 FString ItemIcon(const TSharedPtr<FJsonObject>& Item,const TSharedPtr<FJsonObject>& Items)
 {
  using namespace NXTItemUI;
  const FString Icon=String(Item,TEXT("icon"));
  if(!Icon.IsEmpty()||!Items)return Icon;
  const FString Name=String(Item,TEXT("name"));
  if(Name.IsEmpty())return FString();
  for(const auto& Pair:Items->Values)
  {
   const auto Other=Pair.Value->AsObject();
   if(String(Other,TEXT("name")).Equals(Name,ESearchCase::IgnoreCase))
   {
    const FString Candidate=String(Other,TEXT("icon"));
    if(!Candidate.IsEmpty())return Candidate;
   }
  }
  return FString();
 }
 UVerticalBox* NXTItemLine(UWidgetTree* Tree,UPanelWidget* Parent,const FString& Icon)
 {
  auto* Row=Tree->ConstructWidget<UHorizontalBox>();
  if(auto* Cell=Cast<UVerticalBoxSlot>(Parent->AddChild(Row)))Cell->SetPadding(FMargin(0,2));
  UTexture2D* Art=Icon.IsEmpty()?nullptr:LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(Icon),nullptr,LOAD_NoWarn);
  if(Art)
  {
   auto* Face=Tree->ConstructWidget<UImage>();Face->SetBrushFromTexture(Art);
   Face->SetDesiredSizeOverride(FVector2D(48,48));Face->SetVisibility(ESlateVisibility::HitTestInvisible);
   NXTCell(Row,Face,false,FMargin(0,0,10,0));
  }
  else NXTCell(Row,NXTBall(Tree,32,NXTUITheme::Edge(),NXTUITheme::Mist(),NXTUITheme::Ink()),false,FMargin(8,0,18,0));
  auto* Detail=Tree->ConstructWidget<UVerticalBox>();NXTCell(Row,Detail,true);
  return Detail;
 }
}
void UNXTMainWidget::BagPanel(UPanelWidget* Box)
{
 using namespace NXTItemUI;auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());const auto& P=PC->GetView();auto Root=GetGameInstance()->GetSubsystem<UNXTWorldData>()->Root;auto Items=Object(Root,TEXT("items"));Text(Box,TEXT("BAG"),26,FLinearColor(.98f,.77f,.28f));Text(Box,FString::Printf(TEXT("Money  %d"),P.Money));
 SearchInput=Input(Box,TEXT("Search item names, effects, moves or region"),BagDraft);FilterInput=WidgetTree->ConstructWidget<UNXTChoice>();for(auto Label:{TEXT("All items"),TEXT("Items"),TEXT("Key Items"),TEXT("Poké Balls"),TEXT("TM Case"),TEXT("Berry Pouch")})FilterInput->AddOption(Label);FilterInput->SetSelectedIndex(BagPocket);Box->AddChild(FilterInput);
 SortInput=WidgetTree->ConstructWidget<UNXTChoice>();for(auto Label:{TEXT("Pocket order"),TEXT("Name A–Z"),TEXT("Quantity: high to low")})SortInput->AddOption(Label);SortInput->SetSelectedIndex(BagSort);Box->AddChild(SortInput);Button(Box,TEXT("Apply Bag filters"),TEXT("filter_apply"));Button(Box,TEXT("Clear search"),TEXT("filter_clear"));
 Text(Box,TEXT("Target Pokémon"),14);CollectionControls(Box);TargetPicker(Box,true);const int32 Page=PC->GetStoragePageNumber();
  Button(Box,TEXT("Load / refresh stored targets"),TEXT("storage_page"),FString::FromInt(Page));if(Page>0)Button(Box,TEXT("Previous stored targets"),TEXT("storage_page"),FString::FromInt(Page-1));if((Page+1)*24<PC->GetStorageTotal())Button(Box,TEXT("Next stored targets"),TEXT("storage_page"),FString::FromInt(Page+1));
 const int32 Selected=TargetInput->GetSelectedIndex();const FString TargetId=ItemTargetIds.IsValidIndex(Selected)?ItemTargetIds[Selected]:FString();const FNXTCreature* Target=nullptr;if(!TargetId.IsEmpty()){for(const auto& C:P.Party)if(C.Id==TargetId){Target=&C;break;}if(!Target)for(const auto& C:PC->GetStoragePage())if(C.Id==TargetId){Target=&C;break;}}
 Text(Box,TEXT("Move slot for teaching or PP items"),14);MoveInput=WidgetTree->ConstructWidget<UNXTChoice>();for(int32 I=0;I<4;++I){FString Name=TEXT("Empty slot");if(Target&&Target->Moves.IsValidIndex(I))Name=String(Object(Object(Root,TEXT("moves")),FString::FromInt(Target->Moves[I])),TEXT("name"));MoveInput->AddOption(FString::FromInt(I+1)+TEXT(" · ")+Name);}MoveInput->SetSelectedIndex(FMath::Clamp(MoveSelection,0,3));Box->AddChild(MoveInput);
 auto Pocket=[&](const TSharedPtr<FJsonObject>& Item){FString Alias;double Native=0;if(Item){if(!Item->TryGetStringField(TEXT("pocketName"),Alias)||Alias.IsEmpty()){Item->TryGetStringField(TEXT("pocket"),Alias);Item->TryGetNumberField(TEXT("pocket"),Native);}}const FString Effect=String(Object(Item,TEXT("mechanics")),TEXT("effect"));return NXTUIRules::BagPocket(int32(Native),TCHAR_TO_UTF8(*Alias),Boolean(Item,TEXT("keyItem")),TCHAR_TO_UTF8(*Effect));};
 TArray<FString> Keys;for(const auto& Pair:P.Bag)if(Pair.Value>0){auto Item=Object(Items,Pair.Key),Rule=Object(Item,TEXT("mechanics"));FString Haystack=String(Item,TEXT("name"))+TEXT(" ")+String(Item,TEXT("description"))+TEXT(" ")+String(Rule,TEXT("description"))+TEXT(" ")+String(Item,TEXT("source"))+TEXT(" ")+String(Object(Object(Root,TEXT("moves")),FString::FromInt(Number(Rule,TEXT("move")))),TEXT("name"));if((BagPocket==0||Pocket(Item)==BagPocket)&&(BagSearch.IsEmpty()||Haystack.Contains(BagSearch,ESearchCase::IgnoreCase)))Keys.Add(Pair.Key);}
 Keys.Sort([&](const FString& A,const FString& B){auto IA=Object(Items,A),IB=Object(Items,B);const int32 SA=Number(IA,TEXT("sourceId"),999),SB=Number(IB,TEXT("sourceId"),999);return NXTUIRules::BagBefore(BagSort,Pocket(IA),Pocket(IB),SA>0?SA:999,SB>0?SB:999,P.Bag.FindRef(A),P.Bag.FindRef(B),String(IA,TEXT("name"),A).Compare(String(IB,TEXT("name"),B),ESearchCase::IgnoreCase),A.Compare(B));});
 Text(Box,FString::Printf(TEXT("%d matching item types"),Keys.Num()),14);if(Keys.IsEmpty())Text(Box,TEXT("No items match this search and pocket."),15);bool HasMail=false;for(const auto& Key:Keys)HasMail|=String(Object(Object(Items,Key),TEXT("mechanics")),TEXT("effect"))==TEXT("mail");if(HasMail)MailInput=Input(Box,TEXT("Mail message · up to 144 characters (optional)"),MailDraft);
 for(const auto& Key:Keys)
 {
  const auto Item=Object(Items,Key),Rule=Object(Item,TEXT("mechanics"));const FString Effect=String(Rule,TEXT("effect"));
  auto* Record=NXTInset(WidgetTree,Box);
  auto* Details=NXTItemLine(WidgetTree,Record,ItemIcon(Item,Items));
  Text(Details,String(Item,TEXT("name"),Key)+TEXT("  × ")+FString::FromInt(P.Bag.FindRef(Key)),18,NXTUITheme::Sun());
  const FString Description=String(Rule,TEXT("description"),String(Item,TEXT("description")));
  if(!Description.IsEmpty())Text(Details,Description,14);
  const bool InParty=!SelectedItemTarget().StartsWith(TEXT("s")),Permitted=InParty||String(Item,TEXT("source"))!=TEXT("kanto")||Effect==TEXT("repel")||Effect==TEXT("sacredash")||Effect==TEXT("pokeflute");
  if(Effect==TEXT("evolution")&&Target)
  {
   const FString Alias=String(Rule,TEXT("evolutionAlias"),Key);auto Rules=Array(Object(Object(Root,TEXT("adventureRom")),TEXT("evolutions")),Target->Species);Rules.Append(Array(Object(Object(Root,TEXT("itemMechanics")),TEXT("evolutions")),Target->Species));TSet<FString> Seen;for(auto V:Rules){const auto R=V->AsObject();const FString Into=String(R,TEXT("target"));if(String(R,TEXT("method"))!=TEXT("stone")||String(R,TEXT("item"))!=Alias||Seen.Contains(Into))continue;Seen.Add(Into);Button(Record,TEXT("Use to evolve into ")+String(Object(Object(Root,TEXT("species")),Into),TEXT("name"),Into),TEXT("item_evolve"),Key+TEXT("|")+Into)->SetIsEnabled(Permitted);}if(Seen.IsEmpty())Text(Record,TEXT("No compatible evolution for the selected Pokémon."),13);
  }
  else if(Effect==TEXT("mail"))Button(Record,TEXT("Give mail to selected Pokémon"),TEXT("give_mail"),Key)->SetIsEnabled(Permitted);
  else if(Effect==TEXT("medicine")||Effect==TEXT("revive")||Effect==TEXT("pp")||Effect==TEXT("ppboost")||Effect==TEXT("vitamin")||Effect==TEXT("level")||Effect==TEXT("ability")||Effect==TEXT("machine")||Effect==TEXT("sacredash")||Effect==TEXT("pokeflute")||Effect==TEXT("repel"))Button(Record,Effect==TEXT("machine")?TEXT("Teach in selected move slot"):TEXT("Use item"),TEXT("item"),Key)->SetIsEnabled(Permitted&&Boolean(Rule,TEXT("field")));
  else if(Effect==TEXT("journal")){if(Key==TEXT("fr_townmap"))Button(Record,TEXT("Open Town Map"),TEXT("panel"),TEXT("atlas"));else if(Key==TEXT("fr_teachytv"))Button(Record,TEXT("Watch trainer guide"),TEXT("panel"),TEXT("help"));else if(Key==TEXT("fr_famechecker"))Button(Record,TEXT("Open adventure record"),TEXT("panel"),TEXT("journal"));else{Button(Record,TEXT("Open Pokédex"),TEXT("panel"),TEXT("dex"));Button(Record,TEXT("Open adventure record"),TEXT("panel"),TEXT("journal"));}}
  else if(Effect==TEXT("case")&&Key!=TEXT("fr_powderjar")){const bool Berries=(String(Rule,TEXT("nativeRole"),Key)).Contains(TEXT("berry"));Button(Record,Berries?TEXT("Open Berry Pouch"):TEXT("Open TM Case"),TEXT("bag_pocket"),Berries?TEXT("5"):TEXT("4"));}
  else if(Boolean(Rule,TEXT("field")))Button(Record,TEXT("Open field actions"),TEXT("panel"),TEXT("field"));
  else if(Boolean(Rule,TEXT("battle")))Text(Record,TEXT("Use during battle."),13);
  const auto Held=Object(Rule,TEXT("held"));if(Held&&!Held->Values.IsEmpty()&&Effect!=TEXT("mail"))Button(Record,TEXT("Give as held item"),TEXT("give"),Key)->SetIsEnabled(InParty||String(Item,TEXT("source"))!=TEXT("kanto"));
 }
 auto State=NXTUIJson(PC->GetFieldState());if(P.Bag.FindRef(TEXT("pokeblockcas"))>0){Text(Box,TEXT("Feed a Pokéblock to the selected Pokémon"),18);for(const FString& Flavor:TArray<FString>{TEXT("beauty"),TEXT("smart")}){const int32 Count=Number(State,Flavor==TEXT("beauty")?TEXT("blockBeauty"):TEXT("blockSmart"));if(Count>0)Button(Box,Flavor+TEXT(" blocks × ")+FString::FromInt(Count)+TEXT(" · Feed"),TEXT("feed_block"),Flavor);}}const int32 MailCount=Number(State,TEXT("mailCount"));if(MailCount>0)Text(Box,FString::Printf(TEXT("%d written mail items in your Bag. Giving their mail item reuses its saved message when the message field is empty."),MailCount),13);
 const auto& Reserve=Array(State,TEXT("heldReserve"));if((BagPocket==0||BagPocket==1)&&!Reserve.IsEmpty()){Text(Box,TEXT("Source-specific held items"),20);for(auto V:Reserve){const auto R=V->AsObject();Button(Box,String(R,TEXT("label"))+TEXT(" × ")+FString::FromInt(Number(R,TEXT("quantity")))+TEXT(" · Give"),TEXT("give_reserve_selected"),String(R,TEXT("key")));}const int32 RPage=Number(State,TEXT("reservePage")),Pages=Number(State,TEXT("reservePages"),1);if(RPage>0)Button(Box,TEXT("Previous held items"),TEXT("field_reserve_page"),FString::FromInt(RPage-1));if(RPage+1<Pages)Button(Box,TEXT("Next held items"),TEXT("field_reserve_page"),FString::FromInt(RPage+1));}
}
void UNXTMainWidget::ShopPanel(UPanelWidget* Box)
{
 using namespace NXTItemUI;auto* PC=CastChecked<ANXTPlayerController>(GetOwningPlayer());const auto& P=PC->GetView();auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();const auto Root=Data->Root,Items=Object(Root,TEXT("items"));const auto* Pawn=Cast<ANXTPlayerPawn>(PC->GetPawn());const FString MapId=Pawn?Pawn->MapId:P.MapId;const FIntPoint Tile=Pawn?Pawn->Tile:P.Tile;const auto Map=Data->Map(MapId);
 Text(Box,TEXT("POKÉ MART"),26,FLinearColor(.98f,.77f,.28f));Text(Box,FString::Printf(TEXT("Money  %d"),P.Money));Text(Box,TEXT("Quantity"),14);QuantityInput=WidgetTree->ConstructWidget<UNXTChoice>();for(auto Q:{TEXT("1"),TEXT("5"),TEXT("10"),TEXT("25"),TEXT("99")})QuantityInput->AddOption(Q);QuantityInput->SetSelectedIndex(FMath::Clamp(QuantitySelection,0,4));Box->AddChild(QuantityInput);
 auto NearClerk=[&](int32 Id){for(auto V:Array(Map,TEXT("objects"))){auto O=V->AsObject();if(Number(O,TEXT("id"),-1)==Id&&FMath::Max(FMath::Abs(Tile.X-Number(O,TEXT("x"))),FMath::Abs(Tile.Y-Number(O,TEXT("y"))))<=2)return true;}return false;};
 TArray<FString> Stock;bool Nearby=false;const bool AlphaAtlas=Boolean(NXTUIJson(PC->GetFieldState()),TEXT("alphaAtlas"));if(AlphaAtlas){Nearby=true;if(Items)for(const auto& Pair:Items->Values)if(Boolean(Pair.Value->AsObject(),TEXT("buyable"),true)&&Number(Pair.Value->AsObject(),TEXT("price"))>0)Stock.Add(FString(*Pair.Key));}else if(MapId.StartsWith(TEXT("kanto_"))){auto Shops=Object(Object(Root,TEXT("adventureRom")),TEXT("kantoMarts"));if(Shops)for(auto Pair:Shops->Values){auto Shop=Pair.Value->AsObject();if(String(Shop,TEXT("map"))==MapId&&NearClerk(Number(Shop,TEXT("npc")))){Nearby=true;for(auto V:Array(Shop,TEXT("items")))Stock.AddUnique(V->AsString());}}}else{for(auto V:Array(Map,TEXT("objects")))if(Number(V->AsObject(),TEXT("graphics"))==68&&NearClerk(Number(V->AsObject(),TEXT("id"))))Nearby=true;if(Nearby&&Items)for(auto Pair:Items->Values)if(Boolean(Pair.Value->AsObject(),TEXT("buyable"),true)&&Number(Pair.Value->AsObject(),TEXT("price"))>0)Stock.Add(FString(*Pair.Key));}
 if(!Nearby)Text(Box,TEXT("Stand next to a Poké Mart clerk to see their stock and trade."),16);
 Stock.Sort();
 if(!Stock.IsEmpty())Text(Box,TEXT("Buy from the Mart"),20,NXTUITheme::Sun());
 for(const auto& Key:Stock)
 {
  const auto Item=Object(Items,Key);
  if(!Item||!Boolean(Item,TEXT("buyable"),true)||Number(Item,TEXT("price"))<=0)continue;
  auto* Row=NXTItemLine(WidgetTree,Box,ItemIcon(Item,Items));
  Button(Row,String(Item,TEXT("name"),Key)+TEXT("   ·   Buy for $")+FString::FromInt(Number(Item,TEXT("price")))+TEXT(" each"),TEXT("buy_selected"),Key);
 }
 Text(Box,TEXT("Sell from your Bag"),20,NXTUITheme::Mint());
 TArray<FString> Keys;P.Bag.GetKeys(Keys);Keys.Sort();
 for(const auto& Key:Keys)
 {
  const auto Item=Object(Items,Key);const int32 Price=Number(Object(Item,TEXT("mechanics")),TEXT("sellPrice"));
  if(P.Bag.FindRef(Key)<=0||Price<=0)continue;
  auto* Row=NXTItemLine(WidgetTree,Box,ItemIcon(Item,Items));
  Button(Row,String(Item,TEXT("name"),Key)+TEXT(" × ")+FString::FromInt(P.Bag.FindRef(Key))+TEXT("   ·   Sell for $")+FString::FromInt(Price)+TEXT(" each"),TEXT("sell_selected"),Key)->SetIsEnabled(Nearby);
 }
}
