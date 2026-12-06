#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "NXTTypes.h"
#include "NXTAdminAccountTypes.h"
#include "NXTAccountSave.generated.h"

// Host-only data. Never replicate these objects or expose them through a client RPC.
UCLASS()
class POKEMONNXTRUNTIME_API UNXTAccountSave final : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY(SaveGame) int32 Schema = 1;
 UPROPERTY(SaveGame) int64 Generation = 0;
 UPROPERTY(SaveGame) FString CanonicalUser;
 UPROPERTY(SaveGame) FString SaltHex;
 UPROPERTY(SaveGame) FString VerifierHex;
 UPROPERTY(SaveGame) int32 Iterations = 600000;
 UPROPERTY(SaveGame) FNXTProfile Profile;
 UPROPERTY(SaveGame) FNXTModeration Moderation;
 UPROPERTY(SaveGame) TArray<FNXTAdminEvent> Warnings;
 UPROPERTY(SaveGame) TArray<FNXTAdminEvent> AdminEvents;
 UPROPERTY(SaveGame) TArray<FNXTAdminEvent> TradeEvents;
};

UCLASS()
class POKEMONNXTRUNTIME_API UNXTHostIdentitySave final : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY(SaveGame) int32 Schema = 1;
 UPROPERTY(SaveGame) FString PrivateKeyPEM;
 UPROPERTY(SaveGame) FString PublicKeyPEM;
 UPROPERTY(SaveGame) FString Fingerprint;
};

USTRUCT()
struct FNXTTradeJournalAccount
{
 GENERATED_BODY()
 UPROPERTY(SaveGame) FString CanonicalUser;
 UPROPERTY(SaveGame) int64 BeforeGeneration=0;
 UPROPERTY(SaveGame) int64 AfterGeneration=0;
 UPROPERTY(SaveGame) FString SaltHex;
 UPROPERTY(SaveGame) FString VerifierHex;
 UPROPERTY(SaveGame) int32 Iterations=600000;
 UPROPERTY(SaveGame) FNXTProfile Profile;
 UPROPERTY(SaveGame) FNXTModeration Moderation;
 UPROPERTY(SaveGame) TArray<FNXTAdminEvent> Warnings;
 UPROPERTY(SaveGame) TArray<FNXTAdminEvent> AdminEvents;
 UPROPERTY(SaveGame) TArray<FNXTAdminEvent> TradeEvents;
};

// One bounded in-progress transaction, overwritten only after the previous one
// has completed. This is an intent journal, not an account or trade history.
UCLASS()
class POKEMONNXTRUNTIME_API UNXTTradeJournalSave final : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY(SaveGame) int32 Schema=1;
 UPROPERTY(SaveGame) FString TransactionId;
 UPROPERTY(SaveGame) FNXTTradeJournalAccount AccountA;
 UPROPERTY(SaveGame) FNXTTradeJournalAccount AccountB;
};

USTRUCT()
struct FNXTAdminJournalEntry
{
 GENERATED_BODY()
 UPROPERTY(SaveGame) FNXTTradeJournalAccount Desired;
 UPROPERTY(SaveGame) FString BeforeSaltHex;
 UPROPERTY(SaveGame) FString BeforeVerifierHex;
 UPROPERTY(SaveGame) bool bCreated=false;
};

// One current admin transaction, capped at 32 MiB. This is crash recovery,
// never a growing command archive. The account's audit rings are separately bounded.
UCLASS()
class POKEMONNXTRUNTIME_API UNXTAdminJournalSave final : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY(SaveGame) int32 Schema=1;
 UPROPERTY(SaveGame) FString TransactionId;
 UPROPERTY(SaveGame) TArray<FNXTAdminJournalEntry> Accounts;
};
