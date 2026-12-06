#include "NXTExtension.h"
#include "NXTExtensionSubsystem.h"

UWorld* UNXTServerExtension::GetWorld() const
{return Host?Host->GetWorld():nullptr;}
void UNXTServerExtension::InitializeExtension_Implementation()
{for(const auto Type:Events)Subscribe(Type);}
void UNXTServerExtension::HandleEvent_Implementation(const FNXTExtensionEvent& Event)
{}
void UNXTServerExtension::ShutdownExtension_Implementation()
{}
bool UNXTServerExtension::Subscribe(ENXTExtensionEventType EventType)
{return Host&&Host->ChangeSubscription(this,EventType,true);}
void UNXTServerExtension::Unsubscribe(ENXTExtensionEventType EventType)
{if(Host)Host->ChangeSubscription(this,EventType,false);}
bool UNXTServerExtension::IsExtensionActive() const
{return bAttached&&Host&&Host->IsRegistered(this)&&Host->IsAuthoritativeHost();}

UNXTExtensionAuditExample::UNXTExtensionAuditExample()
{Events={ENXTExtensionEventType::Login,ENXTExtensionEventType::TradeComplete};}
void UNXTExtensionAuditExample::HandleEvent_Implementation(const FNXTExtensionEvent& Event)
{
 if(Event.Type==ENXTExtensionEventType::Login)
 {
  UE_LOG(LogTemp,Display,TEXT("Pokemon NXT extension observed world login: %s"),*Event.PlayerName);
 }
 else if(Event.Type==ENXTExtensionEventType::TradeComplete)
 {
  UE_LOG(LogTemp,Display,TEXT("Pokemon NXT extension observed committed trade: %s / %s (event %lld)"),*Event.PlayerName,*Event.OtherPlayerName,Event.Sequence);
 }
}
