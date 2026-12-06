#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Dom/JsonObject.h"
#include "NXTWorldData.generated.h"

class UMaterialInterface;

/** Read-only published NXT content. Shared data is never changed for a player. */
UCLASS()
class POKEMONNXTRUNTIME_API UNXTWorldData : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 TSharedPtr<FJsonObject> Root;
 TSharedPtr<FJsonObject> Manifest;
 const TSharedPtr<FJsonObject>& GetSpriteBounds();
 const TSharedPtr<FJsonObject> Map(const FString& MapId) const;
 bool IsWalkable(const FString& MapId, FIntPoint Tile, bool bSurf=false) const;
 FVector TileToWorld(const FString& MapId, FIntPoint Tile) const;
 FIntPoint SpawnTile(const FString& MapId) const;
 // Shared presentation material. Missing imports are reported and retried.
 UMaterialInterface* LoadSpriteMaterial();
 static FString AssetPath(const FString& RelativeFile);
 static FString AssetPackage(const FString& RelativeFile);
 static TSharedPtr<FJsonObject> LoadData(const FString& FileName);
 const TArray<FString>& GetMapIds() const { return MapIds; }
 bool IsReady() const { return Root.IsValid() && MapIds.Num() > 0; }
 static bool IsWaterBehavior(int32 Behavior);
 float GetTileSize() const;
 float GetStepSeconds() const;
 void ApplyHostTileSize(float TileSize);
 void ApplyHostStepSeconds(float StepSeconds);
 void ResetHostSettings();
private:
 TSharedPtr<FJsonObject> SpriteBounds;
 bool bCheckedBounds=false;
 UPROPERTY() TObjectPtr<UMaterialInterface> SpriteMaterial;
 bool bReportedMissingSpriteMaterial=false;
 TArray<FString> MapIds;
 TMap<FString,int32> MapIndex;
 float HostTileSize=100.f;
 float HostStepSeconds=.18f;
};
