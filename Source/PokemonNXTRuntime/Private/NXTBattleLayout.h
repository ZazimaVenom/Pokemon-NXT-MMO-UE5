#pragma once

#include "NXTUITheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/TextBlock.h"

// The stage and controls share a single virtual screen. UMG scales the entire
// composition once, so DPI and aspect ratio never change hit targets relative
// to the art. Text is allowed to shrink locally for unusual species names.
namespace NXTBattleLayout
{
inline UCanvasPanelSlot* At(UCanvasPanel* Canvas,UWidget* Widget,float X,float Y,float W,float H)
{
 auto* Placement=Canvas->AddChildToCanvas(Widget);
 Placement->SetPosition(FVector2D(X,Y));
 Placement->SetSize(FVector2D(W,H));
 return Placement;
}

inline UBorder* Box(UWidgetTree* Tree,UCanvasPanel* Canvas,float X,float Y,float W,float H,
                    FLinearColor Fill,FLinearColor Stroke,float Radius=0.f,float Thickness=0.f)
{
 auto* Shape=Tree->ConstructWidget<UBorder>();
 NXTUITheme::Plate(Shape,Fill,Stroke,Radius,Thickness);
 Shape->SetPadding(FMargin(0));
 Shape->SetVisibility(ESlateVisibility::HitTestInvisible);
 At(Canvas,Shape,X,Y,W,H);
 return Shape;
}

inline UTextBlock* Label(UWidgetTree* Tree,UCanvasPanel* Canvas,const FString& Value,
                         float X,float Y,float W,float H,int32 Points,FLinearColor Tint,
                         EHorizontalAlignment Align=HAlign_Left)
{
 auto* Fit=Tree->ConstructWidget<UScaleBox>();
 Fit->SetStretch(EStretch::ScaleToFit);
 Fit->SetStretchDirection(EStretchDirection::DownOnly);
 Fit->SetVisibility(ESlateVisibility::HitTestInvisible);
 At(Canvas,Fit,X,Y,W,H);
 auto* Words=Tree->ConstructWidget<UTextBlock>();
 Words->SetText(FText::FromString(Value));
 Words->SetColorAndOpacity(Tint);
 auto Font=Words->GetFont();
 Font.Size=Points;
 Font.TypefaceFontName=FName(TEXT("Bold"));
 Words->SetFont(Font);
 auto* Placement=CastChecked<UScaleBoxSlot>(Fit->AddChild(Words));
 Placement->SetHorizontalAlignment(Align);
 Placement->SetVerticalAlignment(VAlign_Center);
 return Words;
}
}
