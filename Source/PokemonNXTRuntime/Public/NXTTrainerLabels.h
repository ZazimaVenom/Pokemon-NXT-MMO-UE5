#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "NXTTrainerLabels.generated.h"

class APlayerController;
class ANXTPlayerPawn;
class ANXTRivalActor;
class UBorder;
class UCanvasPanel;
class UTextBlock;

/** One local screen layer, shared by all visible trainers. Never replicated. */
UCLASS()
class POKEMONNXTRUNTIME_API UNXTTrainerLabels : public UUserWidget
{
 GENERATED_BODY()
public:
 void Attach(UCanvasPanel* Canvas);
 virtual TSharedRef<SWidget> RebuildWidget() override;
 virtual void NativeTick(const FGeometry& Geometry,float DeltaTime) override;
private:
 UPROPERTY(Transient) TObjectPtr<UCanvasPanel> Layer;
 UPROPERTY(Transient) TArray<TObjectPtr<UBorder>> Plates;
 UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> Captions;
 struct FPlateState
 {
  FString Name;
  int32 Kind=-1;
  FVector2D Size=FVector2D::ZeroVector;
  double Scale=0;
 };
 TArray<FPlateState> States;
 TArray<TWeakObjectPtr<ANXTPlayerPawn>> Players;
 TArray<TWeakObjectPtr<ANXTRivalActor>> Rivals;
 FString Map;
 float UntilScan=0;
 void Scan(const ANXTPlayerPawn* Viewer);
 void PreparePlate(int32 Index,const FString& Name,int32 Kind,double Scale);
 void HideFrom(int32 Start);
};
