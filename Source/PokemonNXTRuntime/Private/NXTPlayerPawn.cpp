#include "NXTPlayerPawn.h"
#include "NXTPixelPresentation.h"
#include "NXTSettings.h"
#include "NXTTypes.h"
#include "NXTFieldGameplay.h"
#include "NXTAudioSubsystem.h"
#include "NXTWorldData.h"
#include "NXTMapActor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
using J=TSharedPtr<FJsonObject>;
J Object(const J& Root,const FString& Key){const J* P=nullptr;return Root&&Root->TryGetObjectField(Key,P)?*P:nullptr;}
FString String(const J& Root,const FString& Key,const FString& Default=FString()){FString Value;return Root&&Root->TryGetStringField(Key,Value)?Value:Default;}
int32 Number(const J& Root,const FString& Key,int32 Default){double Value;return Root&&Root->TryGetNumberField(Key,Value)?static_cast<int32>(Value):Default;}
FString Front(const J& Species,const FString& Variety)
{
 const FString Extra=String(Object(Object(Species,TEXT("varieties")),Variety),TEXT("front"));
 return !Extra.IsEmpty()?Extra:Variety==TEXT("shiny")?String(Species,TEXT("shiny"),String(Species,TEXT("front"))):String(Species,TEXT("front"));
}
// Bounded pixel masks reproduce the source renderer's primitive stars/wakes.
// They are cosmetic transient textures, independent of account/world state.
UTexture2D* EffectMask(bool Ring)
{
 static TWeakObjectPtr<UTexture2D> StarCache,RingCache;auto& Cache=Ring?RingCache:StarCache;if(Cache.IsValid())return Cache.Get();
 const int32 Size=Ring?32:9;auto* Texture=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8);if(!Texture||!Texture->GetPlatformData())return nullptr;
 auto& Mip=Texture->GetPlatformData()->Mips[0];auto* Pixels=static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
 for(int32 Y=0;Y<Size;++Y)for(int32 X=0;X<Size;++X)
 {
  const float DX=(X+.5f-Size*.5f)/(Size*.5f),DY=(Y+.5f-Size*.5f)/(Size*.5f);const float Radius=FMath::Sqrt(DX*DX+DY*DY);
  const bool Visible=Ring?(Radius>=.73f&&Radius<=.92f):(FMath::Abs(X-4)+FMath::Abs(Y-4)<=2||X==4||Y==4);
  Pixels[Y*Size+X]=Visible?FColor::White:FColor(255,255,255,0);
 }
 Mip.BulkData.Unlock();Texture->NeverStream=true;Texture->Filter=TF_Nearest;Texture->AddressX=TA_Clamp;Texture->AddressY=TA_Clamp;Texture->SRGB=true;Texture->UpdateResource();Cache=Texture;return Texture;
}
FLinearColor VarietyColor(const J& Root,const FString& Variety)
{
 const FString Color=String(Object(Object(Object(Root,TEXT("varietyPolicy")),TEXT("definitions")),Variety),TEXT("color"));
 if(Color.Len()==7&&Color.StartsWith(TEXT("#")))return FLinearColor::FromSRGBColor(FColor::FromHex(Color));
 if(Variety==TEXT("ancient"))return FLinearColor(1,.40f,.09f);if(Variety==TEXT("metallic"))return FLinearColor(.28f,.72f,.84f);
 if(Variety==TEXT("shiny"))return FLinearColor(1,.87f,.21f);if(Variety==TEXT("mystic"))return FLinearColor(.55f,.32f,1);return FLinearColor(1,.24f,.55f);
}
}
ANXTPlayerPawn::ANXTPlayerPawn()
{
 bReplicates=true;SetReplicateMovement(false);SetNetUpdateFrequency(15.f);SetMinNetUpdateFrequency(2.f);SetNetCullDistanceSquared(25000000.f);PrimaryActorTick.bCanEverTick=true;
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
 VisualRoot=CreateDefaultSubobject<USceneComponent>(TEXT("TrainerVisual"));VisualRoot->SetupAttachment(RootComponent);
 FollowerRoot=CreateDefaultSubobject<USceneComponent>(TEXT("FollowerVisual"));FollowerRoot->SetupAttachment(RootComponent);
 static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
 auto MakePlane=[&](FName Name,USceneComponent* Parent){auto* C=CreateDefaultSubobject<UStaticMeshComponent>(Name);C->SetupAttachment(Parent);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCastShadow(false);C->SetReceivesDecals(false);C->SetVisibility(false);if(Plane.Succeeded())C->SetStaticMesh(Plane.Object);return C;};
 Sprite=MakePlane(TEXT("TrainerSprite"),VisualRoot);FollowerSprite=MakePlane(TEXT("FollowerSprite"),FollowerRoot);MountSprite=MakePlane(TEXT("SurfPartner"),VisualRoot);
 for(int32 I=0;I<4;++I)Stars.Add(MakePlane(FName(*FString::Printf(TEXT("VarietyStar%d"),I)),RootComponent));
 for(int32 I=0;I<2;++I)Wake.Add(MakePlane(FName(*FString::Printf(TEXT("SurfWake%d"),I)),VisualRoot));
 Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));Camera->SetupAttachment(VisualRoot);Camera->SetRelativeLocation(FVector(0,0,2500));Camera->SetRelativeRotation(FRotator(-90,-90,0));Camera->ProjectionMode=ECameraProjectionMode::Orthographic;Camera->bAutoCalculateOrthoPlanes=false;Camera->bUpdateOrthoPlanes=false;Camera->OrthoNearClipPlane=1;Camera->OrthoFarClipPlane=20000;
 Camera->bUsePawnControlRotation=false;Camera->SetAutoActivate(true);
 bUseControllerRotationPitch=false;bUseControllerRotationYaw=false;bUseControllerRotationRoll=false;
 AutoPossessAI=EAutoPossessAI::Disabled;
}
void ANXTPlayerPawn::BeginPlay()
{
 Super::BeginPlay();const auto* S=GetDefault<UNXTSettings>();const float Min=FMath::Clamp(S->CameraMinWidth,500.f,8000.f),Max=FMath::Clamp(S->CameraMaxWidth,Min,8000.f);Camera->OrthoWidth=FMath::Clamp(S->CameraWidth,Min,Max);SetNetCullDistanceSquared(FMath::Square(FMath::Max(5000.f,Camera->OrthoWidth)));
 if(GetNetMode()==NM_DedicatedServer){SetActorTickEnabled(false);OnRep_Position();return;}
 NXTPixelPresentation::ConfigureCamera(*Camera);
 TryInitializeVisuals();OnRep_Position();OnRep_Name();
}
bool ANXTPlayerPawn::TryInitializeVisuals()
{
 if(bReady)return true;
 auto* Data=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;
 auto* Base=Data?Data->LoadSpriteMaterial():nullptr;
 if(!Base)return false;
 auto SetMaterial=[&](UStaticMeshComponent* C)
 {
  auto* M=UMaterialInstanceDynamic::Create(Base,this);
  // Existing generated materials may carry an old black Tint default.
  M->SetVectorParameterValue(TEXT("Tint"),FLinearColor::White);C->SetMaterial(0,M);return M;
 };
 SpriteMaterial=SetMaterial(Sprite);FollowerMaterial=SetMaterial(FollowerSprite);MountMaterial=SetMaterial(MountSprite);
 StarMaterial=UMaterialInstanceDynamic::Create(Base,this);StarMaterial->SetVectorParameterValue(TEXT("Tint"),FLinearColor::White);StarMaterial->SetTextureParameterValue(TEXT("Texture"),EffectMask(false));for(auto C:Stars)C->SetMaterial(0,StarMaterial);
 WakeMaterial=UMaterialInstanceDynamic::Create(Base,this);WakeMaterial->SetTextureParameterValue(TEXT("Texture"),EffectMask(true));WakeMaterial->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.52f,.89f,.95f,1));for(auto C:Wake)C->SetMaterial(0,WakeMaterial);
 bReady=true;LastVisualKey.Empty();UpdateMapVisibility();OnRep_Appearance();OnRep_Position();OnRep_Name();return true;
}
void ANXTPlayerPawn::CalcCamera(float DeltaTime,FMinimalViewInfo& OutResult)
{
 // Always use the native overhead camera, including the possession frame.
 // Do not fall back to the pawn's eye position at ground level.
 if(Camera){Camera->GetCameraView(DeltaTime,OutResult);return;}
 Super::CalcCamera(DeltaTime,OutResult);
}
void ANXTPlayerPawn::RefreshLocalPresentation()
{
 if(!IsLocallyControlled()||GetNetMode()==NM_DedicatedServer)return;
 if(Camera&&!Camera->IsActive())Camera->Activate(true);
 if(auto* PC=Cast<APlayerController>(GetController());PC&&PC->GetViewTarget()!=this)PC->SetViewTarget(this);
 const double Now=GetWorld()->GetTimeSeconds();
 if(Now<NextPresentationRefresh)return;NextPresentationRefresh=Now+1.;
 if(!bReady)TryInitializeVisuals();
 if(bReady&&!bTrainerTextureReady){LastVisualKey.Empty();OnRep_Appearance();}
 if(!LocalMapActor.IsValid()||LocalMapActor->MapId!=MapId||!LocalMapActor->IsPresentationReady())
  LocalMapActor=ANXTMapActor::EnsureMap(GetWorld(),MapId);
 UpdateMapVisibility();
}
bool ANXTPlayerPawn::IsPresentationReady()const
{
 if(!bReady||!bTrainerTextureReady||!bVisibleOnLocalMap||!Sprite||!Sprite->IsVisible())return false;
 if(!IsLocallyControlled())return true;
 const auto* PC=Cast<APlayerController>(GetController());
 return PC&&PC->GetViewTarget()==this&&Camera&&Camera->IsActive()
  &&LocalMapActor.IsValid()&&LocalMapActor->MapId==MapId&&LocalMapActor->IsPresentationReady();
}
FString ANXTPlayerPawn::GetPresentationError()const
{
 if(!bReady)return TEXT("World artwork is unavailable. Stop hosting, then run Tools > Pokemon NXT > Import and Set Up to repair the sprite material.");
 if(!bTrainerTextureReady)return TEXT("Trainer artwork is missing. Stop hosting, then run Tools > Pokemon NXT > Import and Set Up to restore the imported textures.");
 if(IsLocallyControlled()&&(!LocalMapActor.IsValid()||LocalMapActor->MapId!=MapId||!LocalMapActor->IsPresentationReady()))
  return TEXT("This map's artwork is unavailable. Use Leave game, then run Tools > Pokemon NXT > Import and Set Up to repair the world.");
 return FString();
}

void ANXTPlayerPawn::AdjustLocalZoom(int32 Steps)
{
 if(!IsLocallyControlled()||!Camera||Steps==0)return;
 const auto* S=GetDefault<UNXTSettings>();const float Min=FMath::Clamp(S->CameraMinWidth,500.f,8000.f),Max=FMath::Clamp(S->CameraMaxWidth,Min,8000.f);
 Camera->OrthoWidth=FMath::Clamp(Camera->OrthoWidth-FMath::Clamp(Steps,-1,1)*FMath::Clamp(S->CameraZoomStep,50.f,2000.f),Min,Max);
}
float ANXTPlayerPawn::GetCameraWidth()const{return Camera?Camera->OrthoWidth:2400.f;}
void ANXTPlayerPawn::SetGridPosition(const FString& Map,FIntPoint Position)
{
 if(HasAuthority())
 {
  const int32 Distance=FMath::Abs(Position.X-Tile.X)+FMath::Abs(Position.Y-Tile.Y);
  if(Map==MapId&&Distance>0&&Distance<=2)FollowerTile=Tile;
  else if(Map!=MapId||Distance>2){FollowerTile=Position;bAnchorFollower=true;}
 }
 MapId=Map;Tile=Position;OnRep_Position();ForceNetUpdate();
}
void ANXTPlayerPawn::SetAppearance(const FNXTProfile& Profile)
{
 if(!HasAuthority())return;const FString Lead=Profile.Party.IsEmpty()?FString():Profile.Party[0].Species;
 bAnchorFollower|=FollowerSpecies!=Lead||bSurf!=Profile.bSurf;
 Appearance=Profile.Appearance==TEXT("leaf")?TEXT("leaf"):TEXT("red");bSurf=Profile.bSurf;bBicycle=Profile.bBicycle&&!bSurf;
 FollowerSpecies=Lead;FollowerVariety=Profile.Party.IsEmpty()?TEXT("normal"):Profile.Party[0].Variety;SurfSpecies.Empty();SurfVariety=TEXT("normal");
 if(bSurf)for(const auto& C:Profile.Party)if(C.Id==Profile.SurfPartner){SurfSpecies=C.Species;SurfVariety=C.Variety;break;}
 auto* Field=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>();
 if(!bSurf&&(bAnchorFollower||!Field->CanMove(Profile,Profile.Tile,FollowerTile,true)))
 {
  FollowerTile=Profile.Tile;for(const FIntPoint Delta:TArray<FIntPoint>{FIntPoint(-1,0),FIntPoint(1,0),FIntPoint(0,1),FIntPoint(0,-1)})if(Field->CanMove(Profile,Profile.Tile,Profile.Tile+Delta,true)){FollowerTile=Profile.Tile+Delta;break;}
 }
 bAnchorFollower=false;OnRep_Appearance();OnRep_Position();ForceNetUpdate();
}
void ANXTPlayerPawn::OnRep_Appearance()
{
 if(!bReady)return;const FString Key=Appearance+TEXT("|")+FollowerSpecies+TEXT("|")+FollowerVariety+TEXT("|")+SurfSpecies+TEXT("|")+SurfVariety+FString::FromInt(bSurf?1:0)+FString::FromInt(bBicycle?1:0);
 if(Key==LastVisualKey)return;LastVisualKey=Key;
 auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();const auto Root=Data?Data->Root:nullptr;
 const int32 Graphic=(Appearance==TEXT("leaf")?7:0)+(bBicycle?1:0);auto Spec=Object(Object(Object(Root,TEXT("objects")),TEXT("kanto")),FString::FromInt(Graphic));
 SpriteWidth=Number(Spec,TEXT("width"),16);SpriteHeight=Number(Spec,TEXT("height"),32);SpriteFrames=FMath::Max(1,Number(Spec,TEXT("frames"),18));VisibleTop=Number(Spec,TEXT("visibleTop"),12);
 auto* TrainerTexture=LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(String(Spec,TEXT("image"),TEXT("objects/kanto/0.png"))));
 bTrainerTextureReady=TrainerTexture&&SpriteMaterial;
 if(bTrainerTextureReady)SpriteMaterial->SetTextureParameterValue(TEXT("Texture"),TrainerTexture);Sprite->SetVisibility(bTrainerTextureReady);
 auto Lead=Object(Object(Root,TEXT("species")),FollowerSpecies);const FString Icon=String(Lead,TEXT("icon"));FollowerTexture=Icon.IsEmpty()?nullptr:LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(Icon));
 if(FollowerMaterial&&FollowerTexture)FollowerMaterial->SetTextureParameterValue(TEXT("Texture"),FollowerTexture);
 auto Mount=Object(Object(Root,TEXT("species")),SurfSpecies);const FString MountPath=Front(Mount,SurfVariety);auto* MountTexture=MountPath.IsEmpty()?nullptr:LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(MountPath));
 if(MountMaterial&&MountTexture)MountMaterial->SetTextureParameterValue(TEXT("Texture"),MountTexture);MountSprite->SetVisibility(bSurf&&MountTexture&&MountMaterial);
 if(StarMaterial)StarMaterial->SetVectorParameterValue(TEXT("Tint"),VarietyColor(Root,bSurf?SurfVariety:FollowerVariety));
 UpdateFrames(GetWorld()->GetTimeSeconds());UpdateAudio();
}
void ANXTPlayerPawn::OnRep_Position()
{
 auto* Data=GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;if(!Data||!Data->Map(MapId))return;
 const FVector Target=Data->TileToWorld(MapId,Tile);const FVector Follow=Data->TileToWorld(MapId,FollowerTile);const float T=Data->GetTileSize();
 if(RenderMap!=MapId)NextPresentationRefresh=0;
 const bool ScaleChanged=RenderTileSize!=T;
 const bool Changed=RenderMap!=MapId||RenderTile!=Tile||ScaleChanged,FollowChanged=RenderMap!=MapId||RenderFollower!=FollowerTile;
 if(Changed||FollowChanged)
 {
  const bool Smooth=bReady&&!ScaleChanged&&!GetDefault<UNXTSettings>()->bReducedMotion&&RenderMap==MapId&&RenderTile.X>=0&&FVector::Dist2D(GetActorLocation(),Target)<=T*2.1f;
  const FVector OldVisual=VisualRoot->GetComponentLocation(),OldFollower=FollowerRoot->GetComponentLocation();SetActorLocation(Target);
  VisualStart=Smooth?OldVisual-Target:FVector::ZeroVector;FollowerStart=Smooth?OldFollower-Target:Follow-Target;FollowerTarget=Follow-Target;
  MoveTime=GetWorld()->GetTimeSeconds();MoveDuration=FMath::Min(.14f,FMath::Max(.065f,Data->GetStepSeconds()*(bBicycle?.5f:1.f)));
  VisualRoot->SetRelativeLocation(VisualStart);FollowerRoot->SetRelativeLocation(FollowerStart);bWasMoving=Changed&&Smooth;
  RenderMap=MapId;RenderTile=Tile;RenderFollower=FollowerTile;RenderTileSize=T;
 }
 else SetActorLocation(Target);
 if(bReady){UpdateFrames(GetWorld()->GetTimeSeconds());UpdateAudio();}
}
void ANXTPlayerPawn::OnRep_Name(){TrainerCaption=TrainerName.Left(32);}
void ANXTPlayerPawn::UpdateFrames(double Time)
{
 if(!bReady)return;const auto* Settings=GetDefault<UNXTSettings>();const auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();const float T=Data?Data->GetTileSize():100.f,P=T/16.f;const bool Mirror=Facing==3;
 const bool Moving=bWasMoving&&!Settings->bReducedMotion&&Time-MoveTime<FMath::Max(.175f,MoveDuration);int32 Frame=Facing==1?1:Facing==2||Facing==3?2:0;
 if(Moving&&!bSurf)Frame=(Facing==1?5:Facing==2||Facing==3?7:3)+(static_cast<int32>(Time/.12)%2);Frame=FMath::Min(Frame,SpriteFrames-1);
 const float CropTop=bSurf?VisibleTop:0,CropHeight=bSurf?FMath::Max(1,SpriteHeight-VisibleTop-5):SpriteHeight;
 const float Bob=bSurf&&!Settings->bReducedMotion?FMath::Sin(Time/.42+GetUniqueID()%31)*P*.7f:0;
 const float Depth=4.f+Tile.Y*.05f-GetActorLocation().Z;
 Sprite->SetRelativeScale3D(FVector(SpriteWidth*P/100.f,CropHeight*P/100.f,1));
 Sprite->SetRelativeLocation(FVector(0,bSurf?T*.5f-35*P+CropHeight*P*.5f+Bob:T*.5f-SpriteHeight*P*.5f,Depth+.02f));
 if(SpriteMaterial){SpriteMaterial->SetVectorParameterValue(TEXT("UVScale"),FLinearColor((Mirror?-1.f:1.f)/SpriteFrames,CropHeight/SpriteHeight,0,0));SpriteMaterial->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor(static_cast<float>(Frame+(Mirror?1:0))/SpriteFrames,CropTop/SpriteHeight,0,0));}
 MountSprite->SetRelativeScale3D(FVector(40*P/100.f,40*P/100.f,1));MountSprite->SetRelativeLocation(FVector(0,T*.5f-12*P+Bob,Depth+.01f));
 if(MountMaterial){MountMaterial->SetVectorParameterValue(TEXT("UVScale"),FLinearColor(Mirror?-1:1,1,0,0));MountMaterial->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor(Mirror?1:0,0,0,0));}
 const bool ShowFollower=Settings->bShowFollowers&&!bSurf&&FollowerTexture&&FollowerMaterial;FollowerSprite->SetVisibility(ShowFollower);
 const float FollowDepth=4.f+FollowerTile.Y*.05f-GetActorLocation().Z;
 FollowerSprite->SetRelativeScale3D(FVector(25.6f*P/100.f,25.6f*P/100.f,1));FollowerSprite->SetRelativeLocation(FVector(0,T*.5f-10.8f*P,FollowDepth));
 if(FollowerMaterial&&FollowerTexture){const int32 FrameX=Settings->bReducedMotion?0:static_cast<int32>(Time/.26)%2;const float Width=FMath::Max(32,FollowerTexture->GetSizeX()),Height=FMath::Max(32,FollowerTexture->GetSizeY());FollowerMaterial->SetVectorParameterValue(TEXT("UVScale"),FLinearColor(32.f/Width,32.f/Height,0,0));FollowerMaterial->SetVectorParameterValue(TEXT("UVOffset"),FLinearColor(FMath::Min(FrameX*32.f,Width-32)/Width,0,0,0));}
 const FString Kind=bSurf?SurfVariety:FollowerVariety;const bool ShowStars=Settings->bShowVarietyEffects&&Kind!=TEXT("normal")&&(bSurf||ShowFollower);const FVector Anchor=bSurf?VisualRoot->GetRelativeLocation():FollowerRoot->GetRelativeLocation();
 for(int32 I=0;I<Stars.Num();++I)
 {
  const bool Visible=ShowStars&&(!Settings->bReducedMotion||I<2);Stars[I]->SetVisibility(Visible);if(!Visible)continue;
  const float Phase=Settings->bReducedMotion?.25f+I*.5f:FMath::Fmod(Time/1.8+I*.25+GetUniqueID()%997/997.f,1.0),Angle=I*PI*.5f;
  const float Radius=(.7f+(.22f+.78f*FMath::Square(FMath::Sin(PI*Phase)))*.8f)*P;
  Stars[I]->SetRelativeLocation(Anchor+FVector(FMath::Cos(Angle)*9*P,T*.5f-(10+FMath::Sin(Angle)*6+(Settings->bReducedMotion?0:Phase*5))*P,(bSurf?Depth:FollowDepth)+.03f));Stars[I]->SetRelativeScale3D(FVector(Radius*3/100.f,Radius*3/100.f,1));
 }
 for(int32 I=0;I<Wake.Num();++I){Wake[I]->SetVisibility(bSurf);const float Phase=Settings->bReducedMotion?.35f+I*.35f:FMath::Fmod(Time/1.35+I*.5,1.);Wake[I]->SetRelativeLocation(FVector(0,T*.5f+2*P,Depth-.02f-I*.005f));Wake[I]->SetRelativeScale3D(FVector((18+Phase*14)*P/100.f,(5+Phase*4)*P/100.f,1));}
}
void ANXTPlayerPawn::Tick(float DeltaSeconds)
{
 Super::Tick(DeltaSeconds);RefreshLocalPresentation();
 // A missed import must not leave remote trainer meshes invisible permanently.
 if(!IsLocallyControlled()&&GetWorld()->GetTimeSeconds()>=NextPresentationRefresh)
 {
  NextPresentationRefresh=GetWorld()->GetTimeSeconds()+1.;
  if(!bReady)TryInitializeVisuals();
  if(bReady&&!bTrainerTextureReady){LastVisualKey.Empty();OnRep_Appearance();}
 }
 if(!bReady)return;
 if(const auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();Data&&RenderTileSize!=Data->GetTileSize())OnRep_Position();
 UpdateMapVisibility();if(!bVisibleOnLocalMap)return;const double Now=GetWorld()->GetTimeSeconds();const float Alpha=GetDefault<UNXTSettings>()->bReducedMotion?1.f:FMath::Clamp(static_cast<float>((Now-MoveTime)/FMath::Max(.01f,MoveDuration)),0.f,1.f);
 VisualRoot->SetRelativeLocation(FMath::Lerp(VisualStart,FVector::ZeroVector,Alpha));FollowerRoot->SetRelativeLocation(FMath::Lerp(FollowerStart,FollowerTarget,Alpha));UpdateFrames(Now);
 // Possession can occur after BeginPlay/position replication on both listen
 // hosts and clients, so the local music route is evaluated after possession.
 UpdateAudio();
}
void ANXTPlayerPawn::UpdateAudio()
{
 if(IsLocallyControlled()&&(LastAudioMap!=MapId||bLastAudioSurf!=bSurf))
 {LastAudioMap=MapId;bLastAudioSurf=bSurf;GetGameInstance()->GetSubsystem<UNXTAudioSubsystem>()->SetSurf(bSurf,MapId);}
}
bool ANXTPlayerPawn::IsNetRelevantFor(const AActor* RealViewer,const AActor* ViewTarget,const FVector& SrcLocation)const
{
 if((RealViewer&&(RealViewer==GetController()||IsOwnedBy(RealViewer)))||ViewTarget==this)return true;
 const ANXTPlayerPawn* Viewer=Cast<ANXTPlayerPawn>(ViewTarget);
 if(!Viewer)if(const auto* PC=Cast<APlayerController>(RealViewer))Viewer=Cast<ANXTPlayerPawn>(PC->GetPawn());
 return Viewer&&Viewer->MapId==MapId&&Super::IsNetRelevantFor(RealViewer,ViewTarget,SrcLocation);
}
void ANXTPlayerPawn::UpdateMapVisibility()
{
 bool Visible=false;
 for(FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
  if(const auto* PC=It->Get();PC&&PC->IsLocalController())if(const auto* Viewer=Cast<ANXTPlayerPawn>(PC->GetPawn());Viewer&&Viewer->MapId==MapId){Visible=true;break;}
 if(Visible==bVisibleOnLocalMap)return;bVisibleOnLocalMap=Visible;
 // Component visibility is local presentation. Hiding the Actor itself on a
 // listen host would also change server-side network-relevancy decisions.
 Sprite->SetHiddenInGame(!Visible);FollowerSprite->SetHiddenInGame(!Visible);MountSprite->SetHiddenInGame(!Visible);
 for(auto C:Stars)C->SetHiddenInGame(!Visible);for(auto C:Wake)C->SetHiddenInGame(!Visible);
}
void ANXTPlayerPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps)const
{
 Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ANXTPlayerPawn,MapId);DOREPLIFETIME(ANXTPlayerPawn,Tile);DOREPLIFETIME(ANXTPlayerPawn,Facing);DOREPLIFETIME(ANXTPlayerPawn,bSurf);DOREPLIFETIME(ANXTPlayerPawn,bBicycle);DOREPLIFETIME(ANXTPlayerPawn,Appearance);DOREPLIFETIME(ANXTPlayerPawn,FollowerSpecies);DOREPLIFETIME(ANXTPlayerPawn,FollowerVariety);DOREPLIFETIME(ANXTPlayerPawn,SurfSpecies);DOREPLIFETIME(ANXTPlayerPawn,SurfVariety);DOREPLIFETIME(ANXTPlayerPawn,FollowerTile);DOREPLIFETIME(ANXTPlayerPawn,TrainerName);
}

bool ANXTPlayerPawn::GetNameplateAnchors(FVector& Head,FVector& Feet) const
{
 if(!bReady||!bVisibleOnLocalMap||!bTrainerTextureReady||RenderTileSize<=0||RenderMap!=MapId||IsHidden()||!Sprite->IsVisible())return false;
 Feet=VisualRoot->GetComponentLocation()+FVector(0,RenderTileSize*.5,0);
 // Leave space for the surf bob without moving the text up and down.
 Head=Feet-FVector(0,(bSurf?36:SpriteHeight-VisibleTop)*RenderTileSize/16.,0);
 return true;
}
