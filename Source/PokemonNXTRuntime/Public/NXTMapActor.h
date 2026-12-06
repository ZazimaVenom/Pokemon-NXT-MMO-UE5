#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "NXTMapActor.generated.h"
class UTexture2D;
class UMaterialInterface;
class UStaticMesh;
class UPrimitiveComponent;
class UStaticMeshComponent;

USTRUCT()
struct FNXTMapCollisionRect
{
 GENERATED_BODY()
 UPROPERTY() int32 X = 0;
 UPROPERTY() int32 Y = 0;
 UPROPERTY() int32 Width = 1;
 UPROPERTY() int32 Height = 1;
 FNXTMapCollisionRect() = default;
 FNXTMapCollisionRect(int32 InX,int32 InY,int32 W,int32 H) : X(InX),Y(InY),Width(W),Height(H) {}
};

USTRUCT()
struct FNXTMapDecoration
{
 GENERATED_BODY()
 UPROPERTY() int32 ObjectId = -1;
 UPROPERTY() TSoftObjectPtr<UTexture2D> Texture;
 UPROPERTY() FIntPoint Tile;
 UPROPERTY() FVector2D PixelSize = FVector2D(16,32);
 UPROPERTY() int32 Frames = 1;
};
/** One authored source map in the shared 3D level. Art and box colliders are
 * instantiated only around the local camera. Server tile validation remains
 * authoritative regardless of whether any client has loaded the art. */
UCLASS()
class POKEMONNXTRUNTIME_API ANXTMapActor : public AActor
{
 GENERATED_BODY()
public:
 ANXTMapActor();
 UPROPERTY(EditAnywhere, Category="Pokemon NXT") FString MapId;
 UPROPERTY(VisibleAnywhere, Category="Pokemon NXT") FIntPoint Dimensions;
 UPROPERTY() TSoftObjectPtr<UTexture2D> GroundTexture;
 UPROPERTY() TSoftObjectPtr<UTexture2D> OverlayTexture;
 UPROPERTY() TObjectPtr<UMaterialInterface> SpriteMaterial;
 UPROPERTY() TArray<FNXTMapCollisionRect> SolidRectangles;
 UPROPERTY() TArray<FNXTMapDecoration> Decorations;
 virtual void Tick(float DeltaSeconds) override;
 virtual void BeginPlay() override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 void ShowMap(bool bShow);
 // Recover the active map in old/empty project levels without spawning every
 // map or importing any art on a dedicated server.
 static ANXTMapActor* EnsureMap(UWorld* World,const FString& MapId);
 bool IsPresentationReady() const;
private:
 UPROPERTY() TArray<TObjectPtr<UPrimitiveComponent>> Generated;
 UPROPERTY() TObjectPtr<UStaticMesh> Plane;
 UPROPERTY() TObjectPtr<UStaticMeshComponent> GroundPlane;
 UPROPERTY() TObjectPtr<UTexture2D> LoadedGroundTexture;
 bool bReportedMissingAssets=false;
 double NextPresentationRetryTime=0;
 bool ConfigureFromWorldData();
 bool bShown = false;
 int32 FieldRevision = -1;
 float AppliedTileSize = -1.f;
 UStaticMeshComponent* AddPlane(UTexture2D* Texture,FVector Position,FVector2D Size,float URepeat=1.f);
 UStaticMeshComponent* AddPlaneRegion(UTexture2D* Texture,FVector Position,FVector2D Size,FVector2D UVScale,FVector2D UVOffset);
};
