#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NXTRivalSubsystem.h"
#include "NXTRivalActor.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UTexture2D;
/** A bounded visible proxy. Simulation and follower coordinates remain on the host. */
UCLASS()
class POKEMONNXTRUNTIME_API ANXTRivalActor : public AActor
{
 GENERATED_BODY()
public:
 ANXTRivalActor();
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual bool IsNetRelevantFor(const AActor* RealViewer,const AActor* ViewTarget,const FVector& SrcLocation) const override;
 virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
 void SetView(const FNXTRivalView& NewView, FVector Position);
 UPROPERTY(ReplicatedUsing=OnRep_View, BlueprintReadOnly, Category="Pokemon NXT") FNXTRivalView Rival;
 // Tracks the interpolated sprite, not the replicated destination tile.
 bool GetNameplateAnchors(FVector& Head,FVector& Feet) const;
private:
 UPROPERTY() TObjectPtr<USceneComponent> VisualRoot;
 UPROPERTY() TObjectPtr<USceneComponent> FollowerRoot;
 UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Sprite;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> FollowerSprite;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> WildAlert;
 UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Stars;
 UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
 UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FollowerMaterial;
 UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> AlertMaterial;
 UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> StarMaterials;
 UPROPERTY(Transient) TObjectPtr<UTexture2D> TrainerTexture;
 UPROPERTY(Transient) TObjectPtr<UTexture2D> FollowerTexture;
 UFUNCTION() void OnRep_View();
 void UpdateLocalVisibility();
 void RefreshVisualAssets();
 void UpdateFrames(double Time);
 FString RenderMap,LastVisualKey;
 FIntPoint RenderTile=FIntPoint(-1,-1),RenderFollower=FIntPoint(-1,-1);
 FVector VisualStart=FVector::ZeroVector,FollowerStart=FVector::ZeroVector,FollowerTarget=FVector::ZeroVector;
 FLinearColor FollowerColor=FLinearColor::White;
 double MoveTime=0;
 float MoveDuration=.14f,AppliedTileSize=-1.f;
 int32 SpriteFrames=18,SpriteWidth=16,SpriteHeight=32,VisibleTop=12;
 bool bReady=false,bWasMoving=false,bVisibleOnLocalMap=false;
};
