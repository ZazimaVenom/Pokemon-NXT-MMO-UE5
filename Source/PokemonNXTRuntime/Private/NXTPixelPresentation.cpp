#include "NXTPixelPresentation.h"
#include "NXTPlayerController.h"
#include "NXTSettings.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Scene.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "ShowFlags.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace NXTPixelPresentation
{
namespace
{
 // Only touch game viewport flags. No renderer CVars, editor viewport changes,
 // project-wide scalability overrides or persistent GameUserSettings writes.
 using FFlags = FEngineShowFlags;
 constexpr uint32 DisabledFlags[] = {
  FFlags::SF_AntiAliasing, FFlags::SF_TemporalAA, FFlags::SF_ScreenPercentage,
  FFlags::SF_PostProcessing, FFlags::SF_Tonemapper, FFlags::SF_EyeAdaptation,
  FFlags::SF_LocalExposure, FFlags::SF_Bloom, FFlags::SF_MotionBlur,
  FFlags::SF_DepthOfField, FFlags::SF_ColorGrading, FFlags::SF_LensFlares,
  FFlags::SF_Fog, FFlags::SF_VolumetricFog, FFlags::SF_Atmosphere, FFlags::SF_Cloud,
  FFlags::SF_DynamicShadows, FFlags::SF_GlobalIllumination,
  FFlags::SF_LumenGlobalIllumination, FFlags::SF_LumenReflections,
  FFlags::SF_ScreenSpaceReflections, FFlags::SF_AmbientOcclusion,
  FFlags::SF_ReflectionEnvironment, FFlags::SF_Decals
 };

 struct FViewportProfile
 {
  TWeakObjectPtr<UGameViewportClient> Viewport;
  TSet<const ANXTPlayerController*> Owners;
  TArray<uint32> Changed;

  void Apply(FEngineShowFlags& Flags)
  {
   for(const uint32 Index:DisabledFlags)
   {
    if(!Flags.GetSingleFlag(Index))continue;
    Flags.SetSingleFlag(Index,false);
    if(!Flags.GetSingleFlag(Index))Changed.Add(Index);
   }
  }

  void RestoreFlags(FEngineShowFlags& Flags)
  {
   for(const uint32 Index:Changed)Flags.SetSingleFlag(Index,true);
   Changed.Reset();
  }

  void Restore()
  {
   if(auto* Client=Viewport.Get())RestoreFlags(Client->EngineShowFlags);
  }
 };

 // t.MaxFPS is process-wide, including multi-window PIE. Save it once and
 // release it only after the last NXT viewport closes, even during travel.
 TArray<FViewportProfile> Profiles;
 constexpr float MaxFPS=60.f;
 float PreviousFPS=0.f;
 EConsoleVariableFlags PreviousPriority=ECVF_SetByConstructor;
 bool bChangedFPS=false;

 EConsoleVariableFlags Priority(IConsoleVariable& Variable)
 {
  return static_cast<EConsoleVariableFlags>(Variable.GetFlags() & ECVF_SetByMask);
 }

 constexpr bool NeedsCap(float Existing)
 {
  return Existing<=0.f||Existing>MaxFPS;
 }

 void ApplyLimit()
 {
  if(auto* Variable=IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
  {
   PreviousFPS=Variable->GetFloat();
   if(!NeedsCap(PreviousFPS))return;
   PreviousPriority=Priority(*Variable);
   Variable->Set(MaxFPS,PreviousPriority,NAME_None);
   bChangedFPS=Variable->GetFloat()==MaxFPS;
  }
 }

 void RestoreLimit()
 {
  if(!bChangedFPS)return;
  bChangedFPS=false;
  // Leave an explicit console or application change made during play alone.
  auto* Variable=IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"));
  if(Variable&&Variable->GetFloat()==MaxFPS&&Priority(*Variable)==PreviousPriority)
   Variable->Set(PreviousFPS,PreviousPriority,NAME_None);
 }
}

void ConfigureCamera(UCameraComponent& Camera)
{
 if(!GetDefault<UNXTSettings>()->bPixelArtRendering)return;
 // A camera override also protects the pawn when the viewport is recreated
 // or when a particular show flag is fixed in a packaged build.
 Camera.PostProcessBlendWeight=1.f;
 auto& PP=Camera.PostProcessSettings;
 PP.bOverride_AutoExposureMethod=true; PP.AutoExposureMethod=AEM_Manual;
 PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true; PP.AutoExposureApplyPhysicalCameraExposure=false;
 PP.bOverride_AutoExposureBias=true; PP.AutoExposureBias=0.f;
 PP.bOverride_AutoExposureBiasCurve=true; PP.AutoExposureBiasCurve=nullptr;
 PP.bOverride_ToneCurveAmount=true; PP.ToneCurveAmount=0.f;
 PP.bOverride_ExpandGamut=true; PP.ExpandGamut=0.f;
 PP.bOverride_SceneColorTint=true; PP.SceneColorTint=FLinearColor::White;
 PP.bOverride_BloomIntensity=true; PP.BloomIntensity=0.f;
 PP.bOverride_VignetteIntensity=true; PP.VignetteIntensity=0.f;
 PP.bOverride_SceneFringeIntensity=true; PP.SceneFringeIntensity=0.f;
 PP.bOverride_MotionBlurAmount=true; PP.MotionBlurAmount=0.f;
 PP.bOverride_LensFlareIntensity=true; PP.LensFlareIntensity=0.f;
 PP.bOverride_FilmGrainIntensity=true; PP.FilmGrainIntensity=0.f;
 PP.bOverride_AmbientOcclusionIntensity=true; PP.AmbientOcclusionIntensity=0.f;
 PP.bOverride_DynamicGlobalIlluminationMethod=true; PP.DynamicGlobalIlluminationMethod=EDynamicGlobalIlluminationMethod::None;
 PP.bOverride_ReflectionMethod=true; PP.ReflectionMethod=EReflectionMethod::None;
}

void Acquire(ANXTPlayerController& Controller)
{
 if(!Controller.IsLocalController()||Controller.GetNetMode()==NM_DedicatedServer||
    !Controller.GetWorld()||!Controller.GetWorld()->IsGameWorld())return;
 auto* Instance=Controller.GetGameInstance();
 auto* Client=Instance?Instance->GetGameViewportClient():nullptr;
 if(!Client)return;
 for(auto& Profile:Profiles)
 {
  if(Profile.Viewport.Get()!=Client)continue;
  Profile.Owners.Add(&Controller);
  return;
 }
 if(Profiles.IsEmpty())ApplyLimit();
 auto& Profile=Profiles.AddDefaulted_GetRef();
 Profile.Viewport=Client;
 Profile.Owners.Add(&Controller);
 if(GetDefault<UNXTSettings>()->bPixelArtRendering)Profile.Apply(Client->EngineShowFlags);
}

void Release(ANXTPlayerController& Controller)
{
 for(int32 Index=Profiles.Num()-1;Index>=0;--Index)
 {
  auto& Profile=Profiles[Index];
  Profile.Owners.Remove(&Controller);
  if(!Profile.Owners.IsEmpty()&&Profile.Viewport.IsValid())continue;
  Profile.Restore();
  Profiles.RemoveAtSwap(Index);
 }
 if(Profiles.IsEmpty())RestoreLimit();
}

void Shutdown()
{
 for(auto& Profile:Profiles)Profile.Restore();
 Profiles.Reset();
 RestoreLimit();
}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTPixelPresentationTest,"PokemonNXT.Rendering.PixelProfile",
 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FNXTPixelPresentationTest::RunTest(const FString& Parameters)
{
 using namespace NXTPixelPresentation;
 TestTrue(TEXT("Limit uncapped and fast displays"),NeedsCap(0.f)&&NeedsCap(144.f));
 TestTrue(TEXT("Respect an existing lower or equal frame cap"),!NeedsCap(30.f)&&!NeedsCap(60.f));

 // Exercise the actual viewport policy without changing the editor's viewport.
 FEngineShowFlags Flags(ESFIM_Game);
 Flags.SetBloom(false);
 const FEngineShowFlags Original=Flags;
 FViewportProfile Profile;
 Profile.Apply(Flags);
 TestFalse(TEXT("Temporal smearing disabled"),Flags.GetSingleFlag(FEngineShowFlags::SF_AntiAliasing));
 TestFalse(TEXT("Post-processing disabled"),Flags.GetSingleFlag(FEngineShowFlags::SF_PostProcessing));
 TestFalse(TEXT("Exposure locked"),Flags.GetSingleFlag(FEngineShowFlags::SF_EyeAdaptation));
 TestEqual(TEXT("Sprite meshes remain visible"),Flags.GetSingleFlag(FEngineShowFlags::SF_StaticMeshes),
           Original.GetSingleFlag(FEngineShowFlags::SF_StaticMeshes));
 Profile.RestoreFlags(Flags);
 for(const uint32 Index:DisabledFlags)
  TestEqual(FString::Printf(TEXT("Restore show flag %u"),Index),Flags.GetSingleFlag(Index),Original.GetSingleFlag(Index));
 if(GetDefault<UNXTSettings>()->bPixelArtRendering)
 {
  auto* Camera=NewObject<UCameraComponent>();
  ConfigureCamera(*Camera);
  const auto& PP=Camera->PostProcessSettings;
  TestTrue(TEXT("Manual exposure with neutral bias"),PP.AutoExposureMethod==AEM_Manual&&PP.AutoExposureBias==0.f&&!PP.AutoExposureApplyPhysicalCameraExposure);
  TestTrue(TEXT("Filmic curve and gamut expansion neutralised"),PP.bOverride_ToneCurveAmount&&PP.bOverride_ExpandGamut&&PP.ToneCurveAmount==0.f&&PP.ExpandGamut==0.f);
 }
 return true;
}
#endif
