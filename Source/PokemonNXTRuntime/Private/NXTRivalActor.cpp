#include "NXTRivalActor.h"
#include "NXTRivalVisualRules.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "NXTPlayerPawn.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace NXTRivalPresentation
{
using J=TSharedPtr<FJsonObject>;
J Object(const J& Root,const FString& Key){const J* P=nullptr;return Root&&Root->TryGetObjectField(Key,P)?*P:nullptr;}
FString String(const J& Root,const FString& Key,const FString& Default=FString()){FString Value;return Root&&Root->TryGetStringField(Key,Value)?Value:Default;}
int32 Number(const J& Root,const FString& Key,int32 Default){double Value;return Root&&Root->TryGetNumberField(Key,Value)?static_cast<int32>(Value):Default;}
FLinearColor VarietyColor(const J& Root,const FString& Variety)
{
 const FString Color=String(Object(Object(Object(Root,TEXT("varietyPolicy")),TEXT("definitions")),Variety),TEXT("color"));
 if(Color.Len()==7&&Color.StartsWith(TEXT("#")))return FLinearColor::FromSRGBColor(FColor::FromHex(Color));
 if(Variety==TEXT("ancient"))return FLinearColor::FromSRGBColor(FColor(255,170,85));
 if(Variety==TEXT("metallic"))return FLinearColor::FromSRGBColor(FColor(145,220,236));
 if(Variety==TEXT("shiny"))return FLinearColor::FromSRGBColor(FColor(255,240,122));
 if(Variety==TEXT("mystic"))return FLinearColor::FromSRGBColor(FColor(196,154,255));
 return FLinearColor::FromSRGBColor(FColor(248,121,179));
}
UTexture2D* Mask(bool Alert)
{
 // Small shared pixel masks. No particles, widgets or textures are allocated
 // by the render tick; existing materials retain their referenced texture.
 static TWeakObjectPtr<UTexture2D> StarCache,AlertCache;auto& Cache=Alert?AlertCache:StarCache;
 if(Cache.IsValid())return Cache.Get();const int32 Size=Alert?13:9;
 auto* Texture=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8);if(!Texture||!Texture->GetPlatformData())return nullptr;
 auto& Mip=Texture->GetPlatformData()->Mips[0];auto* Pixels=static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));if(!Pixels){Mip.BulkData.Unlock();return nullptr;}
 for(int32 Y=0;Y<Size;++Y)for(int32 X=0;X<Size;++X)
 {
  FColor Color(255,255,255,0);
  if(!Alert){if(FMath::Abs(X-4)+FMath::Abs(Y-4)<=2||X==4||Y==4)Color=FColor::White;}
  else
  {
   const bool Body=X>=1&&X<=11&&Y>=1&&Y<=11&&!((X==1||X==11)&&(Y==1||Y==11));
   if(Body){const bool Edge=X==1||X==11||Y==1||Y==11||((X==2||X==10)&&(Y==2||Y==10));Color=Edge?FColor(36,55,44):FColor(255,247,199);}
   if(X>=5&&X<=7&&((Y>=3&&Y<=7)||Y==9))Color=FColor(38,49,38);
  }
  Pixels[Y*Size+X]=Color;
 }
 Mip.BulkData.Unlock();Texture->NeverStream=true;Texture->Filter=TF_Nearest;Texture->AddressX=TA_Clamp;Texture->AddressY=TA_Clamp;Texture->SRGB=true;Texture->UpdateResource();Cache=Texture;return Texture;
}
}

ANXTRivalActor::ANXTRivalActor()
{
 bReplicates=true;SetReplicateMovement(false);PrimaryActorTick.bCanEverTick=true;
 SetNetUpdateFrequency(15.f);SetMinNetUpdateFrequency(2.f);SetNetCullDistanceSquared(FMath::Square(2500.f));
 SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("RivalRoot")));
 VisualRoot=CreateDefaultSubobject<USceneComponent>(TEXT("TrainerVisual"));VisualRoot->SetupAttachment(GetRootComponent());
 FollowerRoot=CreateDefaultSubobject<USceneComponent>(TEXT("FollowerVisual"));FollowerRoot->SetupAttachment(GetRootComponent());
 static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
 auto MakePlane=[&](FName Name,USceneComponent* Parent)
 {auto* C=CreateDefaultSubobject<UStaticMeshComponent>(Name);C->SetupAttachment(Parent);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCastShadow(false);C->SetReceivesDecals(false);C->SetHiddenInGame(true);if(Plane.Succeeded())C->SetStaticMesh(Plane.Object);return C;};
 Sprite=MakePlane(TEXT("TrainerSprite"),VisualRoot);FollowerSprite=MakePlane(TEXT("FollowerSprite"),FollowerRoot);WildAlert=MakePlane(TEXT("WildBattleAlert"),VisualRoot);
 for(int32 I=0;I<4;++I)Stars.Add(MakePlane(FName(*FString::Printf(TEXT("VarietyStar%d"),I)),FollowerRoot));
}
void ANXTRivalActor::BeginPlay()
{
 Super::BeginPlay();SetNetCullDistanceSquared(FMath::Square(FMath::Clamp(GetDefault<UNXTSettings>()->RivalVisibleRadius,500.f,10000.f)+500.f));
 if(GetNetMode()==NM_DedicatedServer){SetActorTickEnabled(false);OnRep_View();return;}
 auto* ArtData=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;
 auto* Base=ArtData?ArtData->LoadSpriteMaterial():nullptr;
 if(Base)
 {
  auto CreateMaterial=[&](UStaticMeshComponent* C){auto* M=UMaterialInstanceDynamic::Create(Base,this);C->SetMaterial(0,M);return M;};
  Material=CreateMaterial(Sprite);FollowerMaterial=CreateMaterial(FollowerSprite);AlertMaterial=CreateMaterial(WildAlert);
  AlertMaterial->SetTextureParameterValue(TEXT("Texture"),NXTRivalPresentation::Mask(true));
  auto* EffectBase=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PokemonNXT/Materials/M_NXTEffect.M_NXTEffect"));
  if(!EffectBase||!EffectBase->GetShadingModels().HasOnlyShadingModel(MSM_Unlit)){static bool Warned=false;if(!Warned){Warned=true;UE_LOG(LogTemp,Warning,TEXT("Pokemon NXT: unlit translucent rival effect material is missing or stale. Run Import and Set Up; stars use the masked fallback until setup is complete."));}EffectBase=Base;}
  for(auto C:Stars){auto* M=UMaterialInstanceDynamic::Create(EffectBase,this);C->SetMaterial(0,M);M->SetTextureParameterValue(TEXT("Texture"),NXTRivalPresentation::Mask(false));StarMaterials.Add(M);}
 }
 bReady=true;OnRep_View();
}
void ANXTRivalActor::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);if(!bReady)return;
 if(auto* Data=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;Data&&AppliedTileSize!=Data->GetTileSize())OnRep_View();
 UpdateLocalVisibility();if(!bVisibleOnLocalMap)return;
 const double Now=GetWorld()->GetTimeSeconds();const bool Reduced=GetDefault<UNXTSettings>()->bReducedMotion;
 const float Alpha=float(NXTRivalVisualRules::Interpolation(Now-MoveTime,MoveDuration,Reduced));
 VisualRoot->SetRelativeLocation(FMath::Lerp(VisualStart,FVector::ZeroVector,Alpha));FollowerRoot->SetRelativeLocation(FMath::Lerp(FollowerStart,FollowerTarget,Alpha));UpdateFrames(Now);
}
bool ANXTRivalActor::IsNetRelevantFor(const AActor* RealViewer,const AActor* ViewTarget,const FVector& SrcLocation) const
{
 const auto* Viewer=Cast<ANXTPlayerPawn>(ViewTarget);
 if(!Viewer)if(const auto* Controller=Cast<APlayerController>(RealViewer))Viewer=Cast<ANXTPlayerPawn>(Controller->GetPawn());
 if(!Viewer)Viewer=Cast<ANXTPlayerPawn>(RealViewer);
 return Viewer&&!Rival.MapId.IsEmpty()&&Viewer->MapId==Rival.MapId&&Super::IsNetRelevantFor(RealViewer,ViewTarget,SrcLocation);
}
void ANXTRivalActor::UpdateLocalVisibility()
{
 if(GetNetMode()==NM_DedicatedServer||!GetWorld())return;bool Visible=false;
 for(auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
 {
  const APlayerController* Controller=It->Get();if(!Controller||!Controller->IsLocalController())continue;
  const auto* Viewer=Cast<ANXTPlayerPawn>(Controller->GetPawn());if(Viewer&&!Rival.MapId.IsEmpty()&&Viewer->MapId==Rival.MapId){Visible=true;break;}
 }
 if(Visible==bVisibleOnLocalMap)return;bVisibleOnLocalMap=Visible;
 // Only components are hidden locally: hiding a listen-host actor also changes
 // replication relevancy for the other players.
 Sprite->SetHiddenInGame(!Visible);FollowerSprite->SetHiddenInGame(!Visible);WildAlert->SetHiddenInGame(!Visible);for(auto C:Stars)C->SetHiddenInGame(!Visible);
}
void ANXTRivalActor::SetView(const FNXTRivalView& NewView,FVector Position)
{
 if(!HasAuthority())return;Rival=NewView;
 // The view owns cosmetic client interpolation. Dedicated hosts only need an
 // exact authority location for relevancy; actor movement is not replicated.
 if(GetNetMode()==NM_DedicatedServer)SetActorLocation(Position);else OnRep_View();ForceNetUpdate();
}
void ANXTRivalActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ANXTRivalActor,Rival);}
void ANXTRivalActor::OnRep_View()
{
 if(!GetGameInstance())return;auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();if(!Data||!Data->Root||!Data->Map(Rival.MapId))return;
 const FVector Target=Data->TileToWorld(Rival.MapId,Rival.Tile),Follow=Data->TileToWorld(Rival.MapId,Rival.FollowerTile);const float T=Data->GetTileSize();
 if(GetNetMode()==NM_DedicatedServer){SetActorLocation(Target);return;}
 const bool ScaleChanged=AppliedTileSize!=T,Changed=RenderMap!=Rival.MapId||RenderTile!=Rival.Tile||ScaleChanged,FollowChanged=RenderMap!=Rival.MapId||RenderFollower!=Rival.FollowerTile;
 if(Changed||FollowChanged)
 {
  const bool Smooth=bReady&&!ScaleChanged&&!GetDefault<UNXTSettings>()->bReducedMotion&&RenderMap==Rival.MapId&&RenderTile.X>=0&&FVector::DistSquared2D(GetActorLocation(),Target)<=FMath::Square(T*2.1f);
  const FVector OldVisual=VisualRoot->GetComponentLocation(),OldFollower=FollowerRoot->GetComponentLocation();SetActorLocation(Target);
  VisualStart=Smooth?OldVisual-Target:FVector::ZeroVector;FollowerStart=Smooth?OldFollower-Target:Follow-Target;FollowerTarget=Follow-Target;
  MoveTime=GetWorld()->GetTimeSeconds();MoveDuration=float(NXTRivalVisualRules::Duration(Rival.StepSeconds));bWasMoving=Changed&&Smooth;
  VisualRoot->SetRelativeLocation(VisualStart);FollowerRoot->SetRelativeLocation(FollowerStart);RenderMap=Rival.MapId;RenderTile=Rival.Tile;RenderFollower=Rival.FollowerTile;AppliedTileSize=T;
 }
 else SetActorLocation(Target);
 if(!bReady)return;RefreshVisualAssets();
 UpdateLocalVisibility();UpdateFrames(GetWorld()->GetTimeSeconds());
}
void ANXTRivalActor::RefreshVisualAssets()
{
 using namespace NXTRivalPresentation;
 const FString Key=FString::FromInt(Rival.Id%2)+TEXT("|")+Rival.FollowerSpecies+TEXT("|")+Rival.FollowerVariety;if(Key==LastVisualKey)return;LastVisualKey=Key;
 const auto Root=GetGameInstance()->GetSubsystem<UNXTWorldData>()->Root;
 // Both original autonomous appearances use Kanto trainer sheets on either
 // region's maps. Stable rival identity selects Red or Leaf.
 const auto Spec=Object(Object(Object(Root,TEXT("objects")),TEXT("kanto")),Rival.Id%2?TEXT("0"):TEXT("7"));
 SpriteWidth=Number(Spec,TEXT("width"),16);SpriteHeight=Number(Spec,TEXT("height"),32);SpriteFrames=FMath::Max(1,Number(Spec,TEXT("frames"),18));VisibleTop=Number(Spec,TEXT("visibleTop"),12);
 const FString TrainerPath=String(Spec,TEXT("image"));TrainerTexture=TrainerPath.IsEmpty()?nullptr:LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(TrainerPath));if(Material&&TrainerTexture)Material->SetTextureParameterValue(TEXT("Texture"),TrainerTexture);
 const auto Species=Object(Object(Root,TEXT("species")),Rival.FollowerSpecies);const FString Icon=String(Species,TEXT("icon"));FollowerTexture=Icon.IsEmpty()?nullptr:LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(Icon));if(FollowerMaterial&&FollowerTexture)FollowerMaterial->SetTextureParameterValue(TEXT("Texture"),FollowerTexture);
 FollowerColor=VarietyColor(Root,Rival.FollowerVariety);
}
void ANXTRivalActor::UpdateFrames(double Time)
{
 if(!bReady)return;const auto* Settings=GetDefault<UNXTSettings>();const float T=AppliedTileSize>0?AppliedTileSize:100.f,P=T/16.f;
 const bool Reduced=Settings->bReducedMotion,Mirror=Rival.Direction==3;
 const bool Moving=NXTRivalVisualRules::Moving(Time-MoveTime,MoveDuration,bWasMoving,Rival.bBusy,Reduced);const int32 Frame=NXTRivalVisualRules::TrainerFrame(Rival.Direction,SpriteFrames,Time,Moving);
 const float Depth=4.f+Rival.Tile.Y*.05f-GetActorLocation().Z,FollowDepth=4.f+Rival.FollowerTile.Y*.05f-GetActorLocation().Z;
 Sprite->SetVisibility(Material&&TrainerTexture);Sprite->SetRelativeScale3D(FVector(SpriteWidth*P/100.f,SpriteHeight*P/100.f,1));Sprite->SetRelativeLocation(FVector(0,T*.5f-SpriteHeight*P*.5f,Depth+.02f));
 if(Material){Material->SetVectorParameterValue(TEXT("UVScale"),FLinearColor((Mirror?-1.f:1.f)/SpriteFrames,1,0,0));Material->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor(float(Frame+(Mirror?1:0))/SpriteFrames,0,0,0));Material->SetVectorParameterValue(TEXT("Tint"),FLinearColor::White);}
 const bool ShowFollower=Settings->bShowFollowers&&FollowerTexture&&FollowerMaterial&&!Rival.FollowerSpecies.IsEmpty();FollowerSprite->SetVisibility(ShowFollower);FollowerSprite->SetRelativeScale3D(FVector(25.6f*P/100.f,25.6f*P/100.f,1));FollowerSprite->SetRelativeLocation(FVector(0,T*.5f-10.8f*P,FollowDepth));
 if(ShowFollower){const float Width=FMath::Max(32,FollowerTexture->GetSizeX()),Height=FMath::Max(32,FollowerTexture->GetSizeY());const int32 Offset=NXTRivalVisualRules::FollowerFrame(Time,Reduced)*32;FollowerMaterial->SetVectorParameterValue(TEXT("UVScale"),FLinearColor(32.f/Width,32.f/Height,0,0));FollowerMaterial->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor(FMath::Min(float(Offset),Width-32)/Width,0,0,0));}
 const bool ShowStars=ShowFollower&&Settings->bShowVarietyEffects&&Rival.FollowerVariety!=TEXT("normal");
 for(int32 I=0;I<Stars.Num();++I)
 {
  const auto Pose=NXTRivalVisualRules::Sparkle(I,Time,Reduced);Stars[I]->SetVisibility(ShowStars&&Pose.Visible&&StarMaterials.IsValidIndex(I));if(!ShowStars||!Pose.Visible)continue;
  Stars[I]->SetRelativeLocation(FVector(Pose.X*P,T*.5+Pose.Y*P,FollowDepth+.03f));Stars[I]->SetRelativeScale3D(FVector(Pose.Size*P/100.,Pose.Size*P/100.,1));
  if(StarMaterials.IsValidIndex(I)){FLinearColor Tint=FollowerColor;Tint.A=float(Pose.Opacity);StarMaterials[I]->SetVectorParameterValue(TEXT("Tint"),Tint);}
 }
 const float AlertSize=6.f*P;WildAlert->SetVisibility(Rival.bWildBattle&&AlertMaterial);WildAlert->SetRelativeScale3D(FVector(AlertSize/100.f,AlertSize/100.f,1));WildAlert->SetRelativeLocation(FVector(SpriteWidth*P*.28f,T*.5f-SpriteHeight*P-AlertSize*.65f,Depth+.04f));
}

bool ANXTRivalActor::GetNameplateAnchors(FVector& Head,FVector& Feet) const
{
 if(!bReady||!bVisibleOnLocalMap||AppliedTileSize<=0||RenderMap!=Rival.MapId||IsHidden()||!Sprite->IsVisible())return false;
 Feet=VisualRoot->GetComponentLocation()+FVector(0,AppliedTileSize*.5,0);
 // Reserve space above the exclamation sprite when the rival finds a wild battle.
 const double HeightPixels=Rival.bWildBattle&&AlertMaterial?SpriteHeight+7.:SpriteHeight-VisibleTop;
 Head=Feet-FVector(0,HeightPixels*AppliedTileSize/16.,0);
 return true;
}
