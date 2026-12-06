#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Styling/SlateTypes.h"

// Palette constants are sRGB swatches. Slate expects linear colour.
namespace NXTUITheme
{
inline FLinearColor Hex(uint32 RGB, float Alpha=1.f)
{
 FLinearColor Result=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB),255));
 Result.A=Alpha;
 return Result;
}
inline FLinearColor Ink(){return Hex(0x13253D);}
inline FLinearColor Ocean(){return Hex(0x213F5B);}
inline FLinearColor Ivory(){return Hex(0xFFF9E9);}
inline FLinearColor Sun(){return Hex(0xFFD056);}
inline FLinearColor Coral(){return Hex(0xF85958);}
inline FLinearColor Mint(){return Hex(0x55E4BA);}
inline FLinearColor Edge(){return Hex(0x4C7494);}
inline FLinearColor Mist(){return Hex(0xB3CEE1);}
inline FSlateBrush Round(FLinearColor Fill, FLinearColor Stroke, float Radius, float Thickness)
{
 return FSlateRoundedBoxBrush(Fill,Radius,Stroke,Thickness,FVector2f(8,8));
}
inline void Plate(UBorder* Border,FLinearColor Fill,FLinearColor Stroke,float Radius=10.f,float Thickness=2.f)
{
 Border->SetBrush(Round(Fill,Stroke,Radius,Thickness));
 Border->SetBrushColor(FLinearColor::White);
}
inline FButtonStyle Buttons(FLinearColor Fill,FLinearColor Hover,FLinearColor Press,FLinearColor Stroke)
{
 FButtonStyle Style;
 Style.Normal=Round(Fill,Stroke,8.f,1.5f);
 Style.Hovered=Round(Hover,Sun(),8.f,2.f);
 Style.Pressed=Round(Press,Mint(),8.f,2.f);
 Style.Disabled=Round(Hex(0x334960),Hex(0x44596F),8.f,1.f);
 Style.NormalPadding=FMargin(0,0,0,2);
 Style.PressedPadding=FMargin(0,2,0,0);
 return Style;
}
inline FProgressBarStyle Meter()
{
 FProgressBarStyle Style;
 Style.BackgroundImage=Round(Hex(0x091A2D),Hex(0x395975),4.f,1.f);
 Style.FillImage=Round(FLinearColor::White,FLinearColor::Transparent,4.f,0);
 return Style;
}
}
