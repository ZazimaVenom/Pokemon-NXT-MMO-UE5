#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "NXTAdminSave.generated.h"

// Host-local bounded console ledger. Never replicated; never stores passwords.
USTRUCT()
struct FNXTConsoleAuditEvent
{
 GENERATED_BODY()
 UPROPERTY(SaveGame) int64 UnixSeconds=0;
 UPROPERTY(SaveGame) FString Command;
 UPROPERTY(SaveGame) FString Target;
 UPROPERTY(SaveGame) FString Outcome;
 UPROPERTY(SaveGame) FString Detail;
};
UCLASS()
class POKEMONNXTRUNTIME_API UNXTAdminSave final : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY(SaveGame) int32 Schema=1;
 UPROPERTY(SaveGame) TArray<FNXTConsoleAuditEvent> Events;
};
