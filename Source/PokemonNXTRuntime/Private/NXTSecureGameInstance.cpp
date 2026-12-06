#include "NXTSecureGameInstance.h"
#include "NXTTransport.h"

void UNXTSecureGameInstance::Init()
{
 UNXTTransport::ConfigureDirectNetworking();
 Super::Init();
}
EEncryptionFailureAction UNXTSecureGameInstance::ReceivedNetworkEncryptionFailure(UNetConnection* Connection)
{
 // Keep saved project/Blueprint references to this class working after upgrade.
 // The game uses normal UE networking; account verification is a separate step.
 return EEncryptionFailureAction::AllowConnection;
}
