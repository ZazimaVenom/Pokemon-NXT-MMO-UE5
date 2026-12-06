#include "NXTChoice.h"
#include "NXTUITheme.h"

UNXTChoice::UNXTChoice(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer)
{
 using namespace NXTUITheme;
 auto Face=GetFont();
 Face.Size=14;
 InitFont(Face);
 InitForegroundColor(FSlateColor(Ivory()));
 SetContentPadding(FMargin(12,8));
 auto Style=GetWidgetStyle();
 Style.ComboButtonStyle.ButtonStyle=Buttons(Hex(0x172F49),Ocean(),Ink(),Edge());
 Style.ComboButtonStyle.MenuBorderBrush=Round(Ink(),Edge(),9.f,2.f);
 Style.ComboButtonStyle.MenuBorderPadding=FMargin(5);
 Style.ComboButtonStyle.DownArrowImage.TintColor=FSlateColor(Mint());
 Style.MenuRowPadding=FMargin(9,6);
 SetWidgetStyle(Style);
 auto Row=GetItemStyle();
 Row.EvenRowBackgroundBrush=Round(Ink(),Ink(),5.f,0);
 Row.OddRowBackgroundBrush=Round(Hex(0x19324D),Ink(),5.f,0);
 Row.EvenRowBackgroundHoveredBrush=Row.OddRowBackgroundHoveredBrush=Round(Ocean(),Edge(),5.f,1.f);
 Row.ActiveBrush=Row.InactiveBrush=Round(Hex(0x205459),Mint(),5.f,1.f);
 Row.ActiveHoveredBrush=Row.InactiveHoveredBrush=Round(Hex(0x25616B),Sun(),5.f,1.f);
 Row.TextColor=Row.SelectedTextColor=FSlateColor(Ivory());
 SetItemStyle(Row);
}
