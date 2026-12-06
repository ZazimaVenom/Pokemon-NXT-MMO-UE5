#pragma once
#include "CoreMinimal.h"
#include "NXTTypes.h"
#include "NXTAdminAccountTypes.generated.h"

// Host-only controls. These are never accepted from a player RPC or replicated.
USTRUCT()
struct POKEMONNXTRUNTIME_API FNXTModeration
{
 GENERATED_BODY()
 UPROPERTY(SaveGame) bool bBanned=false;
 UPROPERTY(SaveGame) int64 BanUntil=0; // UTC Unix time; zero with bBanned means permanent.
 UPROPERTY(SaveGame) FString BanReason;
 UPROPERTY(SaveGame) bool bLocked=false;
 UPROPERTY(SaveGame) FString LockReason;
 UPROPERTY(SaveGame) bool bFrozen=false;
 UPROPERTY(SaveGame) bool bTradeBlocked=false;
};

USTRUCT()
struct POKEMONNXTRUNTIME_API FNXTAdminEvent
{
 GENERATED_BODY()
 UPROPERTY(SaveGame) int64 UnixSeconds=0;
 UPROPERTY(SaveGame) int64 Generation=0;
 UPROPERTY(SaveGame) FString Command;
 UPROPERTY(SaveGame) FString Detail;
};

// Detached snapshots for host administration. Credentials are deliberately absent.
struct POKEMONNXTRUNTIME_API FNXTAdminAccountView
{
 FString User;
 FNXTProfile Profile;
 FNXTModeration Moderation;
 int64 Generation=0;
 uint64 Revision=0;
 bool bOnline=false;
 FString SessionId;
 TArray<FNXTAdminEvent> Warnings,AdminEvents,TradeEvents;
};

struct POKEMONNXTRUNTIME_API FNXTAdminAccountChange
{
 FString User;
 int64 ExpectedGeneration=0;
 uint64 ExpectedRevision=0;
 FNXTProfile Profile;
 FNXTModeration Moderation;
 FString Command;
 FString Detail;
};
