#include "NXTMapActor.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "NXTFieldGameplay.h"
#include "NXTPlayerPawn.h"
#include "Engine/GameInstance.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
// Merge an exact tile mask into non-overlapping rectangles. Both collision and
// foreground cropping use this, so a transparent replacement really removes
// the original foreground tile instead of exposing a closed door underneath.
TArray<FNXTMapCollisionRect> MergeTiles(const TArray<bool>& Mask,FIntPoint Dimensions)
{
 TArray<FNXTMapCollisionRect> Rectangles;TMap<FIntPoint,FNXTMapCollisionRect> Active;
 for(int32 Y=0;Y<Dimensions.Y;++Y)
 {
  TMap<FIntPoint,FNXTMapCollisionRect> Next;int32 X=0;
  while(X<Dimensions.X)
  {
   if(!Mask[Y*Dimensions.X+X]){++X;continue;}const int32 Start=X;while(X<Dimensions.X&&Mask[Y*Dimensions.X+X])++X;
   const FIntPoint Key(Start,X-Start);if(auto* Existing=Active.Find(Key)){auto R=*Existing;R.Height++;Next.Add(Key,R);Active.Remove(Key);}else Next.Add(Key,FNXTMapCollisionRect(Start,Y,X-Start,1));
  }
  for(const auto& Pair:Active)Rectangles.Add(Pair.Value);Active=MoveTemp(Next);
 }
 for(const auto& Pair:Active)Rectangles.Add(Pair.Value);return Rectangles;
}
}

ANXTMapActor::ANXTMapActor()
{
 PrimaryActorTick.bCanEverTick=true; PrimaryActorTick.TickInterval=0.35f;
 SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("MapRoot")));
 static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
 Plane=Mesh.Object;
 bReplicates=false;
}
bool ANXTMapActor::ConfigureFromWorldData()
{
 auto* Data=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;
 const auto Map=Data?Data->Map(MapId):nullptr;
 if(!Map)return false;
 const FIntPoint ExpectedDimensions(Map->GetIntegerField(TEXT("width")),Map->GetIntegerField(TEXT("height")));
 if(ExpectedDimensions.X<=0||ExpectedDimensions.Y<=0)return false;
 const float T=Data->GetTileSize();
 const FVector Center=Data->TileToWorld(MapId,FIntPoint::ZeroValue);
 const FVector Origin(Center.X-T*.5f,Center.Y-T*.5f,0);
 if(Dimensions!=ExpectedDimensions||AppliedTileSize!=T||!GetActorLocation().Equals(Origin)
  ||!GetActorRotation().IsNearlyZero()||!GetActorScale3D().Equals(FVector::OneVector))
 {
  ShowMap(false);Dimensions=ExpectedDimensions;AppliedTileSize=T;
  SetActorTransform(FTransform(FRotator::ZeroRotator,Origin,FVector::OneVector));
 }
 FString Source;
 if(GroundTexture.IsNull()&&Map->TryGetStringField(TEXT("ground"),Source)&&!Source.IsEmpty())GroundTexture=TSoftObjectPtr<UTexture2D>(FSoftObjectPath(UNXTWorldData::AssetPath(Source)));
 if(OverlayTexture.IsNull()&&Map->TryGetStringField(TEXT("overlay"),Source)&&!Source.IsEmpty())OverlayTexture=TSoftObjectPtr<UTexture2D>(FSoftObjectPath(UNXTWorldData::AssetPath(Source)));
 // Old levels may still serialize a valid but lit material. Always obtain the
 // same checked unlit graph as the trainers, including on recovered map actors.
 if(GetNetMode()!=NM_DedicatedServer)SpriteMaterial=Data->LoadSpriteMaterial();
 SetActorHiddenInGame(false);GetRootComponent()->SetVisibility(true,true);
 return true;
}
ANXTMapActor* ANXTMapActor::EnsureMap(UWorld* World,const FString& Id)
{
 if(!World||World->GetNetMode()==NM_DedicatedServer||Id.IsEmpty())return nullptr;
 auto* Data=World->GetGameInstance()?World->GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;
 if(!Data||!Data->Map(Id))return nullptr;
 ANXTMapActor* Result=nullptr;
 for(TActorIterator<ANXTMapActor> It(World);It;++It)if(It->MapId==Id){Result=*It;break;}
 if(!Result)
 {
  FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
  Result=World->SpawnActor<ANXTMapActor>(ANXTMapActor::StaticClass(),FTransform::Identity,Params);
  if(!Result)return nullptr;
  Result->MapId=Id;
  UE_LOG(LogTemp,Display,TEXT("Pokemon NXT recovered missing local map actor: %s"),*Id);
 }
 Result->SetActorTickEnabled(true);
 if(Result->ConfigureFromWorldData())Result->ShowMap(true);
 return Result;
}
bool ANXTMapActor::IsPresentationReady()const
{
 return bShown&&!IsHidden()&&GroundPlane&&GroundPlane->IsRegistered()&&GroundPlane->IsVisible()
  &&!GroundPlane->bHiddenInGame&&GroundPlane->GetStaticMesh()&&GroundPlane->GetMaterial(0)&&LoadedGroundTexture;
}
void ANXTMapActor::BeginPlay()
{
 Super::BeginPlay();
 if(GetNetMode()==NM_DedicatedServer){SetActorTickEnabled(false);return;}
 ConfigureFromWorldData();
}
void ANXTMapActor::EndPlay(const EEndPlayReason::Type Reason)
{
 ShowMap(false); Super::EndPlay(Reason);
}
void ANXTMapActor::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);
 if(GetNetMode()==NM_DedicatedServer)return;
 auto* Data=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;
 if(Data&&AppliedTileSize!=Data->GetTileSize())ConfigureFromWorldData();
 bool bSelectedMap=false;
 for(FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
  if(APlayerController* PC=It->Get(); PC && PC->IsLocalController())
   if(const auto* Pawn=Cast<ANXTPlayerPawn>(PC->GetPawn());Pawn&&Pawn->MapId==MapId){bSelectedMap=true;break;}
 if(auto* Field=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTFieldGameplay>():nullptr)
  if(FieldRevision!=Field->GetClientRevision()){FieldRevision=Field->GetClientRevision();if(bShown)ShowMap(false);}
 ShowMap(bSelectedMap);
}
UStaticMeshComponent* ANXTMapActor::AddPlane(UTexture2D* Texture,FVector Position,FVector2D Size,float URepeat)
{
 return AddPlaneRegion(Texture,Position,Size,FVector2D(URepeat,1),FVector2D::ZeroVector);
}
UStaticMeshComponent* ANXTMapActor::AddPlaneRegion(UTexture2D* Texture,FVector Position,FVector2D Size,FVector2D UVScale,FVector2D UVOffset)
{
 if(!Texture || !Plane || !SpriteMaterial) return nullptr;
 UStaticMeshComponent* C=NewObject<UStaticMeshComponent>(this);
 C->SetupAttachment(GetRootComponent());
 C->SetStaticMesh(Plane);
 C->SetRelativeLocation(Position);
 C->SetRelativeScale3D(FVector(Size.X/100.f,Size.Y/100.f,1));
 C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 C->SetCastShadow(false);C->SetReceivesDecals(false);
 UMaterialInstanceDynamic* M=UMaterialInstanceDynamic::Create(SpriteMaterial,C);
 if(!M)return nullptr;
 M->SetTextureParameterValue(TEXT("Texture"),Texture);
 M->SetVectorParameterValue(TEXT("Tint"),FLinearColor::White);
 M->SetVectorParameterValue(TEXT("UVScale"),FLinearColor(UVScale.X,UVScale.Y,0,0));
 M->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor(UVOffset.X,UVOffset.Y,0,0));
 C->SetMaterial(0,M);C->SetVisibility(true);C->SetHiddenInGame(false);C->RegisterComponent();Generated.Add(C);return C;
}
void ANXTMapActor::ShowMap(bool bShow)
{
 if(!bShow)
 {
  bShown=false;GroundPlane=nullptr;LoadedGroundTexture=nullptr;NextPresentationRetryTime=0;
  for(auto C:Generated) if(C) C->DestroyComponent();
  Generated.Empty(); return;
 }
 if(GetNetMode()==NM_DedicatedServer)return;
 if(IsPresentationReady())return;
 if(GetWorld()&&GetWorld()->GetTimeSeconds()<NextPresentationRetryTime)return;
 if(bShown)ShowMap(false);
 if(!ConfigureFromWorldData())return;
 auto* Data=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;
 LoadedGroundTexture=GroundTexture.LoadSynchronous();
 // Repair absent/stale saved references from canonical runtime content.
 if(!LoadedGroundTexture&&Data)if(const auto Map=Data->Map(MapId))
 {
  FString Source;if(Map->TryGetStringField(TEXT("ground"),Source)&&!Source.IsEmpty())
  {
   GroundTexture=TSoftObjectPtr<UTexture2D>(FSoftObjectPath(UNXTWorldData::AssetPath(Source)));
   LoadedGroundTexture=GroundTexture.LoadSynchronous();
  }
 }
 if(!LoadedGroundTexture||!Plane||!SpriteMaterial)
 {
  if(!bReportedMissingAssets)UE_LOG(LogTemp,Error,TEXT("Pokemon NXT cannot render map %s: ground=%s, material=%s, plane=%s. Run Import and Set Up to repair the generated game assets."),*MapId,LoadedGroundTexture?TEXT("ready"):TEXT("missing"),SpriteMaterial?TEXT("ready"):TEXT("missing"),Plane?TEXT("ready"):TEXT("missing"));
  bReportedMissingAssets=true;NextPresentationRetryTime=GetWorld()->GetTimeSeconds()+2.0;return;
 }
 bReportedMissingAssets=false;NextPresentationRetryTime=0;
 const float T=Data?Data->GetTileSize():100.f;
 const FVector2D Size(Dimensions.X*T,Dimensions.Y*T);
 auto* Field=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTFieldGameplay>():nullptr;
 auto Map=Data?Data->Map(MapId):nullptr;auto State=Field?Field->GetClientState(MapId):nullptr;
 TSet<int32> Hidden;TMap<int32,FIntPoint> Moved;TArray<TSharedPtr<FJsonValue>> Patches;
 if(State)
 {
  for(const auto& V:State->GetArrayField(TEXT("hidden")))Hidden.Add(static_cast<int32>(V->AsNumber()));
  for(const auto& V:State->GetArrayField(TEXT("moved"))){auto O=V->AsObject();Moved.Add(O->GetIntegerField(TEXT("id")),FIntPoint(O->GetIntegerField(TEXT("x")),O->GetIntegerField(TEXT("y"))));}
  Patches=State->GetArrayField(TEXT("tiles"));
 }
 GroundPlane=AddPlane(LoadedGroundTexture,FVector(Size.X/2,Size.Y/2,0),Size);
 if(!GroundPlane||!GroundPlane->IsRegistered()){ShowMap(false);return;}
 bShown=true;
 TArray<bool> Solid;Solid.Init(false,Dimensions.X*Dimensions.Y);
 if(Map)
 {
  const auto& Collision=Map->GetArrayField(TEXT("collision"));for(int32 I=0;I<Solid.Num()&&I<Collision.Num();++I)Solid[I]=Collision[I]->AsNumber()!=0;
  const auto Region=MapId.StartsWith(TEXT("kanto_"))?TEXT("kanto"):TEXT("johto");
  const auto Specs=Data->Root->GetObjectField(TEXT("objects"))->GetObjectField(Region);
  for(const auto& V:Map->GetArrayField(TEXT("objects")))
  {
   const auto O=V->AsObject();const int32 Id=O->GetIntegerField(TEXT("id")),Graphic=O->GetIntegerField(TEXT("graphics"));
   const FIntPoint Original(O->GetIntegerField(TEXT("x")),O->GetIntegerField(TEXT("y")));const FIntPoint Position=Moved.Contains(Id)?Moved[Id]:Original;
   const bool IsObstacle=Graphic==95||Graphic==96||Graphic==97||O->HasField(TEXT("storyEvent"));
   auto SetSolid=[&](FIntPoint P,bool Value){if(P.X>=0&&P.Y>=0&&P.X<Dimensions.X&&P.Y<Dimensions.Y)Solid[P.Y*Dimensions.X+P.X]=Value;};
   if(Hidden.Contains(Id)){if(IsObstacle)SetSolid(Original,false);continue;}
   if(Moved.Contains(Id))SetSolid(Original,false);if(IsObstacle)SetSolid(Position,true);
   const TSharedPtr<FJsonObject>* Spec=nullptr;if(!Specs->TryGetObjectField(FString::FromInt(Graphic),Spec))continue;
   const FString Texture=(*Spec)->GetStringField(TEXT("image"));const FVector2D Pixels((*Spec)->GetIntegerField(TEXT("width")),(*Spec)->GetIntegerField(TEXT("height")));
   const FVector2D SpriteSize=Pixels*(T/16.f);const FVector Pos((Position.X+.5f)*T,(Position.Y+1.f)*T-SpriteSize.Y/2.f,4.f+Position.Y*.05f);
   AddPlane(LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(Texture)),Pos,SpriteSize,1.f/FMath::Max(1,(*Spec)->GetIntegerField(TEXT("frames"))));
  }
 }
 else
 {
  for(const auto& D:Decorations){const FVector2D S=D.PixelSize*(T/16.f);AddPlane(D.Texture.LoadSynchronous(),FVector((D.Tile.X+.5f)*T,(D.Tile.Y+1.f)*T-S.Y/2.f,4.f+D.Tile.Y*.05f),S,1.f/FMath::Max(1,D.Frames));}
  for(const auto& R:SolidRectangles)for(int32 Y=R.Y;Y<R.Y+R.Height;++Y)for(int32 X=R.X;X<R.X+R.Width;++X)if(X>=0&&Y>=0&&X<Dimensions.X&&Y<Dimensions.Y)Solid[Y*Dimensions.X+X]=true;
 }
 // Host-selected native tile variants cover only the current owner's view.
 TArray<bool> OriginalOverlay;OriginalOverlay.Init(true,Dimensions.X*Dimensions.Y);
 for(const auto& V:Patches)
 {
  auto Patch=V->AsObject();if(!Patch)continue;const int32 X=Patch->GetIntegerField(TEXT("x")),Y=Patch->GetIntegerField(TEXT("y"));
  if(X<0||Y<0||X>=Dimensions.X||Y>=Dimensions.Y)continue;Solid[Y*Dimensions.X+X]=Patch->GetIntegerField(TEXT("collision"))!=0;
  OriginalOverlay[Y*Dimensions.X+X]=false;
  FString Ground;if(Patch->TryGetStringField(TEXT("ground"),Ground))AddPlane(LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(Ground)),FVector((X+.5f)*T,(Y+.5f)*T,.25f),FVector2D(T,T));
  FString Overlay;if(Patch->TryGetStringField(TEXT("overlay"),Overlay)&&!Overlay.IsEmpty())AddPlane(LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(Overlay)),FVector((X+.5f)*T,(Y+.5f)*T,20.1f),FVector2D(T,T));
 }
 if(!OverlayTexture.IsNull())if(UTexture2D* Overlay=OverlayTexture.LoadSynchronous())for(const auto& R:MergeTiles(OriginalOverlay,Dimensions))
  AddPlaneRegion(Overlay,FVector((R.X+R.Width*.5f)*T,(R.Y+R.Height*.5f)*T,20),FVector2D(R.Width*T,R.Height*T),FVector2D(static_cast<float>(R.Width)/Dimensions.X,static_cast<float>(R.Height)/Dimensions.Y),FVector2D(static_cast<float>(R.X)/Dimensions.X,static_cast<float>(R.Y)/Dimensions.Y));
 // Merge equal horizontal runs vertically after applying personal overrides.
 const auto Rectangles=MergeTiles(Solid,Dimensions);
 for(const FNXTMapCollisionRect& R:Rectangles)
 {
  UBoxComponent* Box=NewObject<UBoxComponent>(this);Box->SetupAttachment(GetRootComponent());
  Box->SetRelativeLocation(FVector((R.X+R.Width*.5f)*T,(R.Y+R.Height*.5f)*T,40));Box->SetBoxExtent(FVector(R.Width*T*.5f,R.Height*T*.5f,40));
  Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);Box->SetCollisionObjectType(ECC_WorldStatic);Box->SetCollisionResponseToAllChannels(ECR_Block);
  Box->SetHiddenInGame(true);Box->SetVisibility(false);Box->RegisterComponent();Generated.Add(Box);
 }
}
