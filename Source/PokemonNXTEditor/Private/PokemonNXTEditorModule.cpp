#include "Modules/ModuleManager.h"
#include "NXTSetupCommandlet.h"
#include "NXTColorTexture.h"
#include "AssetCompilingManager.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "Misc/Parse.h"
#include "Misc/EngineVersion.h"
#include "Serialization/JsonWriter.h"
#include "ToolMenus.h"
#include "NXTWorldData.h"
#include "NXTMapActor.h"
#include "NXTSettings.h"
#include "NXTGameMode.h"
#include "AssetToolsModule.h"
#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/Material.h"
#include "MaterialShared.h"
#include "ShaderCompiler.h"
#include "RHI.h"
#include "RHIStrings.h"
#include "MaterialEditingLibrary.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Factories/MaterialFactoryNew.h"
#include "Engine/Texture2D.h"
#include "Sound/SoundBase.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerStart.h"
#include "FileHelpers.h"
#include "Misc/MessageDialog.h"
#include "Misc/ScopedSlowTask.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/DateTime.h"
#include "HAL/FileManager.h"
#include "Settings/ProjectPackagingSettings.h"
#include "GameMapsSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Editor.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/StrongObjectPtr.h"

#define LOCTEXT_NAMESPACE "PokemonNXTEditor"
namespace NXTImport
{
static const TCHAR* MaterialPath=TEXT("/Game/PokemonNXT/Materials/M_NXTSprite.M_NXTSprite");
static const TCHAR* EffectMaterialPath=TEXT("/Game/PokemonNXT/Materials/M_NXTEffect.M_NXTEffect");
static FString RepairBackupDirectory;
static TSet<FString> BackedUpPackages;
static bool Fail(const FString& Error)
{
 UE_LOG(LogTemp,Error,TEXT("Pokemon NXT setup: %s"),*Error);
 if(!IsRunningCommandlet()&&!FApp::IsUnattended())FMessageDialog::Open(EAppMsgType::Ok,FText::FromString(Error)); return false;
}
// Only packages repaired by setup are backed up; account saves are never touched.
static bool BackupGeneratedPackage(const FString& PackageName,const FString& Extension)
{
 if(BackedUpPackages.Contains(PackageName))return true;
 FString Filename;
 if(!FPackageName::TryConvertLongPackageNameToFilename(PackageName,Filename,Extension))return Fail(TEXT("Cannot resolve generated package: ")+PackageName);
 if(!IFileManager::Get().FileExists(*Filename))return true;
 const FString Destination=RepairBackupDirectory/PackageName.Mid(1)+Extension;
 if(!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination),true))return Fail(TEXT("Cannot create the world repair backup directory."));
 for(const FString& Suffix:TArray<FString>{Extension,TEXT(".uexp"),TEXT(".ubulk"),TEXT(".uptnl"),TEXT(".m.ubulk"),TEXT(".upayload")})
 {
  const FString SourceFile=FPaths::ChangeExtension(Filename,Suffix.Mid(1));
  const FString BackupFile=FPaths::ChangeExtension(Destination,Suffix.Mid(1));
  if(IFileManager::Get().FileExists(*SourceFile)&&IFileManager::Get().Copy(*BackupFile,*SourceFile,false,true)!=COPY_OK)
   return Fail(TEXT("Cannot back up generated package before repair: ")+SourceFile);
 }
 BackedUpPackages.Add(PackageName);return true;
}
static bool IsSpriteMaterialReady(UMaterial* Material,bool bEffect)
{
 return Material&&Material->GetEditorOnlyData()&&Material->BlendMode==(bEffect?BLEND_Translucent:BLEND_Masked)&&Material->TwoSided&&
  Material->MaterialDomain==MD_Surface&&!Material->bUseMaterialAttributes&&
  Material->GetShadingModels().HasOnlyShadingModel(MSM_Unlit)&&
  Material->GetEditorOnlyData()->EmissiveColor.Expression&&
  (bEffect?Material->GetEditorOnlyData()->Opacity.Expression!=nullptr:Material->GetEditorOnlyData()->OpacityMask.Expression!=nullptr);
}
static bool HasCompiledSpriteShader(UMaterial* Material)
{
 const FMaterialResource* Resource=Material?Material->GetMaterialResource(GMaxRHIShaderPlatform):nullptr;
 if(!Resource||!Resource->GetCompileErrors().IsEmpty())
 {
  if(Resource)for(const FString& Error:Resource->GetCompileErrors())UE_LOG(LogTemp,Error,TEXT("Pokemon NXT sprite shader: %s"),*Error);
  return false;
 }
 return Resource->GetGameThreadShaderMap()!=nullptr;
}
static UMaterial* MakeSpriteMaterial(bool bEffect=false)
{
 const TCHAR* ObjectPath=bEffect?EffectMaterialPath:MaterialPath;
 UMaterial* M=LoadObject<UMaterial>(nullptr,ObjectPath);
 if(M)
 {
  // These two plugin-generated graphs are shared by map and trainer sprites.
  // Keep a restorable copy before replacing an old, incomplete or stale graph.
  if(!BackupGeneratedPackage(M->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension()))return nullptr;
  M->Modify();UMaterialEditingLibrary::DeleteAllMaterialExpressions(M);
 }
 else
 {
  UMaterialFactoryNew* Factory=NewObject<UMaterialFactoryNew>();
  M=Cast<UMaterial>(FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get().CreateAsset(bEffect?TEXT("M_NXTEffect"):TEXT("M_NXTSprite"),TEXT("/Game/PokemonNXT/Materials"),UMaterial::StaticClass(),Factory));
 }
 if(!M) return nullptr;
 M->MaterialDomain=MD_Surface;M->bUseMaterialAttributes=false;M->SetShadingModel(MSM_Unlit); M->BlendMode=bEffect?BLEND_Translucent:BLEND_Masked; M->TwoSided=true; M->OpacityMaskClipValue=.1f;
 auto* Tex=Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionTextureSampleParameter2D::StaticClass()));
 if(!Tex)return nullptr;
 Tex->ParameterName=TEXT("Texture");Tex->SamplerType=SAMPLERTYPE_Color;
 Tex->Texture=nullptr; // Do not accept the expression factory's default texture as a valid import.
 // Compile against a real imported sRGB map texture. Engine white helper textures
 // can use a different sampler type from the color textures supplied at runtime.
 const auto ImportManifest=UNXTWorldData::LoadData(TEXT("import_manifest.json"));
 if(ImportManifest)for(const auto& Row:ImportManifest->GetArrayField(TEXT("maps")))
 {
  UTexture2D* Texture=LoadObject<UTexture2D>(nullptr,*UNXTWorldData::AssetPath(Row->AsObject()->GetStringField(TEXT("ground"))));
  if(Texture&&NXTColorTexture::Matches(*Texture)){Tex->Texture=Texture;break;}
 }
 if(!Tex->Texture){Fail(TEXT("No imported color map texture is available for the sprite material. Import the bundled source assets first."));return nullptr;}
 auto* UV=UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionTextureCoordinate::StaticClass());
 auto* Scale=Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionVectorParameter::StaticClass()));
 if(!Scale)return nullptr;
 Scale->ParameterName=TEXT("UVScale"); Scale->DefaultValue=FLinearColor(1,1,0,0);
 auto* Offset=Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionVectorParameter::StaticClass()));
 if(!Offset)return nullptr;
 Offset->ParameterName=TEXT("UVOffset"); Offset->DefaultValue=FLinearColor(0,0,0,0);
 auto* ScaleRG=Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionComponentMask::StaticClass()));
 if(!ScaleRG)return nullptr;
 ScaleRG->R=true;ScaleRG->G=true;ScaleRG->B=false;ScaleRG->A=false;
 auto* OffsetRG=Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionComponentMask::StaticClass()));
 if(!OffsetRG)return nullptr;
 OffsetRG->R=true;OffsetRG->G=true;OffsetRG->B=false;OffsetRG->A=false;
 auto* Mul=Cast<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionMultiply::StaticClass()));
 auto* Add=Cast<UMaterialExpressionAdd>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionAdd::StaticClass()));
 auto* Tint=Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionVectorParameter::StaticClass()));
 if(!Tint)return nullptr;
 Tint->ParameterName=TEXT("Tint");Tint->DefaultValue=FLinearColor::White;
 auto* TintMul=Cast<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionMultiply::StaticClass()));
 auto* EditorData=M->GetEditorOnlyData();
 if(!UV||!Mul||!Add||!TintMul||!EditorData||!Tex->Texture||!Tex->GetOutput(4)||!Tint->GetOutput(4))return nullptr;
 // Connect actual expression inputs rather than localized/display pin names.
 // A failed named connection previously went unchecked and could save a black graph.
 ScaleRG->Input.Connect(0,Scale);OffsetRG->Input.Connect(0,Offset);
 Mul->A.Connect(0,UV);Mul->B.Connect(0,ScaleRG);
 Add->A.Connect(0,Mul);Add->B.Connect(0,OffsetRG);
 Tex->Coordinates.Connect(0,Add);
 TintMul->A.Connect(0,Tex);TintMul->B.Connect(0,Tint);
 EditorData->EmissiveColor.Connect(0,TintMul);
 if(bEffect)
 {
  auto* Opacity=Cast<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(M,UMaterialExpressionMultiply::StaticClass()));
  if(!Opacity)return nullptr;
  Opacity->A.Connect(4,Tex);Opacity->B.Connect(4,Tint);EditorData->Opacity.Connect(0,Opacity);
 }
 else EditorData->OpacityMask.Connect(4,Tex);
 const TArray<FString> CompileErrors=UMaterialEditingLibrary::RecompileMaterial(M);
 if(!CompileErrors.IsEmpty())
 {
  for(const FString& Error:CompileErrors)UE_LOG(LogTemp,Error,TEXT("Pokemon NXT sprite material compile failed: %s"),*Error);
  Fail(TEXT("Generated sprite material did not compile. The previous asset is in the repair backup."));return nullptr;
 }
 M->MarkPackageDirty();
 FAssetCompilingManager::Get().FinishAllCompilation();
 if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
 if(!IsSpriteMaterialReady(M,bEffect)){Fail(TEXT("Generated sprite material graph could not be connected."));return nullptr;}
 if(!HasCompiledSpriteShader(M)){Fail(TEXT("Generated sprite shader failed to compile. See the Output Log; the previous asset is in the repair backup."));return nullptr;}
 TArray<UPackage*> Packages{M->GetOutermost()};
 if(!UEditorLoadingAndSavingUtils::SavePackages(Packages,false)) return nullptr;
 return M;
}
static bool HasImageSource(UTexture2D* Texture)
{
 return Texture&&Texture->Source.IsValid()&&Texture->Source.GetSizeX()>0&&Texture->Source.GetSizeY()>0;
}
static bool IsImportedAssetReady(const FString& Package,const FString& Relative,UTexture2D** NeedsColorRepair=nullptr)
{
 const FString Path=Package+TEXT(".")+FPackageName::GetShortName(Package);
 const FString Extension=FPaths::GetExtension(Relative).ToLower();
 if(Extension==TEXT("png"))
 {
  UTexture2D* Texture=LoadObject<UTexture2D>(nullptr,*Path);
  if(!HasImageSource(Texture))return false;
  if(NXTColorTexture::Matches(*Texture))return true;
  if(NeedsColorRepair)*NeedsColorRepair=Texture;
  return false;
 }
 return (Extension==TEXT("wav")||Extension==TEXT("ogg"))&&LoadObject<USoundBase>(nullptr,*Path)!=nullptr;
}
static int32 RepairedTextures=0;
static int32 CorrectedNormalMaps=0;
static bool ImportAssets(const FString& Base,const TArray<TSharedPtr<FJsonValue>>& Assets)
{
 RepairedTextures=0;
 CorrectedNormalMaps=0;
 FScopedSlowTask Progress(Assets.Num(),LOCTEXT("ImportProgress","Importing Pokémon NXT assets and checking sprite colors and transparency…"));
 if(!IsRunningCommandlet()&&!FApp::IsUnattended())Progress.MakeDialog(true);
 auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
 TArray<UAssetImportTask*> Tasks;
 // Keep existing packages alive through import callbacks and the GC between batches.
 TArray<TStrongObjectPtr<UTexture2D>> Textures;
 auto Flush=[&]() -> bool
 {
  if(Tasks.IsEmpty()&&Textures.IsEmpty())return true;
  if(!Tasks.IsEmpty())Tools.ImportAssetTasks(Tasks);
  // Let the importer finish classification and any outstanding texture builds
  // before changing compression. This also covers pre-existing loaded assets.
  FAssetCompilingManager::Get().FinishAllCompilation();
  TArray<UPackage*> Save;
  bool bOK=true;
  for(UAssetImportTask* Task:Tasks)
  {
   const bool bImage=Task->Filename.EndsWith(TEXT(".png"),ESearchCase::IgnoreCase);
   bool bImported=false;
   for(const FString& Path:Task->ImportedObjectPaths)
   {
    UObject* Imported=LoadObject<UObject>(nullptr,*Path);
    if(!Imported)continue;
    if(bImage)
    {
     UTexture2D* T=Cast<UTexture2D>(Imported);
     if(!HasImageSource(T))continue;
     Textures.Emplace(T);
    }
    else if(!Imported->IsA<USoundBase>())continue;
    bImported=true;
    Save.AddUnique(Imported->GetOutermost());
   }
   if(!bImported){UE_LOG(LogTemp,Error,TEXT("NXT could not import a usable asset for %s"),*Task->Filename);bOK=false;}
  }
  for(const auto& Strong:Textures)
  {
   UTexture2D* T=Strong.Get();
   if(NXTColorTexture::Matches(*T))continue;
   if(T->CompressionSettings==TC_Normalmap)++CorrectedNormalMaps;
   T->Modify();
   T->PreEditChange(nullptr);
   NXTColorTexture::Apply(*T);
   T->PostEditChange();
   T->MarkPackageDirty();
   Save.AddUnique(T->GetOutermost());
  }
  FAssetCompilingManager::Get().FinishAllCompilation();
  for(const auto& Strong:Textures)
  {
   if(NXTColorTexture::Matches(*Strong.Get()))continue;
   UE_LOG(LogTemp,Error,TEXT("Pokemon NXT color texture settings did not persist after compilation: %s"),*Strong->GetPathName());
   bOK=false;
  }
  if(bOK&&!Save.IsEmpty()&&!UEditorLoadingAndSavingUtils::SavePackages(Save,false))bOK=false;
  for(UAssetImportTask* T:Tasks)T->RemoveFromRoot();
  Tasks.Reset();
  Textures.Reset();
  CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
  return bOK;
 };
 int32 CheckedExisting=0;
 for(const auto& V:Assets)
 {
  Progress.EnterProgressFrame();
  if(Progress.ShouldCancel()){Flush();return false;}
  const auto A=V->AsObject();FString Package;
  if(!A.IsValid()||!A->TryGetStringField(TEXT("package"),Package))continue;
  const FString Relative=A->GetStringField(TEXT("source"));
  if(!FPaths::IsRelative(Relative)||Relative.Contains(TEXT(":"))||Relative.Contains(TEXT(".."))||Package!=UNXTWorldData::AssetPackage(Relative))
  {Flush();return Fail(TEXT("Invalid generated asset path in import manifest: ")+Relative);}
  const bool bExisting=FPackageName::DoesPackageExist(Package);
  UTexture2D* Repair=nullptr;
  if(bExisting&&IsImportedAssetReady(Package,Relative,&Repair))
  {
   if(++CheckedExisting%64==0){FAssetCompilingManager::Get().FinishAllCompilation();CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);}
   continue;
  }
  if(bExisting&&!BackupGeneratedPackage(Package,FPackageName::GetAssetPackageExtension())){Flush();return false;}
  if(Repair)
  {
   // Change only the build settings. The original source pixels, references
   // and object identity survive. A rerun skips already-correct packages.
   Textures.Emplace(Repair);
   ++RepairedTextures;
  }
  else
  {
   if(bExisting)UE_LOG(LogTemp,Warning,TEXT("Pokemon NXT repairing an unreadable or invalid imported asset: %s"),*Package);
   const FString Source=Base/Relative;
   if(IFileManager::Get().FileSize(*Source)!=static_cast<int64>(A->GetNumberField(TEXT("bytes"))))
   {Flush();return Fail(TEXT("A source asset is missing or incomplete: ")+Relative+TEXT(". Extract the complete plugin package and try again."));}
   UAssetImportTask* Task=NewObject<UAssetImportTask>();Task->AddToRoot();
   Task->Filename=Source;Task->DestinationPath=FPackageName::GetLongPackagePath(Package);Task->DestinationName=FPackageName::GetShortName(Package);
   Task->bAutomated=true;Task->bReplaceExisting=bExisting;Task->bSave=false;Task->bAsync=false;
   Tasks.Add(Task);
  }
  if(Tasks.Num()+Textures.Num()>=64&&!Flush())return Fail(TEXT("An asset import or color repair failed. See the Output Log. Setup did not change the project startup maps."));
 }
 if(!Flush())return Fail(TEXT("Could not save the final asset batch. See the Output Log."));
 UE_LOG(LogTemp,Display,TEXT("Pokemon NXT repaired %d existing image packages and corrected %d normal map classifications across new and existing images."),RepairedTextures,CorrectedNormalMaps);
 return true;
}
static TSoftObjectPtr<UTexture2D> TextureRef(const FString& Relative)
{
 return TSoftObjectPtr<UTexture2D>(FSoftObjectPath(UNXTWorldData::AssetPath(Relative)));
}
// Generated map references can resolve successfully and still be stale. Compare
// their identities with the checked manifest without pulling every map into RAM.
// Preserve valid, deliberately overridden artwork outside the generated folder.
static bool MapTextureMatches(const TSoftObjectPtr<UTexture2D>& Saved,const FString& Relative)
{
 if(Saved.IsNull())return Relative.IsEmpty();
 const FSoftObjectPath& Path=Saved.ToSoftObjectPath();
 if(Path.GetLongPackageName().StartsWith(TEXT("/Game/PokemonNXT/Imported/")))
  return !Relative.IsEmpty()&&Path==TextureRef(Relative).ToSoftObjectPath()&&FPackageName::DoesPackageExist(Path.GetLongPackageName());
 UTexture2D* Custom=Saved.LoadSynchronous();
 return HasImageSource(Custom)&&Custom->SRGB&&Custom->CompressionSettings!=TC_Normalmap&&!Custom->VirtualTextureStreaming;
}
static bool BuildMaps(UMaterial* Material,const TSharedPtr<FJsonObject>& WorldData,const TSharedPtr<FJsonObject>& Manifest)
{
 const auto* Settings=GetDefault<UNXTSettings>();
 if(!FPackageName::IsValidLongPackageName(Settings->MainMenuMap)||!FPackageName::IsValidLongPackageName(Settings->OpenWorldMap)||Settings->MainMenuMap.Equals(Settings->OpenWorldMap,ESearchCase::IgnoreCase))return Fail(TEXT("Main Menu and Open World must use distinct Unreal package paths."));
 const bool bExistingMenu=FPackageName::DoesPackageExist(Settings->MainMenuMap);
 if(!BackupGeneratedPackage(Settings->MainMenuMap,FPackageName::GetMapPackageExtension()))return false;
 UWorld* Menu=bExistingMenu?UEditorLoadingAndSavingUtils::LoadMap(Settings->MainMenuMap):UEditorLoadingAndSavingUtils::NewBlankMap(!IsRunningCommandlet());
 if(!Menu)return Fail(TEXT("Unable to load the Main Menu level for repair."));
 if(!bExistingMenu||Menu->GetWorldSettings()->DefaultGameMode!=ANXTMenuGameMode::StaticClass())
 {
  Menu->GetWorldSettings()->DefaultGameMode=ANXTMenuGameMode::StaticClass();
  if(!UEditorLoadingAndSavingUtils::SaveMap(Menu,Settings->MainMenuMap))return false;
 }
 const bool bExistingWorld=FPackageName::DoesPackageExist(Settings->OpenWorldMap);
 if(!BackupGeneratedPackage(Settings->OpenWorldMap,FPackageName::GetMapPackageExtension()))return false;
 UWorld* World=bExistingWorld?UEditorLoadingAndSavingUtils::LoadMap(Settings->OpenWorldMap):UEditorLoadingAndSavingUtils::NewBlankMap(!IsRunningCommandlet());
 if(!World)return Fail(TEXT("Unable to load the Open World level for repair."));
 bool bChanged=!bExistingWorld;
 if(World->GetWorldSettings()->DefaultGameMode!=ANXTWorldGameMode::StaticClass()||World->GetWorldSettings()->bEnableWorldBoundsChecks)
 {
  World->GetWorldSettings()->DefaultGameMode=ANXTWorldGameMode::StaticClass();
  World->GetWorldSettings()->bEnableWorldBoundsChecks=false;bChanged=true;
 }
 TSet<FString> RequiredMapIds;for(const auto& Row:Manifest->GetArrayField(TEXT("maps")))RequiredMapIds.Add(Row->AsObject()->GetStringField(TEXT("id")));
 TMap<FString,ANXTMapActor*> ExistingMaps;
 for(TActorIterator<ANXTMapActor> It(World);It;++It)
 {
  if(!RequiredMapIds.Contains(It->MapId))continue;
  if(ExistingMaps.Contains(It->MapId))return Fail(TEXT("Open World contains duplicate Pokemon NXT map IDs: ")+It->MapId+TEXT(". Rename or remove the duplicate before repair; no actors were deleted."));
  ExistingMaps.Add(It->MapId,*It);
 }
 const auto Maps=WorldData->GetObjectField(TEXT("maps"));
 const auto ObjectRegions=WorldData->GetObjectField(TEXT("objects"));
 const float Tile=FMath::Clamp(Settings->TileSize,16.f,200.f);
 const auto Rows=Manifest->GetArrayField(TEXT("maps"));
 for(const auto& V:Rows)
 {
  const auto R=V->AsObject();const FString Id=R->GetStringField(TEXT("id"));const auto M=Maps->GetObjectField(Id);
  ANXTMapActor* A=ExistingMaps.FindRef(Id);const bool bNew=A==nullptr;
  if(bNew)
  {
   A=World->SpawnActor<ANXTMapActor>();if(!A)return Fail(TEXT("Failed to create map actor for ")+Id);
   A->MapId=Id;A->SetActorLabel(Id+TEXT(" - ")+M->GetStringField(TEXT("name")));
   const auto Cell=R->GetArrayField(TEXT("cell"));
   A->SetActorLocation(FVector(Cell[0]->AsNumber()*256*Tile,Cell[1]->AsNumber()*256*Tile,0));bChanged=true;
  }
  const FIntPoint Dimensions(R->GetIntegerField(TEXT("width")),R->GetIntegerField(TEXT("height")));
  if(A->Dimensions!=Dimensions){A->Dimensions=Dimensions;bChanged=true;}
  const FString Ground=R->GetStringField(TEXT("ground"));
  FString Overlay;R->TryGetStringField(TEXT("overlay"),Overlay);
  if(Ground.IsEmpty())return Fail(TEXT("Map ground art is not defined for ")+Id);
  if(!MapTextureMatches(A->GroundTexture,Ground)){A->GroundTexture=TextureRef(Ground);bChanged=true;}
  if(!MapTextureMatches(A->OverlayTexture,Overlay))
  {
   if(Overlay.IsEmpty())A->OverlayTexture.Reset();else A->OverlayTexture=TextureRef(Overlay);
   bChanged=true;
  }
  if(A->SpriteMaterial.Get()!=Material){A->SpriteMaterial=Material;bChanged=true;}
  if(A->SolidRectangles.IsEmpty())
  {
   for(const auto& Rect:R->GetArrayField(TEXT("solidRectangles")))
   {
    const auto& N=Rect->AsArray();
    A->SolidRectangles.Add(FNXTMapCollisionRect(static_cast<int32>(N[0]->AsNumber()),static_cast<int32>(N[1]->AsNumber()),static_cast<int32>(N[2]->AsNumber()),static_cast<int32>(N[3]->AsNumber())));
   }
   bChanged=true;
  }
  if(A->Decorations.IsEmpty())
  {
   const FString Region=Id.StartsWith(TEXT("kanto_"))?TEXT("kanto"):TEXT("johto");
   const auto Specs=ObjectRegions->GetObjectField(Region);
   for(const auto& OV:M->GetArrayField(TEXT("objects")))
   {
    const auto O=OV->AsObject();const int32 G=O->GetIntegerField(TEXT("graphics"));const TSharedPtr<FJsonObject>* Spec=nullptr;
    if(!Specs->TryGetObjectField(FString::FromInt(G),Spec))continue;
    FNXTMapDecoration D;D.ObjectId=O->GetIntegerField(TEXT("id"));D.Texture=TextureRef((*Spec)->GetStringField(TEXT("image")));
    D.Tile=FIntPoint(O->GetIntegerField(TEXT("x")),O->GetIntegerField(TEXT("y")));D.PixelSize=FVector2D((*Spec)->GetIntegerField(TEXT("width")),(*Spec)->GetIntegerField(TEXT("height")));
    D.Frames=FMath::Max(1,(*Spec)->GetIntegerField(TEXT("frames")));A->Decorations.Add(D);
    if(G==95||G==96||G==97||O->HasField(TEXT("storyEvent")))A->SolidRectangles.Add(FNXTMapCollisionRect(D.Tile.X,D.Tile.Y,1,1));
   }
   bChanged=true;
  }
  if(!MapTextureMatches(A->GroundTexture,Ground)||!MapTextureMatches(A->OverlayTexture,Overlay)||A->SpriteMaterial.Get()!=Material)return Fail(TEXT("Map render assets are missing for ")+Id+TEXT(". Restore the complete source assets and run setup again."));
 }
 bool bHasStart=false;for(TActorIterator<APlayerStart> It(World);It;++It){bHasStart=true;break;}
 if(!bHasStart){World->SpawnActor<APlayerStart>(FVector(1050,1050,200),FRotator::ZeroRotator);bChanged=true;}
 if(bChanged&&!UEditorLoadingAndSavingUtils::SaveMap(World,Settings->OpenWorldMap))return false;
 return true;
}
static bool ConfigureProject()
{
 const auto* Settings=GetDefault<UNXTSettings>();
 UGameMapsSettings* Maps=GetMutableDefault<UGameMapsSettings>();
 UGameMapsSettings::SetGameDefaultMap(Settings->MainMenuMap);
 Maps->GameInstanceClass=FSoftClassPath(TEXT("/Script/PokemonNXTRuntime.NXTSecureGameInstance"));
 UGameMapsSettings::SetGlobalDefaultGameMode(ANXTMenuGameMode::StaticClass()->GetPathName());
 Maps->EditorStartupMap=FSoftObjectPath(Settings->MainMenuMap);
 const FString EngineConfig=FPaths::ProjectConfigDir()/TEXT("DefaultEngine.ini");
 Maps->SaveConfig(CPF_Config,*EngineConfig);
 // ServerDefaultMap is protected in UGameMapsSettings; persist through its native config key.
 GConfig->SetString(TEXT("/Script/EngineSettings.GameMapsSettings"),TEXT("ServerDefaultMap"),*Settings->OpenWorldMap,EngineConfig);
 // Upgrade the old mandatory AES-GCM setup to normal Unreal listen-server travel.
 // The runtime also applies this in memory for existing projects, before hosting/joining.
 GConfig->RemoveKey(TEXT("PacketHandlerComponents"),TEXT("EncryptionComponent"),EngineConfig);
 GConfig->SetInt(TEXT("SystemSettings"),TEXT("net.AllowEncryption"),0,EngineConfig);
 GConfig->Flush(false,EngineConfig);
 Maps->ReloadConfig(nullptr,*EngineConfig);
 UProjectPackagingSettings* Packaging=GetMutableDefault<UProjectPackagingSettings>();
 bool bHasDir=false;for(const auto& D:Packaging->DirectoriesToAlwaysCook) if(D.Path==TEXT("/Game/PokemonNXT")) bHasDir=true;
 if(!bHasDir){FDirectoryPath D;D.Path=TEXT("/Game/PokemonNXT");Packaging->DirectoriesToAlwaysCook.Add(D);}
 for(const FString& Map:TArray<FString>{Settings->MainMenuMap,Settings->OpenWorldMap})
 {
  bool bHas=false;for(const auto& M:Packaging->MapsToCook) if(M.FilePath==Map) bHas=true;
  if(!bHas){FFilePath P;P.FilePath=Map;Packaging->MapsToCook.Add(P);}
 }
 const FString GameConfig=FPaths::ProjectConfigDir()/TEXT("DefaultGame.ini");
 Packaging->SaveConfig(CPF_Config,*GameConfig);
 // SaveConfig has no success return. Inspect fresh disk contents, not GConfig's
 // in-memory values, before allowing automated setup to report success.
 FConfigFile SavedEngine;SavedEngine.Read(EngineConfig);FString Value;int32 Encryption=0;
 const TCHAR* Section=TEXT("/Script/EngineSettings.GameMapsSettings");
 if(!SavedEngine.GetString(Section,TEXT("GameDefaultMap"),Value)||Value!=Settings->MainMenuMap||
    !SavedEngine.GetString(Section,TEXT("ServerDefaultMap"),Value)||Value!=Settings->OpenWorldMap||
    !SavedEngine.GetString(Section,TEXT("GameInstanceClass"),Value)||Value!=TEXT("/Script/PokemonNXTRuntime.NXTSecureGameInstance")||
    !SavedEngine.GetInt(TEXT("SystemSettings"),TEXT("net.AllowEncryption"),Encryption)||Encryption!=0)
  return Fail(TEXT("Required startup or host-and-play settings did not persist to DefaultEngine.ini."));
 FConfigFile SavedGame;SavedGame.Read(GameConfig);TArray<FString> CookMaps,CookDirs;
 const FString PackagingSection=Packaging->GetClass()->GetPathName();
 SavedGame.GetArray(*PackagingSection,TEXT("MapsToCook"),CookMaps);
 SavedGame.GetArray(*PackagingSection,TEXT("DirectoriesToAlwaysCook"),CookDirs);
 for(const FString& Map:TArray<FString>{Settings->MainMenuMap,Settings->OpenWorldMap})
  if(!CookMaps.ContainsByPredicate([&Map](const FString& Entry){return Entry.Contains(TEXT("FilePath=\"")+Map+TEXT("\""));}))
   return Fail(TEXT("A required map was not saved to the packaging settings: ")+Map);
 if(!CookDirs.ContainsByPredicate([](const FString& Entry){return Entry.Contains(TEXT("Path=\"/Game/PokemonNXT\""));}))
  return Fail(TEXT("The Pokemon NXT asset cooking directory was not saved."));
 return true;
}
static bool RunSetup()
{
 RepairBackupDirectory=FPaths::ProjectSavedDir()/TEXT("PokemonNXTRepairBackups")/(FDateTime::UtcNow().ToString(TEXT("%Y%m%d_%H%M%S"))+TEXT("_")+FGuid::NewGuid().ToString(EGuidFormats::Digits));
 BackedUpPackages.Reset();
 if(!GEditor)return Fail(TEXT("Pokemon NXT setup requires the Unreal Editor engine."));
 if(GEditor->PlayWorld)return Fail(TEXT("Stop Play In Editor before running setup."));
 const auto Plugin=IPluginManager::Get().FindPlugin(TEXT("PokemonNXT"));if(!Plugin.IsValid())return Fail(TEXT("Pokemon NXT plugin is not enabled."));
 const auto Manifest=UNXTWorldData::LoadData(TEXT("import_manifest.json"));
 const auto World=UNXTWorldData::LoadData(TEXT("world.json"));
 if(!Manifest.IsValid() || !World.IsValid())return Fail(TEXT("Pokemon NXT data is missing. Extract the complete PokemonNXT plugin folder into your project Plugins folder."));
 for(const FString& Name:TArray<FString>{TEXT("DefaultEngine.ini"),TEXT("DefaultGame.ini")})
 {
  const FString Config=FPaths::ProjectConfigDir()/Name;
  if(IFileManager::Get().IsReadOnly(*Config))return Fail(TEXT("Setup cannot write read-only project configuration: ")+Config);
 }
 if(!ImportAssets(Plugin->GetBaseDir()/TEXT("SourceAssets/Assets"),Manifest->GetArrayField(TEXT("assets"))))return false;
 TStrongObjectPtr<UMaterial> Material(MakeSpriteMaterial());if(!Material.IsValid())return Fail(TEXT("Unable to build the native sprite material. See Output Log."));
 TStrongObjectPtr<UMaterial> EffectMaterial(MakeSpriteMaterial(true));if(!EffectMaterial.IsValid())return Fail(TEXT("Unable to build the native translucent effect material. See Output Log."));
 if(!BuildMaps(Material.Get(),World,Manifest))return Fail(TEXT("Map generation or saving did not complete. Existing imported assets were retained for the next run."));
 FAssetCompilingManager::Get().FinishAllCompilation();
 if(!ConfigureProject())return Fail(TEXT("Project configuration could not be saved."));
 return true;
}
static void Run()
{
 if(!RunSetup())return;
 UEditorLoadingAndSavingUtils::LoadMap(GetDefault<UNXTSettings>()->MainMenuMap);
 FMessageDialog::Open(EAppMsgType::Ok,LOCTEXT("Complete","Pokemon NXT content setup completed. MainMenu and OpenWorld are generated, all assets are included for cooking, and Project Settings > Plugins > Pokemon NXT contains the game configuration. Open MainMenu in Standalone Game, enter an account name and password, and choose Host & play to start your world. Other players join using your address. No host fingerprint or encryption setup is needed. Test with a separate client before packaging. Missing map actors and render references were repaired. PNG images now use nearest-filtered sRGB color with transparency. Both unlit sprite materials were refreshed. Previous generated maps, materials and repaired images are backed up under Saved/PokemonNXTRepairBackups."));
}
}
UNXTSetupCommandlet::UNXTSetupCommandlet()
{
 IsEditor=true;IsClient=false;IsServer=false;LogToConsole=true;ShowErrorCount=true;
 HelpDescription=TEXT("Import bundled Pokemon NXT content and configure the native game.");
 HelpUsage=TEXT("UnrealEditor-Cmd Project.uproject -run=NXTSetup -unattended -Report=AbsolutePath.json");
}
int32 UNXTSetupCommandlet::Main(const FString& Params)
{
 FString ReportPath;FParse::Value(*Params,TEXT("Report="),ReportPath);
 if(ReportPath.IsEmpty())ReportPath=FPaths::ProjectSavedDir()/TEXT("PokemonNXTSetup.json");
 auto Report=MakeShared<FJsonObject>();Report->SetStringField(TEXT("status"),TEXT("FAIL"));
 Report->SetStringField(TEXT("engine"),FEngineVersion::Current().ToString());
 const bool Success=NXTImport::RunSetup();
 Report->SetBoolField(TEXT("setup_completed"),Success);
 int32 Packages=0,MapActors=0,ExpectedColors=0,VerifiedColors=0;bool Verified=Success;
 if(Success)
 {
  const auto Manifest=UNXTWorldData::LoadData(TEXT("import_manifest.json"));
  int32 CheckedAssets=0;
  FAssetCompilingManager::Get().FinishAllCompilation();
  CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
  for(const auto& Value:Manifest->GetArrayField(TEXT("assets")))
  {
   const auto Definition=Value->AsObject();FString Package,Relative;
   if(!Definition.IsValid()||!Definition->TryGetStringField(TEXT("source"),Relative))continue;
   const bool bImage=Relative.EndsWith(TEXT(".png"),ESearchCase::IgnoreCase);
   if(bImage)++ExpectedColors;
   if(!Definition->TryGetStringField(TEXT("package"),Package))continue;
   bool Loaded=false;
   if(FPackageName::DoesPackageExist(Package))
   {
    Loaded=NXTImport::IsImportedAssetReady(Package,Relative);
   }
   if(!Loaded){Verified=false;UE_LOG(LogTemp,Error,TEXT("NXT setup verification: missing, unreadable, wrong-type or incorrectly configured asset %s"),*Package);}
   else {++Packages;if(bImage)++VerifiedColors;}
   if(++CheckedAssets%64==0){FAssetCompilingManager::Get().FinishAllCompilation();CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);}
  }
  FAssetCompilingManager::Get().FinishAllCompilation();CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
  auto* SpriteMaterial=LoadObject<UMaterial>(nullptr,NXTImport::MaterialPath);
  auto* EffectMaterial=LoadObject<UMaterial>(nullptr,NXTImport::EffectMaterialPath);
  FAssetCompilingManager::Get().FinishAllCompilation();if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  const bool MaterialsVerified=NXTImport::IsSpriteMaterialReady(SpriteMaterial,false)&&NXTImport::IsSpriteMaterialReady(EffectMaterial,true);
  Report->SetBoolField(TEXT("native_materials_verified"),MaterialsVerified);
  const bool ShadersVerified=NXTImport::HasCompiledSpriteShader(SpriteMaterial)&&NXTImport::HasCompiledSpriteShader(EffectMaterial);
  Report->SetBoolField(TEXT("material_shaders_verified"),ShadersVerified);
  if(!ShadersVerified)Verified=false;
  if(!MaterialsVerified){Verified=false;UE_LOG(LogTemp,Error,TEXT("NXT setup verification: native masked sprite/translucent effect material is missing or has an incompatible blend mode."));}
  const auto* Settings=GetDefault<UNXTSettings>();
  // Editor map travel can collect referenceless assets. Retain the checked
  // instance while comparing all generated actor references to it.
  const TStrongObjectPtr<UMaterial> CheckedMaterial(SpriteMaterial);
  UWorld* OpenWorld=UEditorLoadingAndSavingUtils::LoadMap(Settings->OpenWorldMap);
  TSet<FString> IDs;
  TMap<FString,TSharedPtr<FJsonObject>> RequiredRows;
  for(const auto& Row:Manifest->GetArrayField(TEXT("maps")))RequiredRows.Add(Row->AsObject()->GetStringField(TEXT("id")),Row->AsObject());
  bool RenderAssetsVerified=true;
  if(!OpenWorld||OpenWorld->GetWorldSettings()->DefaultGameMode!=ANXTWorldGameMode::StaticClass())Verified=false;
  if(OpenWorld)for(TActorIterator<ANXTMapActor> It(OpenWorld);It;++It)
  {
   const auto Expected=RequiredRows.FindRef(It->MapId);if(!Expected)continue;
   const FString Ground=Expected->GetStringField(TEXT("ground"));
   FString Overlay;Expected->TryGetStringField(TEXT("overlay"),Overlay);
   if(IDs.Contains(It->MapId)||It->Dimensions.X!=Expected->GetIntegerField(TEXT("width"))||It->Dimensions.Y!=Expected->GetIntegerField(TEXT("height"))||
      Ground.IsEmpty()||!NXTImport::MapTextureMatches(It->GroundTexture,Ground)||!NXTImport::MapTextureMatches(It->OverlayTexture,Overlay)||
      !CheckedMaterial.IsValid()||It->SpriteMaterial.Get()!=CheckedMaterial.Get())RenderAssetsVerified=false;
   IDs.Add(It->MapId);++MapActors;
  }
  for(const auto& Row:Manifest->GetArrayField(TEXT("maps")))if(!IDs.Contains(Row->AsObject()->GetStringField(TEXT("id"))))Verified=false;
  if(MapActors!=Manifest->GetArrayField(TEXT("maps")).Num())RenderAssetsVerified=false;
  Report->SetBoolField(TEXT("map_render_assets_verified"),RenderAssetsVerified);if(!RenderAssetsVerified)Verified=false;
  UWorld* Menu=UEditorLoadingAndSavingUtils::LoadMap(Settings->MainMenuMap);
  if(!Menu||Menu->GetWorldSettings()->DefaultGameMode!=ANXTMenuGameMode::StaticClass())Verified=false;
 }
 const bool ColorsVerified=Success&&ExpectedColors>0&&VerifiedColors==ExpectedColors;
 if(!ColorsVerified)Verified=false;
 Report->SetNumberField(TEXT("expected_color_textures"),ExpectedColors);
 Report->SetNumberField(TEXT("verified_color_textures"),VerifiedColors);
 Report->SetNumberField(TEXT("repaired_color_textures"),NXTImport::RepairedTextures);
 Report->SetNumberField(TEXT("corrected_normal_maps"),NXTImport::CorrectedNormalMaps);
 Report->SetBoolField(TEXT("color_textures_verified"),ColorsVerified);
 Report->SetStringField(TEXT("repair_backup_directory"),NXTImport::RepairBackupDirectory);
 Report->SetNumberField(TEXT("imported_packages"),Packages);Report->SetNumberField(TEXT("map_actors"),MapActors);
 Report->SetBoolField(TEXT("content_verified"),Verified);Report->SetStringField(TEXT("status"),Verified?TEXT("PASS"):TEXT("FAIL"));
 FString Json;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
 IFileManager::Get().MakeDirectory(*FPaths::GetPath(ReportPath),true);
 if(!FFileHelper::SaveStringToFile(Json,*ReportPath)){UE_LOG(LogTemp,Error,TEXT("Could not write setup report: %s"),*ReportPath);return 2;}
 if(!Verified){UE_LOG(LogTemp,Error,TEXT("Pokemon NXT setup failed verification. See %s"),*ReportPath);}
 return Verified?0:1;
}
class FPokemonNXTEditorModule : public IModuleInterface
{
public:
 virtual void StartupModule() override
 {
  if(IsRunningCommandlet())return;
  UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this,&FPokemonNXTEditorModule::RegisterMenus));
 }
 virtual void ShutdownModule() override
 {
  if(IsRunningCommandlet())return;
  UToolMenus::UnRegisterStartupCallback(this);UToolMenus::UnregisterOwner(this);
 }
 void RegisterMenus()
 {
  FToolMenuOwnerScoped Owner(this);
  UToolMenu* Menu=UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
  FToolMenuSection& Section=Menu->FindOrAddSection(TEXT("PokemonNXT"));
  Section.AddSubMenu(TEXT("PokemonNXTMenu"),LOCTEXT("Menu","Pokemon NXT"),LOCTEXT("MenuTip","Pokemon NXT content setup and tools"),FNewToolMenuDelegate::CreateLambda([](UToolMenu* SubMenu)
  {
   SubMenu->AddSection(TEXT("Setup")).AddMenuEntry(TEXT("PokemonNXTSetup"),LOCTEXT("Setup","Import and Set Up"),LOCTEXT("SetupTip","Import missing assets, repair PNG colors and transparency, rebuild unlit sprite materials and repair existing levels. Changed packages are backed up."),FSlateIcon(),FUIAction(FExecuteAction::CreateStatic(&NXTImport::Run)));
  }));
 }
};
IMPLEMENT_MODULE(FPokemonNXTEditorModule,PokemonNXTEditor)
#undef LOCTEXT_NAMESPACE
