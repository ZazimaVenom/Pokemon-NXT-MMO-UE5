#include "NXTExtensionSubsystem.h"
#include "NXTExtension.h"
#include "NXTExtensionRules.h"
#include "NXTGameMode.h"
#include "NXTSettings.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"
#include "UObject/Class.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
bool BoundedExtensionText(const FString& Value,int32 Maximum,bool bRequired=false)
{
 if((bRequired&&Value.IsEmpty())||Value.Len()>Maximum)return false;
 for(TCHAR C:Value)if(C<32||C==127)return false;
 return true;
}
}

bool UNXTExtensionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
 const auto* World=Cast<UWorld>(Outer);
 return World&&(World->WorldType==EWorldType::Game||World->WorldType==EWorldType::PIE)&&Super::ShouldCreateSubsystem(Outer);
}
void UNXTExtensionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);
 TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&UNXTExtensionSubsystem::Tick),.1f);
}
void UNXTExtensionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{Super::OnWorldBeginPlay(InWorld);EnsureLoaded();}
bool UNXTExtensionSubsystem::IsAuthoritativeHost() const
{
 const auto* World=GetWorld();
 return IsInGameThread()&&!bStopping&&World&&World->IsGameWorld()&&World->GetNetMode()!=NM_Client&&World->GetAuthGameMode<ANXTWorldGameMode>()!=nullptr;
}
bool UNXTExtensionSubsystem::IsRegistered(const UNXTServerExtension* Extension) const
{
 if(!Extension||!Extension->bAttached||Extension->bQuarantined||Extension->Host!=this)return false;
 for(const auto& Candidate:Extensions)if(Candidate==Extension)return true;
 return false;
}
bool UNXTExtensionSubsystem::ChangeSubscription(UNXTServerExtension* Extension,ENXTExtensionEventType Type,bool bAdd)
{
 if(!IsAuthoritativeHost()||!IsRegistered(Extension)||!NXTExtensionRules::ValidKind(unsigned(Type)))return false;
 const uint8 Bit=NXTExtensionRules::Mask(unsigned(Type));
 Extension->SubscriptionMask=bAdd?uint8(Extension->SubscriptionMask|Bit):uint8(Extension->SubscriptionMask&~Bit);
 return true;
}
void UNXTExtensionSubsystem::EnsureLoaded()
{
 if(bLoaded||bLoading||!IsAuthoritativeHost())return;
 bLoaded=true;
 const auto* Settings=GetDefault<UNXTSettings>();
 if(!Settings->bServerExtensionsEnabled){Status=TEXT("Trusted server extensions are disabled.");return;}
 TGuardValue<bool> Loading(bLoading,true);
 const int32 Count=FMath::Min(Settings->ServerExtensionClasses.Num(),int32(NXTExtensionRules::MaximumExtensions));
 int32 Rejected=Settings->ServerExtensionClasses.Num()-Count;
 TArray<TSoftClassPtr<UNXTServerExtension>> Classes;for(int32 Index=0;Index<Count;++Index)Classes.Add(Settings->ServerExtensionClasses[Index]);
 TSet<UClass*> Seen;
 for(int32 Index=0;Index<Count&&IsAuthoritativeHost();++Index)
 {
  UClass* Class=Classes[Index].LoadSynchronous();
  if(!Class||!Class->IsChildOf(UNXTServerExtension::StaticClass())||Class->HasAnyClassFlags(CLASS_Abstract|CLASS_Deprecated|CLASS_NewerVersionExists)||Seen.Contains(Class))
  {++Rejected;continue;}
  Seen.Add(Class);
  auto* Extension=NewObject<UNXTServerExtension>(this,Class,NAME_None,RF_Transient);
  if(!Extension){++Rejected;continue;}
  TStrongObjectPtr<UNXTServerExtension> CallbackLifetime(Extension);
  Extension->Host=this;Extension->bAttached=true;Extensions.Add(Extension);
  const double Started=FPlatformTime::Seconds();Extension->InitializeExtension();
  if(!IsValid(Extension)||!IsAuthoritativeHost())break;
  if((FPlatformTime::Seconds()-Started)*1000.>FMath::Clamp(Settings->ExtensionSlowCallbackMilliseconds,1.f,1000.f))
  {
   Extension->SubscriptionMask=0;Extension->bQuarantined=true;
   UE_LOG(LogTemp,Warning,TEXT("Pokemon NXT extension %s exceeded the callback warning threshold during initialization; its hooks were disabled."),*Class->GetName());
  }
 }
 Status=FString::Printf(TEXT("%d trusted extension instances loaded; %d invalid, duplicate or excess classes ignored. Restart the host after changing extension settings."),Extensions.Num(),Rejected);
 if(Rejected){ UE_LOG(LogTemp,Warning,TEXT("Pokemon NXT: %s"),*Status); }
}
bool UNXTExtensionSubsystem::ValidEvent(const FNXTExtensionEvent& Event)
{
 return NXTExtensionRules::ValidKind(unsigned(Event.Type))
  &&BoundedExtensionText(Event.PlayerName,32,true)&&BoundedExtensionText(Event.OtherPlayerName,32)
  &&BoundedExtensionText(Event.MapId,96)&&BoundedExtensionText(Event.PreviousMapId,96)
  &&BoundedExtensionText(Event.BattleKind,32)&&BoundedExtensionText(Event.Outcome,32)
  &&Event.Tile.X>=0&&Event.Tile.X<=65535&&Event.Tile.Y>=0&&Event.Tile.Y<=65535
  &&Event.PreviousTile.X>=0&&Event.PreviousTile.X<=65535&&Event.PreviousTile.Y>=0&&Event.PreviousTile.Y<=65535;
}
void UNXTExtensionSubsystem::RecordDrop(const TCHAR* Reason)
{
 if(DroppedEvents<MAX_int32)++DroppedEvents;
 // Bounded diagnostics: first failure and powers of two, never one log per
 // event from an accidental recursive callback.
 if(DroppedEvents==1||(DroppedEvents&(DroppedEvents-1))==0)
  UE_LOG(LogTemp,Warning,TEXT("Pokemon NXT dropped %d extension notifications: %s"),DroppedEvents,Reason);
}
bool UNXTExtensionSubsystem::Publish(const FNXTExtensionEvent& Input)
{
 if(!IsAuthoritativeHost())return false;
 if(bShutdownNotifications&&Input.Type!=ENXTExtensionEventType::Logout)return false;
 EnsureLoaded();if(bStopping||!GetDefault<UNXTSettings>()->bServerExtensionsEnabled||Extensions.IsEmpty())return false;
 if(!ValidEvent(Input)){RecordDrop(TEXT("invalid detached event payload"));return false;}
 FNXTExtensionEvent Event=Input;
 const int64 Next=NXTExtensionRules::NextSequence(Sequence);Event.Sequence=Next;Event.UnixSeconds=FDateTime::UtcNow().ToUnixTimestamp();Event.bWorldShuttingDown=bShutdownNotifications;
 if(!Pending.Push(Event,true,bStopping,unsigned(Event.Type)))
 {RecordDrop(TEXT("bounded queue or causal recursion limit"));return false;}
 Sequence=Next;
 // A callback can trigger another legitimate server operation. Its resulting
 // notification is queued, so handlers are never recursively entered.
 if(!Pending.IsDraining()&&!bLoading)Drain();
 return true;
}
void UNXTExtensionSubsystem::BeginShutdownNotifications()
{
 if(!IsAuthoritativeHost())return;
 // Called after durable host checkpoints, before sessions emit their final
 // logout. Old queued play notifications must not start work during shutdown.
 bShutdownNotifications=true;Pending.Clear();
}
void UNXTExtensionSubsystem::Drain()
{
 if(Pending.IsDraining()||bLoading||!IsAuthoritativeHost())return;
 const auto* Settings=GetDefault<UNXTSettings>();
 Pending.Drain(Settings->ExtensionEventsPerDrain,[&](const FNXTExtensionEvent& Event)
 {
  // Copy the fixed list so a callback's unsubscribe cannot invalidate iteration.
  // Subscription changes take effect before the next handler is selected.
  const auto Snapshot=Extensions;
  for(const auto& Extension:Snapshot)
  {
   if(!IsAuthoritativeHost())break;
   if(!IsValid(Extension)||!IsRegistered(Extension)||!NXTExtensionRules::Listens(Extension->SubscriptionMask,unsigned(Event.Type)))continue;
   TStrongObjectPtr<UNXTServerExtension> CallbackLifetime(Extension);
   const double Started=FPlatformTime::Seconds();Extension->HandleEvent(Event);
   if(!IsAuthoritativeHost())break;
   if(IsValid(Extension)&&(FPlatformTime::Seconds()-Started)*1000.>FMath::Clamp(Settings->ExtensionSlowCallbackMilliseconds,1.f,1000.f))
   {
    Extension->SubscriptionMask=0;Extension->bQuarantined=true;
    UE_LOG(LogTemp,Warning,TEXT("Pokemon NXT extension %s exceeded the callback warning threshold; subsequent notifications are disabled for this world."),*Extension->GetClass()->GetName());
   }
  }
  return IsAuthoritativeHost();
 });
}
bool UNXTExtensionSubsystem::Tick(float DeltaSeconds)
{
 if(bStopping)return false;
 if(IsAuthoritativeHost()){EnsureLoaded();Drain();}
 return true;
}
void UNXTExtensionSubsystem::Deinitialize()
{
 bStopping=true;FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);Pending.Clear();
 const auto Snapshot=Extensions;
 for(const auto& Extension:Snapshot)if(IsValid(Extension))
 {
  TStrongObjectPtr<UNXTServerExtension> CallbackLifetime(Extension);
  Extension->SubscriptionMask=0;Extension->bAttached=false;Extension->ShutdownExtension();Extension->Host=nullptr;
 }
 Extensions.Empty();Super::Deinitialize();
}
