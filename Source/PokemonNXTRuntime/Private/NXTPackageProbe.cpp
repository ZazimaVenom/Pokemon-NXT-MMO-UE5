#include "NXTMainWidget.h"

#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
#include "NXTGameMode.h"
#include "NXTPlayerController.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProperties.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UObject/Package.h"

namespace
{
 // Parse a whole switch, never a substring of a URL, filename or another option.
 // A duplicate switch, path component or non-ASCII digit invalidates the probe.
 FString PackageProbeNonce(const TCHAR* Cursor)
 {
  FString Token,Nonce;
  while(FParse::Token(Cursor,Token,false,0))
  {
   if(!Token.RemoveFromStart(TEXT("-NXTPackageProbe="),ESearchCase::IgnoreCase))continue;
   if(!Nonce.IsEmpty()||Token.Len()!=32)return {};
   for(const TCHAR C:Token)
    if(!((C>='0'&&C<='9')||(C>='a'&&C<='f')||(C>='A'&&C<='F')))return {};
   Nonce=Token;
  }
  return Nonce;
 }

 bool WriteProbeMarker(const FString& Nonce)
 {
  const FString Folder=FPaths::ProjectSavedDir()/TEXT("PokemonNXTProbe");
  const FString Marker=Folder/(Nonce+TEXT(".ok"));
  auto& Files=IFileManager::Get();
  return Files.MakeDirectory(*Folder,true)&&
   FFileHelper::SaveStringToFile(Nonce,*Marker,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
                                 &Files,FILEWRITE_NoReplaceExisting)&&Files.FileSize(*Marker)==32;
 }
}
#endif

void UNXTMainWidget::SchedulePackageProbe()
{
#if PLATFORM_WINDOWS && !WITH_EDITOR && !UE_SERVER
 static bool bScheduled=false;
 if(bScheduled||!FPlatformProperties::RequiresCookedData()||IsRunningCommandlet()||IsRunningDedicatedServer())return;
 const FString Nonce=PackageProbeNonce(FCommandLine::Get());
 if(Nonce.IsEmpty()||!GetWorld()||GetWorld()->GetNetMode()!=NM_Standalone)return;

 bScheduled=true;
 // NativeConstruct can precede viewport attachment and the end of BeginPlay.
 // Let a complete world tick elapse before inspecting the real login form.
 const TWeakObjectPtr<UNXTMainWidget> Weak(this);
 GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Weak,Nonce]()
 {
  if(!Weak.IsValid()||!Weak->GetWorld())return;
  Weak->GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Weak,Nonce]()
  {
   auto* Screen=Weak.Get();
   if(!Screen)return;
   auto* World=Screen->GetWorld();
   const auto* PC=Cast<ANXTPlayerController>(Screen->GetOwningPlayer());
   auto* Instance=Screen->GetGameInstance();
   const auto* Data=Instance?Instance->GetSubsystem<UNXTWorldData>():nullptr;
   const TArray<TSharedPtr<FJsonValue>>* Assets=nullptr;
   const bool Ready=World&&World->HasBegunPlay()&&World->GetNetMode()==NM_Standalone&&
    World->GetAuthGameMode<ANXTMenuGameMode>()&&
    World->GetOutermost()->GetName().Equals(GetDefault<UNXTSettings>()->MainMenuMap,ESearchCase::IgnoreCase)&&
    PC&&PC->IsLocalController()&&!PC->IsJoined()&&!PC->IsAuthenticated()&&
    Screen->IsInViewport()&&Screen->IsVisible()&&Screen->MenuSlot&&Screen->NameInput&&Screen->PasswordInput&&
    Data&&Data->IsReady()&&Data->Manifest&&Data->Manifest->TryGetArrayField(TEXT("assets"),Assets)&&
    Assets&&!Assets->IsEmpty();
   const bool bPassed=Ready&&WriteProbeMarker(Nonce);
   FPlatformMisc::RequestExitWithStatus(false,bPassed?0:1,TEXT("NXTPackageProbe"));
  }));
 }));
#endif
}
