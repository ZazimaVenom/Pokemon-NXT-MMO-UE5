#include "NXTTrainerLabels.h"
#include "NXTNameplateRules.h"
#include "NXTPlayerPawn.h"
#include "NXTRivalActor.h"
#include "NXTSettings.h"
#include "NXTUITheme.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

namespace
{
 enum ETrainerPlateKind { OwnTrainer,OtherTrainer,FreeRival,BusyRival };
 struct FTrainerPlateCandidate
 {
  const FString* Name;
  int32 Kind;
  FVector2D Head;
 };
}

void UNXTTrainerLabels::Attach(UCanvasPanel* Canvas)
{
 if(!Canvas)return;
 SetVisibility(ESlateVisibility::HitTestInvisible);
 auto* Placement=Canvas->AddChildToCanvas(this);
 Placement->SetAnchors(FAnchors(0,0,1,1));
 Placement->SetOffsets(FMargin(0));
 Placement->SetZOrder(-50); // Above world clicks, beneath every interactive HUD control.
 UntilScan=0;
}

TSharedRef<SWidget> UNXTTrainerLabels::RebuildWidget()
{
 if(!WidgetTree)WidgetTree=NewObject<UWidgetTree>(this);
 if(!Layer)
 {
  Layer=WidgetTree->ConstructWidget<UCanvasPanel>();
  WidgetTree->RootWidget=Layer;
 }
 return Super::RebuildWidget();
}

void UNXTTrainerLabels::Scan(const ANXTPlayerPawn* Viewer)
{
 Map=Viewer->MapId;
 Players.Reset();Rivals.Reset();
 for(TActorIterator<ANXTPlayerPawn> It(GetWorld());It;++It)
  if(It->MapId==Map)Players.Add(*It);
 for(TActorIterator<ANXTRivalActor> It(GetWorld());It;++It)
  if(It->Rival.MapId==Map)Rivals.Add(*It);
 // A stable precedence avoids neighbouring tags trading positions as they walk.
 Players.Sort([Viewer](const TWeakObjectPtr<ANXTPlayerPawn>& A,const TWeakObjectPtr<ANXTPlayerPawn>& B)
 {
  if(A.Get()==Viewer||B.Get()==Viewer)return A.Get()==Viewer&&B.Get()!=Viewer;
  return A->GetUniqueID()<B->GetUniqueID();
 });
 Rivals.Sort([](const TWeakObjectPtr<ANXTRivalActor>& A,const TWeakObjectPtr<ANXTRivalActor>& B)
 {
  return A->Rival.Id<B->Rival.Id;
 });
 UntilScan=.20f;
}

void UNXTTrainerLabels::PreparePlate(int32 Index,const FString& Name,int32 Kind,double Scale)
{
 if(Index==Plates.Num())
 {
  auto* Frame=WidgetTree->ConstructWidget<UBorder>();
  Frame->SetPadding(FMargin(10,4));Frame->SetVerticalAlignment(VAlign_Center);
  auto* Caption=WidgetTree->ConstructWidget<UTextBlock>();
  Caption->SetJustification(ETextJustify::Center);
  Caption->SetAutoWrapText(false);
  Caption->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
  Caption->SetClipping(EWidgetClipping::ClipToBounds);
  Frame->AddChild(Caption);
  Layer->AddChildToCanvas(Frame);
  Plates.Add(Frame);Captions.Add(Caption);States.AddDefaulted();
 }
 auto& State=States[Index];
 auto* Frame=Plates[Index].Get();
 if(State.Name==Name&&State.Kind==Kind&&State.Scale==Scale)return;
 State.Name=Name;State.Kind=Kind;State.Scale=Scale;
 const auto Accent=Kind==OwnTrainer?NXTUITheme::Mint():Kind==OtherTrainer?NXTUITheme::Ivory():
                   Kind==BusyRival?NXTUITheme::Coral():NXTUITheme::Sun();
 NXTUITheme::Plate(Frame,NXTUITheme::Hex(0x13253D,.96f),Accent,9.f,1.5f);
 auto* Caption=Captions[Index].Get();
 // Keep the smallest windowed modes readable without changing world scale.
 auto Font=Caption->GetFont();
 Font.Size=FMath::Clamp(FMath::RoundToInt32(13./Scale),15,22);
 Font.TypefaceFontName=FName(TEXT("Bold"));
 Caption->SetFont(Font);
 Caption->SetColorAndOpacity(Kind==OwnTrainer?Accent:NXTUITheme::Ivory());
 FString Label=Name.Left(32).Replace(TEXT("\r"),TEXT(" ")).Replace(TEXT("\n"),TEXT(" "));
 if(Kind==BusyRival)Label+=TEXT("  ·  Busy");
 Caption->SetText(FText::FromString(Label));
 Frame->SetVisibility(ESlateVisibility::HitTestInvisible);
 Frame->ForceLayoutPrepass();
 const FVector2D Desired=Frame->GetDesiredSize();
 // Dynamic canvas children may need one Slate pass before measurement.
 // Retry next frame if no measurement was available when the plate was added.
 if(Desired.X<=0||Desired.Y<=0)State.Scale=0;
 State.Size=State.Scale>0?FVector2D(FMath::Clamp(double(Desired.X)+2.,72.,280.),FMath::Max(32.,double(Desired.Y)+1.)):FVector2D(164,42);
 CastChecked<UCanvasPanelSlot>(Frame->Slot)->SetSize(State.Size);
}

void UNXTTrainerLabels::HideFrom(int32 Start)
{
 for(int32 I=Start;I<Plates.Num();++I)
  if(Plates[I]->GetVisibility()!=ESlateVisibility::Collapsed)Plates[I]->SetVisibility(ESlateVisibility::Collapsed);
}

void UNXTTrainerLabels::NativeTick(const FGeometry& Geometry,float DeltaTime)
{
 Super::NativeTick(Geometry,DeltaTime);
 auto* PC=GetOwningPlayer();
 const auto* Viewer=PC?Cast<ANXTPlayerPawn>(PC->GetPawn()):nullptr;
 const auto* Settings=GetDefault<UNXTSettings>();
 const FVector2D Extent=Geometry.GetLocalSize();
 if(!Layer||!Viewer||Viewer->MapId.IsEmpty()||!Settings->bShowTrainerNames||Extent.X<=0||Extent.Y<=0)
 {HideFrom(0);return;}
 UntilScan-=DeltaTime;
 if(UntilScan<=0||Map!=Viewer->MapId)Scan(Viewer);
 const double Scale=FMath::Max(.1,double(UWidgetLayoutLibrary::GetViewportScale(PC)));
 const double Radius=FMath::Clamp(double(Settings->RivalVisibleRadius),500.,10000.)+500.;
 TArray<FTrainerPlateCandidate,TInlineAllocator<64>> Candidates;
 TArray<NXTNameplateRules::Rect,TInlineAllocator<128>> Occupied;
 auto Collect=[&](const FString& Name,int32 Kind,const FVector& Head,const FVector& Feet)
 {
  FVector2D Top,Bottom;
  // MainWidget uses AddToViewport, so project to the same full viewport,
  // with the engine's DPI and constrained viewport corrections applied once.
  if(Name.IsEmpty()||!UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC,Head,Top,false)||
     !UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC,Feet,Bottom,false))return;
  if(Top.X<0||Top.X>=Extent.X||Top.Y<0||Top.Y>=Extent.Y||Bottom.Y<=Top.Y)return;
  const double Half=FMath::Max(5.,(Bottom.Y-Top.Y)*.31);
  Occupied.Add(NXTNameplateRules::Rect{Top.X-Half,Top.Y,Half*2.,Bottom.Y-Top.Y});
  Candidates.Add(FTrainerPlateCandidate{&Name,Kind,Top});
 };
 for(const auto& Ref:Players)
 {
  const auto* Pawn=Ref.Get();FVector Head,Feet;
  if(Pawn&&Pawn->MapId==Map&&Pawn->GetNameplateAnchors(Head,Feet))
   Collect(Pawn->GetTrainerCaption(),Pawn==Viewer?OwnTrainer:OtherTrainer,Head,Feet);
 }
 for(const auto& Ref:Rivals)
 {
  const auto* Bot=Ref.Get();FVector Head,Feet;
  if(Bot&&Bot->Rival.MapId==Map&&FVector::DistSquared2D(Viewer->GetActorLocation(),Bot->GetActorLocation())<=Radius*Radius&&
     Bot->GetNameplateAnchors(Head,Feet))
   Collect(Bot->Rival.Name,Bot->Rival.bBusy?BusyRival:FreeRival,Head,Feet);
 }
 int32 Index=0;
 for(const auto& Candidate:Candidates)
 {
  PreparePlate(Index,*Candidate.Name,Candidate.Kind,Scale);
  auto* Frame=Plates[Index].Get();
  const auto Size=States[Index].Size;
  NXTNameplateRules::Rect Rect{};
  if(NXTNameplateRules::Place(Candidate.Head.X,Candidate.Head.Y,Size.X,Size.Y,Extent.X,Extent.Y,Scale,Occupied.GetData(),Occupied.Num(),Rect))
  {
   Occupied.Add(Rect);
   auto* Placement=CastChecked<UCanvasPanelSlot>(Frame->Slot);
   const FVector2D Position(Rect.X,Rect.Y);
   if(Placement->GetPosition()!=Position)Placement->SetPosition(Position);
   if(Frame->GetVisibility()!=ESlateVisibility::HitTestInvisible)Frame->SetVisibility(ESlateVisibility::HitTestInvisible);
  }
  else if(Frame->GetVisibility()!=ESlateVisibility::Collapsed)Frame->SetVisibility(ESlateVisibility::Collapsed);
  ++Index;
 }
 HideFrom(Index);
}
