#include "NXTBattlePresentationWidget.h"
#include "NXTBattleLayout.h"
#include "NXTBattleMeadow.h"
#include "NXTBattleFraming.h"
#include "NXTBattleVisualRules.h"
#include "NXTAudioTimeline.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "Components/Image.h"
#include "Dom/JsonValue.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformTime.h"

namespace NXTBattleArt
{
UTexture2D* Meadow()
{
 // One small unlit background, retained by the presentation widget's brush.
 using namespace NXTBattleMeadow;
 auto* Texture=UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8);
 if(!Texture||!Texture->GetPlatformData())return nullptr;
 auto& Mip=Texture->GetPlatformData()->Mips[0];
 auto* Pixels=static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
 if(Pixels)
 {
  Draw([Pixels](int X,int Y,unsigned RGB){
   Pixels[Y*Width+X]=FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB),255);
  });
 }
 Mip.BulkData.Unlock();
 if(!Pixels)return nullptr;
 Texture->NeverStream=true;
 Texture->Filter=TF_Nearest;
 Texture->AddressX=TA_Clamp;
 Texture->AddressY=TA_Clamp;
 Texture->SRGB=true;
 Texture->UpdateResource();
 return Texture;
}
}

TSharedRef<SWidget> UNXTBattlePresentationWidget::RebuildWidget()
{
 BuildStage();
 return Super::RebuildWidget();
}
void UNXTBattlePresentationWidget::BuildStage()
{
 using namespace NXTBattleLayout;
 using namespace NXTUITheme;
 if(Stage)return;
 if(!WidgetTree)WidgetTree=NewObject<UWidgetTree>(this);
 if(auto* Data=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr)SpriteBounds=Data->GetSpriteBounds();
 Stage=WidgetTree->ConstructWidget<UCanvasPanel>();
 WidgetTree->RootWidget=Stage;
 Stage->SetClipping(EWidgetClipping::ClipToBounds);
 auto* Back=WidgetTree->ConstructWidget<UImage>();
 if(auto* Texture=NXTBattleArt::Meadow())Back->SetBrushFromTexture(Texture);
 else Back->SetColorAndOpacity(Hex(0x9ECC85));
 At(Stage,Back,0,0,1280,448);
 for(int32 Side=0;Side<2;++Side)
 {
  // The player is in the foreground. Keep both sprite rectangles square.
  auto* Sprite=WidgetTree->ConstructWidget<UImage>();
  Sprite->SetRenderTransformPivot(FVector2D(.5,.5));
  Sprites.Add(Sprite);
  if(Side==0)At(Stage,Sprite,148,118,320,320);
  else At(Stage,Sprite,836,0,240,240);
  const float X=Side==0?722.f:52.f;
  const float Y=Side==0?274.f:36.f;
  Box(WidgetTree,Stage,X+6,Y+7,502,128,Hex(0x13253D,.38f),Ink(),20);
  Box(WidgetTree,Stage,X,Y,502,128,Ivory(),Ink(),20,5);
  Box(WidgetTree,Stage,X+16,Y+16,8,34,Side==0?Hex(0x15A388):Coral(),Ink(),4);
  Labels.Add(Label(WidgetTree,Stage,TEXT(""),X+34,Y+9,328,42,24,Ink()));
  Levels.Add(Label(WidgetTree,Stage,TEXT(""),X+364,Y+10,114,40,19,Ocean(),HAlign_Right));
  Box(WidgetTree,Stage,X+20,Y+55,462,27,Ink(),Ink(),12);
  MeterLabels.Add(Label(WidgetTree,Stage,TEXT("HP"),X+30,Y+55,38,27,14,Sun()));
  Box(WidgetTree,Stage,X+73,Y+61,401,15,Hex(0x48596B),Ink(),7);
  Meters.Add(Box(WidgetTree,Stage,X+73,Y+61,401,15,Mint(),Ink(),7));
  Details.Add(Label(WidgetTree,Stage,TEXT(""),X+24,Y+85,256,30,14,Ocean()));
  HitPoints.Add(Label(WidgetTree,Stage,TEXT(""),X+285,Y+84,192,32,18,Ink(),HAlign_Right));
 }
 for(int32 I=0;I<8;++I)
 {
  auto* Words=WidgetTree->ConstructWidget<UTextBlock>();
  Words->SetJustification(ETextJustify::Center);
  Words->SetAutoWrapText(true);
  auto Font=Words->GetFont();
  Font.Size=20;
  Font.TypefaceFontName=FName(TEXT("Bold"));
  Font.OutlineSettings.OutlineSize=3;
  Font.OutlineSettings.OutlineColor=Ink();
  Words->SetFont(Font);
  Words->SetShadowOffset(FVector2D(1,2));
  Words->SetShadowColorAndOpacity(Ink());
  Words->SetVisibility(ESlateVisibility::Collapsed);
  Popups.Add(Words);
  At(Stage,Words,0,0,400,115)->SetZOrder(10+I);
 }
 SetVisibility(ESlateVisibility::HitTestInvisible);
 RestoreSnapshotImages();
}
void UNXTBattlePresentationWidget::ShowSpecies(int32 Side,const FString& Species,const FString& Variety)
{
 if(!Sprites.IsValidIndex(Side)||!GetGameInstance())return;
 auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();
 const TSharedPtr<FJsonObject>* Entries=nullptr;
 const TSharedPtr<FJsonObject>* Def=nullptr;
 Sprites[Side]->SetVisibility(ESlateVisibility::Hidden);
 Labels[Side]->SetText(FText::FromString(Species));
 if(!Data||!Data->Root||!Data->Root->TryGetObjectField(TEXT("species"),Entries)||!(*Entries)->TryGetObjectField(Species,Def))return;
 FString Front,Name=Species;
 (*Def)->TryGetStringField(TEXT("front"),Front);
 (*Def)->TryGetStringField(TEXT("name"),Name);
 Labels[Side]->SetText(FText::FromString(Name));
 if(Side==0&&Snapshot.bSafari){Labels[Side]->SetText(FText::FromString(TEXT("Safari Balls")));return;}
 const TSharedPtr<FJsonObject>* Varieties=nullptr;
 const TSharedPtr<FJsonObject>* Variant=nullptr;
 FString VariantFront,Back;
 if((*Def)->TryGetObjectField(TEXT("varieties"),Varieties)&&(*Varieties)->TryGetObjectField(Variety,Variant))
 {
  (*Variant)->TryGetStringField(TEXT("front"),VariantFront);
  (*Variant)->TryGetStringField(TEXT("back"),Back);
 }
 if(Side==0&&Back.IsEmpty())
 {
  if(Variety.IsEmpty()||Variety==TEXT("normal"))(*Def)->TryGetStringField(TEXT("back"),Back);
  else if(Variety==TEXT("shiny"))(*Def)->TryGetStringField(TEXT("backShiny"),Back);
 }
 const TArray<TSharedPtr<FJsonValue>>* Bounds=nullptr;
 auto Art=[this,&Bounds](const FString& File)->UTexture2D*
 {
  Bounds=nullptr;
  if(File.IsEmpty())return nullptr;
  if(SpriteBounds&&SpriteBounds->TryGetArrayField(File,Bounds)&&Bounds->IsEmpty())return nullptr;
  return LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(File),nullptr,LOAD_NoWarn);
 };
 // Preserve custom varieties that ship only front art. Never leave a
 // previous combatant on screen if an import is missing.
 auto* Texture=Side==0?Art(Back):nullptr;
 bMirror[Side]=Side==0&&!Texture;
 if(!Texture)Texture=Art(VariantFront);
 if(!Texture&&VariantFront!=Front)Texture=Art(Front);
 if(!Texture){Texture=Art(TEXT("items/kanto/4.png"));bMirror[Side]=false;}
 if(!Texture)return;
 auto* Image=Sprites[Side].Get();
 // Place the visible footprint, not the file rectangle, on each clearing.
 // Custom front-only forms may have asymmetric left/right transparent margins.
 double Extent[6]={};
 if(Bounds&&Bounds->Num()==6)
  for(int32 N=0;N<6;++N)Extent[N]=(*Bounds)[N]->AsNumber();
 const auto Frame=NXTBattleFraming::Place(Side==0,bMirror[Side],Extent[0],Extent[1],Extent[2],Extent[3],Extent[4],Extent[5]);
 auto* Placement=CastChecked<UCanvasPanelSlot>(Image->Slot);
 Placement->SetPosition(FVector2D(Frame.X,Frame.Y));
 Placement->SetSize(FVector2D(Frame.W,Frame.H));
 Image->SetBrushFromTexture(Texture);
 Image->SetRenderScale(FVector2D(bMirror[Side]?-1:1,1));
 Image->SetVisibility(ESlateVisibility::HitTestInvisible);
}
void UNXTBattlePresentationWidget::RestoreSnapshotImages()
{
 using namespace NXTUITheme;
 if(Sprites.Num()!=2||Snapshot.BattleId.IsEmpty())return;
 for(int32 I=0;I<2;++I)
 {
  const auto& Mon=I==0?Snapshot.ActiveCreature:Snapshot.Opponent;
  ShowSpecies(I,Mon.Species,Mon.Variety);
  Sprites[I]->SetRenderTranslation(FVector2D::ZeroVector);
  Sprites[I]->SetColorAndOpacity(FLinearColor::White);
  const bool Safari=I==0&&Snapshot.bSafari;
  MeterLabels[I]->SetText(FText::FromString(Safari?TEXT("×"):TEXT("HP")));
  Levels[I]->SetText(FText::FromString(Safari?TEXT("SAFARI"):FString::Printf(TEXT("Lv. %d"),Mon.Level)));
  const int32 Current=Safari?Snapshot.SafariBalls:Mon.HP;
  const int32 Max=Safari?30:FMath::Max(1,Mon.MaxHP);
  const float Fraction=FMath::Clamp(float(Current)/Max,0.f,1.f);
  const FLinearColor MeterColor=Fraction>.5f?Hex(0x36CE94):Fraction>.2f?Sun():Coral();
  Plate(Meters[I],MeterColor,Ink(),7,0);
  CastChecked<UCanvasPanelSlot>(Meters[I]->Slot)->SetSize(FVector2D(401*Fraction,15));
  Meters[I]->SetVisibility(Current>0?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
  const FString Amount=Safari?FString::Printf(TEXT("%d left"),Current):FString::Printf(TEXT("%d / %d"),Current,Max);
  HitPoints[I]->SetText(FText::FromString(Amount));
  FString Description=I==0?TEXT("YOUR TEAM"):Snapshot.bWild?TEXT("WILD"):TEXT("OPPONENT");
  if(!Mon.Variety.IsEmpty()&&Mon.Variety!=TEXT("normal"))Description=Mon.Variety.ToUpper();
  if(!Mon.Status.IsEmpty())Description+=TEXT("  /  ")+Mon.Status.ToUpper();
  Details[I]->SetText(FText::FromString(Safari?TEXT("SAFARI ZONE"):Description));
 }
}
void UNXTBattlePresentationWidget::ResetPresentation()
{
 Queue.Empty();Seen.Empty();BattleId.Empty();LastRevision=-1;bAnimating=false;FinishAt=0;Snapshot=FNXTBattleView();
 for(auto& State:SpriteVisuals)State=FSpriteVisual();for(auto& State:PopupVisuals)State=FPopupVisual();
 for(const auto& PopupWidget:Popups)if(PopupWidget)PopupWidget->SetVisibility(ESlateVisibility::Collapsed);
}
void UNXTBattlePresentationWidget::SetSnapshot(const FNXTBattleView& View)
{
 // A duel's immediate empty adventure restoration must not discard its terminal
 // event sequence. Explicit ResetPresentation handles disconnect/new sessions.
 if(View.BattleId.IsEmpty()){if(!bAnimating)ResetPresentation();return;}
 if(View.BattleId==BattleId&&View.AudioRevision<LastRevision)return;
 if(!Stage)BuildStage();
 if(View.BattleId!=BattleId){ResetPresentation();BattleId=View.BattleId;}
 if(View.AudioRevision==LastRevision){Snapshot=View;if(!bAnimating)RestoreSnapshotImages();return;}
 // Native sequence numbers restart at zero for each audio revision.
 // Battle ID + revision is the deduplication identity across snapshots.
 Snapshot=View;LastRevision=View.AudioRevision;Queue.Empty();Seen.Empty();
 for(auto& State:SpriteVisuals)State=FSpriteVisual();for(auto& State:PopupVisuals)State=FPopupVisual();for(const auto& Text:Popups)if(Text)Text->SetVisibility(ESlateVisibility::Collapsed);
 RestoreSnapshotImages();const double Now=FPlatformTime::Seconds();double Delay=0;bool VisibleEvent=false;
 for(int32 I=0;I<FMath::Min(24,View.AudioEvents.Num());++I)
 {
  const auto& Event=View.AudioEvents[I];if(Event.Cue.IsEmpty()||Seen.Contains(Event.Sequence))continue;
  Seen.Add(Event.Sequence);if(Seen.Num()>512)Seen.RemoveAt(0,256);
  FQueuedVisual Entry;Entry.Event=Event;Entry.At=Now+Delay;Queue.Add(MoveTemp(Entry));
  Delay+=NXTAudioTimeline::Beat(TCHAR_TO_UTF8(*Event.Cue));
  VisibleEvent|=Event.Cue!=TEXT("battle_start")&&Event.Cue!=TEXT("battle_end");
 }
 FinishAt=Now+FMath::Min(15.,Delay+.5);bAnimating=VisibleEvent;
 if(!bAnimating)Queue.Empty();
 // Reveal the correct pre-switch actor before the first event for each side.
 for(int32 Side=0;Side<2;++Side)for(const auto& Entry:Queue)if(Entry.Event.Side==Side&&!Entry.Event.Species.IsEmpty())
 {ShowSpecies(Side,Entry.Event.Species,Entry.Event.Variety);break;}
}
void UNXTBattlePresentationWidget::Popup(int32 Side,const FString& Text,const FLinearColor& Color,double Now)
{
 if(Text.IsEmpty()||Popups.Num()!=8)return;
 const int32 Index=NextPopup++%8;auto* Widget=Popups[Index].Get();Widget->SetText(FText::FromString(Text.Left(160)));Widget->SetColorAndOpacity(Color);Widget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
 PopupVisuals[Index].Started=Now;PopupVisuals[Index].Side=Side;
 auto* Placement=CastChecked<UCanvasPanelSlot>(Widget->Slot);
 Placement->SetPosition(FVector2D(Side==0?230:550,(Side==0?256:116)-(Index%3)*34));
}
void UNXTBattlePresentationWidget::Dispatch(const FNXTBattleAudioEvent& Event,double Now)
{
 const int32 Side=Event.Side==0?0:1;const FString Cue=Event.Cue;
 if(!Event.Species.IsEmpty()&&(Cue==TEXT("move")||Cue==TEXT("hit")||Cue==TEXT("sendout")||Cue==TEXT("damage")||Cue==TEXT("faint")||Cue==TEXT("recover")||Cue==TEXT("protected")||Cue==TEXT("status")||Cue==TEXT("status_clear")||Cue==TEXT("stat_up")||Cue==TEXT("stat_down")))ShowSpecies(Side,Event.Species,Event.Variety);
 FString Text;FLinearColor Color(.94f,.96f,1.f);
 if(Cue==TEXT("move"))
 {
  Text=TEXT("Move ")+FString::FromInt(Event.MoveId);if(auto* Data=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;Data&&Data->Root)
  {const TSharedPtr<FJsonObject>* Moves=nullptr;const TSharedPtr<FJsonObject>* Move=nullptr;if(Data->Root->TryGetObjectField(TEXT("moves"),Moves)&&(*Moves)->TryGetObjectField(FString::FromInt(Event.MoveId),Move))(*Move)->TryGetStringField(TEXT("name"),Text);}
  Color=FLinearColor(.98f,.8f,.3f);
 }
 else if(Cue==TEXT("hit"))
 {
  if(Event.Damage>=0)Text=TEXT("−")+FString::FromInt(Event.Damage);
  if(Event.bCritical)Text+=TEXT("\nCritical hit!");
  if(Event.Effectiveness==0){Text+=TEXT("\nNo effect");Color=FLinearColor(.7f,.75f,.8f);}
  else if(Event.Effectiveness>1){Text+=TEXT("\nSuper effective!");Color=FLinearColor(1,.68f,.3f);}
  else if(Event.Effectiveness>0&&Event.Effectiveness<1){Text+=TEXT("\nNot very effective");Color=FLinearColor(.7f,.75f,.8f);}
 }
 else if(Cue==TEXT("miss")){Popup(1-Side,TEXT("Missed"),FLinearColor(.7f,.75f,.8f),Now);return;}
 else if(Cue==TEXT("no_effect"))Text=TEXT("No effect");
 else if(Cue==TEXT("protected"))Text=TEXT("Protected");
 else if(Cue==TEXT("recover")){Text=Event.Amount>=0?TEXT("+")+FString::FromInt(Event.Amount)+TEXT(" HP"):TEXT("Recovered");Color=FLinearColor(.25f,1,.6f);}
 else if(Cue==TEXT("damage"))Text=Event.Damage>=0?TEXT("−")+FString::FromInt(Event.Damage):Event.Reason.IsEmpty()?TEXT("Damage"):Event.Reason;
 else if(Cue==TEXT("faint"))Text=TEXT("Fainted");
 if(Cue==TEXT("move")||Cue==TEXT("hit")||Cue==TEXT("faint")||Cue==TEXT("sendout")){SpriteVisuals[Side].Cue=Cue;SpriteVisuals[Side].Started=Now;}
 Popup(Side,Text,Color,Now);
}
void UNXTBattlePresentationWidget::NativeTick(const FGeometry& Geometry,float DeltaSeconds)
{
 Super::NativeTick(Geometry,DeltaSeconds);if(!Stage||!bAnimating)return;
 const double Now=FPlatformTime::Seconds();const bool Reduced=GetDefault<UNXTSettings>()->bReducedMotion;
 // A hidden/detached panel can resume after its whole timeline has elapsed.
 // Restore the committed view before dispatching, rather than replaying expired
 // cues together or reviving popup text after a refresh.
 if(bAnimating&&Now>=FinishAt){bAnimating=false;Queue.Empty();RestoreSnapshotImages();for(auto& State:SpriteVisuals)State=FSpriteVisual();for(auto& State:PopupVisuals)State=FPopupVisual();}
 while(!Queue.IsEmpty()&&Queue[0].At<=Now){const auto Event=Queue[0].Event;Queue.RemoveAt(0);Dispatch(Event,Now);}
 for(int32 Side=0;Side<2;++Side)
 {
  const auto Pose=NXTBattleVisualRules::Evaluate(TCHAR_TO_UTF8(*SpriteVisuals[Side].Cue),Now-SpriteVisuals[Side].Started,Side==0,Reduced);
  Sprites[Side]->SetRenderTranslation(FVector2D(Pose.X,Pose.Y));Sprites[Side]->SetRenderScale(FVector2D((bMirror[Side]?-1:1)*Pose.Scale,Pose.Scale));Sprites[Side]->SetColorAndOpacity(FLinearColor(Pose.Brightness,Pose.Brightness,Pose.Brightness,Pose.Opacity));
 }
 for(int32 I=0;I<8;++I)
 {
  const double Age=Now-PopupVisuals[I].Started,Opacity=NXTBattleVisualRules::PopupOpacity(Age,Reduced);
  Popups[I]->SetRenderOpacity(Opacity);Popups[I]->SetRenderTranslation(FVector2D(0,Reduced?0:-20*NXTBattleVisualRules::Unit(Age/.82)));
  Popups[I]->SetVisibility(Opacity>0?ESlateVisibility::SelfHitTestInvisible:ESlateVisibility::Collapsed);
 }
}
