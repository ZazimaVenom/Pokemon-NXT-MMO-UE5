#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "NXTTypes.h"
#include "NXTBattlePresentationWidget.generated.h"

class UCanvasPanel;
class UImage;
class UBorder;
class UTextBlock;

// Bounded native counterpart of the standalone battle_fx.js event renderer.
// Keep this widget alive across owner-view refreshes so revisions are deduplicated.
UCLASS()
class POKEMONNXTRUNTIME_API UNXTBattlePresentationWidget : public UUserWidget
{
 GENERATED_BODY()
public:
 virtual TSharedRef<SWidget> RebuildWidget() override;
 virtual void NativeTick(const FGeometry& Geometry,float DeltaSeconds) override;
 void SetSnapshot(const FNXTBattleView& View);
 const FNXTBattleView& GetSnapshot() const { return Snapshot; }
 bool IsAnimating() const { return bAnimating; }
 void ResetPresentation();
private:
 UPROPERTY() TObjectPtr<UCanvasPanel> Stage;
 UPROPERTY() TArray<TObjectPtr<UImage>> Sprites;
 UPROPERTY() TArray<TObjectPtr<UTextBlock>> Labels;
 UPROPERTY() TArray<TObjectPtr<UTextBlock>> Levels;
 UPROPERTY() TArray<TObjectPtr<UTextBlock>> Details;
 UPROPERTY() TArray<TObjectPtr<UTextBlock>> HitPoints;
 UPROPERTY() TArray<TObjectPtr<UTextBlock>> MeterLabels;
 UPROPERTY() TArray<TObjectPtr<UBorder>> Meters;
 UPROPERTY() TArray<TObjectPtr<UTextBlock>> Popups;
 TSharedPtr<class FJsonObject> SpriteBounds;
 bool bMirror[2]={false,false};
 FNXTBattleView Snapshot;
 struct FQueuedVisual { FNXTBattleAudioEvent Event; double At=0; };
 struct FSpriteVisual { FString Cue; double Started=0; };
 struct FPopupVisual { double Started=-100; int32 Side=0; };
 TArray<FQueuedVisual> Queue;
 TArray<int32> Seen;
 FSpriteVisual SpriteVisuals[2];
 FPopupVisual PopupVisuals[8];
 int32 LastRevision=-1,NextPopup=0;
 FString BattleId;
 double FinishAt=0;
 bool bAnimating=false;
 void BuildStage();
 void ShowSpecies(int32 Side,const FString& Species,const FString& Variety);
 void Dispatch(const FNXTBattleAudioEvent& Event,double Now);
 void Popup(int32 Side,const FString& Text,const FLinearColor& Color,double Now);
 void RestoreSnapshotImages();
};
