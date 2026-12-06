#include "NXTWorldData.h"
#include "NXTSettings.h"
#include "NXTWorldRules.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

TSharedPtr<FJsonObject> UNXTWorldData::LoadData(const FString& FileName)
{
 // Caller supplies a compiled-in filename, never a network path.
 if (FileName.Contains(TEXT("..")) || FileName.Contains(TEXT("/")) || FileName.Contains(TEXT("\\"))) return nullptr;
 const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PokemonNXT"));
 if (!Plugin.IsValid()) return nullptr;
 FString Text;
 if (!FFileHelper::LoadFileToString(Text, *(Plugin->GetContentDir()/TEXT("Data")/FileName))) return nullptr;
 TSharedPtr<FJsonObject> Result;
 if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Result)) return nullptr;
 return Result;
}
void UNXTWorldData::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);ResetHostSettings();
 Root = LoadData(TEXT("world.json"));
 Manifest = LoadData(TEXT("import_manifest.json"));
 const TSharedPtr<FJsonObject>* Maps = nullptr;
 if (!Root.IsValid() || !Root->TryGetObjectField(TEXT("maps"), Maps))
 {
  UE_LOG(LogTemp, Error, TEXT("Pokemon NXT: Content/Data/world.json missing or invalid. Run Import and Setup before packaging."));
  return;
 }
 for(const auto& Entry:(*Maps)->Values)MapIds.Add(FString(*Entry.Key));
 MapIds.Sort();
 for (int32 Index=0; Index<MapIds.Num(); ++Index) MapIndex.Add(MapIds[Index], Index);
}
float UNXTWorldData::GetTileSize()const
{
 return GetWorld()&&GetWorld()->GetNetMode()==NM_Client?HostTileSize:FMath::Clamp(GetDefault<UNXTSettings>()->TileSize,16.f,200.f);
}
float UNXTWorldData::GetStepSeconds()const
{
 return GetWorld()&&GetWorld()->GetNetMode()==NM_Client?HostStepSeconds:FMath::Clamp(GetDefault<UNXTSettings>()->StepSeconds,.08f,1.f);
}
void UNXTWorldData::ApplyHostTileSize(float TileSize)
{
 if(FMath::IsFinite(TileSize)&&GetWorld()&&GetWorld()->GetNetMode()==NM_Client)HostTileSize=FMath::Clamp(TileSize,16.f,200.f);
}
void UNXTWorldData::ApplyHostStepSeconds(float StepSeconds)
{
 if(FMath::IsFinite(StepSeconds)&&GetWorld()&&GetWorld()->GetNetMode()==NM_Client)HostStepSeconds=FMath::Clamp(StepSeconds,.08f,1.f);
}
void UNXTWorldData::ResetHostSettings()
{
 HostTileSize=FMath::Clamp(GetDefault<UNXTSettings>()->TileSize,16.f,200.f);HostStepSeconds=FMath::Clamp(GetDefault<UNXTSettings>()->StepSeconds,.08f,1.f);
}
void UNXTWorldData::Deinitialize()
{
 Root.Reset(); Manifest.Reset();SpriteBounds.Reset();bCheckedBounds=false; MapIds.Empty(); MapIndex.Empty();SpriteMaterial=nullptr;bReportedMissingSpriteMaterial=false;
 Super::Deinitialize();
}
const TSharedPtr<FJsonObject>& UNXTWorldData::GetSpriteBounds()
{
 // Shared by the party, Pokédex and stage. No UI data load on dedicated servers.
 if(!bCheckedBounds){bCheckedBounds=true;SpriteBounds=LoadData(TEXT("battle_sprite_bounds.json"));}
 return SpriteBounds;
}
UMaterialInterface* UNXTWorldData::LoadSpriteMaterial()
{
 if(!SpriteMaterial)
 {
  auto* Candidate=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/PokemonNXT/Materials/M_NXTSprite.M_NXTSprite"),nullptr,LOAD_NoWarn);
  if(Candidate&&Candidate->GetShadingModels().HasOnlyShadingModel(MSM_Unlit)&&Candidate->GetBlendMode()==BLEND_Masked)
   SpriteMaterial=Candidate;
 }
 if(!SpriteMaterial&&!bReportedMissingSpriteMaterial)
 {
  bReportedMissingSpriteMaterial=true;
  UE_LOG(LogTemp,Error,TEXT("Pokemon NXT world rendering: M_NXTSprite is missing or is not a masked unlit material. Run Tools > Pokemon NXT > Import and Set Up to repair imported materials, then restart the game."));
 }
 if(SpriteMaterial)bReportedMissingSpriteMaterial=false;
 return SpriteMaterial;
}
const TSharedPtr<FJsonObject> UNXTWorldData::Map(const FString& MapId) const
{
 const TSharedPtr<FJsonObject>* Maps = nullptr;
 const TSharedPtr<FJsonObject>* Value = nullptr;
 if (!Root.IsValid() || !Root->TryGetObjectField(TEXT("maps"), Maps) || !(*Maps)->TryGetObjectField(MapId,Value)) return nullptr;
 return *Value;
}
bool UNXTWorldData::IsWaterBehavior(int32 B)
{
 // Same water behavior set as Server/nxt/encounters.py in the supplied baseline.
 return NXTWorldRules::IsWater(B);
}
bool UNXTWorldData::IsWalkable(const FString& MapId, FIntPoint Tile, bool bSurf) const
{
 const TSharedPtr<FJsonObject> M=Map(MapId);
 if (!M.IsValid()) return false;
 const int32 W=M->GetIntegerField(TEXT("width")), H=M->GetIntegerField(TEXT("height"));
 if(Tile.X<0 || Tile.Y<0 || Tile.X>=W || Tile.Y>=H) return false;
 const int32 Index=Tile.Y*W+Tile.X;
 const TArray<TSharedPtr<FJsonValue>>* Collision=nullptr;
 const TArray<TSharedPtr<FJsonValue>>* Behaviors=nullptr;
 if(!M->TryGetArrayField(TEXT("collision"),Collision) || !Collision->IsValidIndex(Index)) return false;
 if((*Collision)[Index]->AsNumber()!=0) return false;
 int32 Behavior=0;
 if(M->TryGetArrayField(TEXT("behavior"),Behaviors) && Behaviors->IsValidIndex(Index)) Behavior=static_cast<int32>((*Behaviors)[Index]->AsNumber());
 if(!bSurf && IsWaterBehavior(Behavior)) return false;
 if(bSurf && (Behavior==19 || (Behavior>=56 && Behavior<=59))) return false;
 // Environmental actors may stand on an otherwise walkable tile.
 // Personal clearance overrides are intentionally evaluated by gameplay code.
 const TArray<TSharedPtr<FJsonValue>>* Objects=nullptr;
 if(M->TryGetArrayField(TEXT("objects"),Objects))
  for(const auto& V:*Objects)
  {
   const auto O=V->AsObject();
   if(!O.IsValid() || O->GetIntegerField(TEXT("x"))!=Tile.X || O->GetIntegerField(TEXT("y"))!=Tile.Y) continue;
   const int32 G=O->GetIntegerField(TEXT("graphics"));
   if(G==95 || G==96 || G==97 || O->HasField(TEXT("storyEvent"))) return false;
  }
 return true;
}
FVector UNXTWorldData::TileToWorld(const FString& MapId,FIntPoint Tile) const
{
 const int32* I=MapIndex.Find(MapId);
 if(!I) return FVector::ZeroVector;
 const float Size=GetTileSize();
 return FVector(((*I%32)*256+Tile.X+0.5)*Size,((*I/32)*256+Tile.Y+0.5)*Size,5.f);
}
FIntPoint UNXTWorldData::SpawnTile(const FString& MapId) const
{
 const auto M=Map(MapId); if(!M.IsValid()) return FIntPoint::ZeroValue;
 const TArray<TSharedPtr<FJsonValue>>* Spawn=nullptr;
 FIntPoint P(0,0);
 if(M->TryGetArrayField(TEXT("spawn"),Spawn) && Spawn->Num()>=2) P=FIntPoint(static_cast<int32>((*Spawn)[0]->AsNumber()),static_cast<int32>((*Spawn)[1]->AsNumber()));
 if(IsWalkable(MapId,P)) return P;
 const int32 W=M->GetIntegerField(TEXT("width")), H=M->GetIntegerField(TEXT("height"));
 int32 Best=MAX_int32; FIntPoint Result=P;
 for(int32 Y=0;Y<H;++Y) for(int32 X=0;X<W;++X)
  if(IsWalkable(MapId,FIntPoint(X,Y)))
  {
   const int32 Distance=FMath::Abs(X-P.X)+FMath::Abs(Y-P.Y);
   if(Distance<Best){Best=Distance;Result=FIntPoint(X,Y);}
  }
 return Result;
}
static FString NXTSafeName(FString Part)
{
 for(TCHAR& C:Part) if(!FChar::IsAlnum(C) && C!=TEXT('_')) C=TEXT('_');
 return Part;
}
FString UNXTWorldData::AssetPackage(const FString& RelativeFile)
{
 FString P=RelativeFile; P.ReplaceInline(TEXT("\\"),TEXT("/"));
 TArray<FString> Parts; P.ParseIntoArray(Parts,TEXT("/"),true);
 if(Parts.Num()==0 || Parts.Contains(TEXT(".."))) return FString();
 for(int32 I=0;I<Parts.Num()-1;++I) Parts[I]=NXTSafeName(Parts[I]);
 Parts.Last()=TEXT("A_")+NXTSafeName(FPaths::GetBaseFilename(Parts.Last()));
 return TEXT("/Game/PokemonNXT/Imported/")+FString::Join(Parts,TEXT("/"));
}
FString UNXTWorldData::AssetPath(const FString& RelativeFile)
{
 const FString P=AssetPackage(RelativeFile);
 return P.IsEmpty()?FString():P+TEXT(".")+FPaths::GetCleanFilename(P);
}
