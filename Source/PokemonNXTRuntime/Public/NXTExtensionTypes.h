#pragma once
#include "CoreMinimal.h"
#include "NXTExtensionTypes.generated.h"

UENUM(BlueprintType)
enum class ENXTExtensionEventType : uint8
{
 Login,
 Logout,
 Move,
 BattleEnd,
 TradeComplete
};

// Detached notification data. This is never a replacement profile, credential,
// RPC input or save record. The subsystem assigns Sequence and UnixSeconds.
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTExtensionEvent
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") ENXTExtensionEventType Type=ENXTExtensionEventType::Login;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") int64 Sequence=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") int64 UnixSeconds=0;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") FString PlayerName;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") FString OtherPlayerName;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") FString MapId;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") FString PreviousMapId;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") FIntPoint Tile=FIntPoint::ZeroValue;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") FIntPoint PreviousTile=FIntPoint::ZeroValue;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") FString BattleKind;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") FString Outcome;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") bool bWon=false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") bool bCaptured=false;
 // Logout is still a lifecycle notification if its final save failed. Move
 // notifications may be accepted in-memory before the periodic disk checkpoint.
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") bool bPersistenceConfirmed=false;
 // A successful host shutdown checkpoint has already completed. Logout hooks
 // may observe it, but must not start or schedule further gameplay/write work.
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT|Extensions") bool bWorldShuttingDown=false;
};
