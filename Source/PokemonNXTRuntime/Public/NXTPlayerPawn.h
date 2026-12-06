#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "NXTPlayerPawn.generated.h"
struct FNXTProfile;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
class ANXTMapActor;

/** Replicated grid authority with separate, cosmetic interpolation anchors. */
UCLASS()
class POKEMONNXTRUNTIME_API ANXTPlayerPawn : public APawn
{
 GENERATED_BODY()
public:
 ANXTPlayerPawn();
 UPROPERTY(ReplicatedUsing=OnRep_Position, BlueprintReadOnly, Category="Pokemon NXT") FString MapId = TEXT("kanto_3_0");
 UPROPERTY(ReplicatedUsing=OnRep_Position, BlueprintReadOnly, Category="Pokemon NXT") FIntPoint Tile = FIntPoint(10,10);
 UPROPERTY(ReplicatedUsing=OnRep_Position) int32 Facing=0;
 UPROPERTY(ReplicatedUsing=OnRep_Appearance) bool bSurf=false;
 UPROPERTY(ReplicatedUsing=OnRep_Appearance) bool bBicycle=false;
 UPROPERTY(ReplicatedUsing=OnRep_Appearance) FString Appearance=TEXT("red");
 UPROPERTY(ReplicatedUsing=OnRep_Appearance) FString FollowerSpecies;
 UPROPERTY(ReplicatedUsing=OnRep_Appearance) FString FollowerVariety=TEXT("normal");
 UPROPERTY(ReplicatedUsing=OnRep_Appearance) FString SurfSpecies;
 UPROPERTY(ReplicatedUsing=OnRep_Appearance) FString SurfVariety=TEXT("normal");
 UPROPERTY(ReplicatedUsing=OnRep_Position) FIntPoint FollowerTile=FIntPoint(10,10);
 UPROPERTY(ReplicatedUsing=OnRep_Name) FString TrainerName;
 void SetGridPosition(const FString& Map,FIntPoint Position);
 void SetAppearance(const FNXTProfile& Profile);
 void AdjustLocalZoom(int32 Steps);
 float GetCameraWidth()const;
 bool IsPresentationReady()const;
 FString GetPresentationError()const;
 void RefreshLocalPresentation();
 virtual void CalcCamera(float DeltaTime,struct FMinimalViewInfo& OutResult) override;
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
 virtual bool IsNetRelevantFor(const AActor* RealViewer,const AActor* ViewTarget,const FVector& SrcLocation) const override;
 UFUNCTION() void OnRep_Position();
 UFUNCTION() void OnRep_Name();
 const FString& GetTrainerCaption() const {return TrainerCaption;}
 UFUNCTION() void OnRep_Appearance();
 // Tracks the interpolated sprite, not the replicated destination tile.
 bool GetNameplateAnchors(FVector& Head,FVector& Feet) const;
private:
 UPROPERTY() TObjectPtr<class USceneComponent> VisualRoot;
 UPROPERTY() TObjectPtr<class USceneComponent> FollowerRoot;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> Sprite;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> FollowerSprite;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> MountSprite;
 UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Stars;
 UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Wake;
 UPROPERTY() TObjectPtr<class UCameraComponent> Camera;
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SpriteMaterial;
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FollowerMaterial;
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MountMaterial;
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StarMaterial;
 UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WakeMaterial;
 UPROPERTY() TObjectPtr<UTexture2D> FollowerTexture;
 FVector VisualStart=FVector::ZeroVector;
 FVector FollowerStart=FVector::ZeroVector;
 FVector FollowerTarget=FVector::ZeroVector;
 FString TrainerCaption;
 FString RenderMap;
 FIntPoint RenderTile=FIntPoint(-1,-1);
 FIntPoint RenderFollower=FIntPoint(-1,-1);
 FString LastAudioMap;
 FString LastVisualKey;
 double MoveTime=0;
 float MoveDuration=.14f;
 float RenderTileSize=-1.f;
 int32 SpriteFrames=18;
 int32 SpriteWidth=16;
 int32 SpriteHeight=32;
 int32 VisibleTop=12;
 TWeakObjectPtr<ANXTMapActor> LocalMapActor;
 double NextPresentationRefresh=0;
 bool bTrainerTextureReady=false;
 bool bReady=false;
 bool bAnchorFollower=true;
 bool bWasMoving=false;
 bool bLastAudioSurf=false;
 bool bVisibleOnLocalMap=true;
 bool TryInitializeVisuals();
 void UpdateFrames(double Time);
 void UpdateAudio();
 void UpdateMapVisibility();
};
