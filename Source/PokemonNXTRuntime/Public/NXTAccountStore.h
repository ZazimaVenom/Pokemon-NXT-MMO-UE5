#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Async/Future.h"
#include "NXTTypes.h"
#include "NXTAccountWritePolicy.h"
#include "NXTAdminAccountTypes.h"
#include "NXTAccountStore.generated.h"

class UNXTAccountSave;
class UNXTHostIdentitySave;
class UNXTTradeJournalSave;
class UNXTAdminJournalSave;
struct FNXTTradeJournalAccount;
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnNXTProfileCommitted,const FString&,const FNXTProfile&,int64);

USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTAuthChallenge
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString User;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString SaltHex;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString NonceHex;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString PublicKeyPEM;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") FString Fingerprint;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") bool bRegister = false;
 UPROPERTY(BlueprintReadOnly, Category="Pokemon NXT") int32 Iterations = 600000;
};

struct FNXTPendingAuth
{
 FNXTAuthChallenge Challenge;
 double ExpiresAt = 0;
};

// Server-owned credentials and profiles. The UI sends a password-derived encrypted
// response through the owning PlayerController; it never supplies a profile to load.
UCLASS()
class POKEMONNXTRUNTIME_API UNXTAccountStore final : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 bool BeginAuthentication(const FString& SessionId, const FString& Username, bool bRegister,
                          FNXTAuthChallenge& OutChallenge, FString& OutError);
 bool CompleteAuthentication(const FString& SessionId, const FString& ResponseBase64,
                             FNXTProfile& OutProfile, FString& OutError);
 bool GetProfile(const FString& SessionId, FNXTProfile& OutProfile) const;
 // Durable action commit; false leaves authoritative state unchanged.
 bool UpdateProfile(const FString& SessionId, const FNXTProfile& Profile, FString& OutError);
 // Position-only updates may be queued for periodic/as-disconnect save.
 bool MarkProfileDirty(const FString& SessionId, const FNXTProfile& Profile, FString& OutError);
 // true means the durable two-account intent is committed. A nonempty Error on
 // true reports pending slot recovery; callers must keep both post-trade views.
 bool CommitProfilesAtomically(const FString& SessionA,const FNXTProfile& ProfileA,
                               const FString& SessionB,const FNXTProfile& ProfileB,FString& OutError);
 bool HasPendingTradeRecovery() const { return PendingTradeJournal!=nullptr || PendingAdminJournal!=nullptr || bAdminJournalUncertain || bTradeJournalUncertain || bAccountWriteUncertain; }
 void EndSession(const FString& SessionId);
 void FlushPendingSaves();
 // Automatically open host-owned native saves and prepare account encryption.
 bool PrepareHostStorage(FString& OutError);
 FString GetHostFingerprint(FString& OutError);
 FString GetHostPublicKey(FString& OutError);
 bool OpenTransportEnvelope(const FString& Envelope,TArray<uint8>& OutPlain,FString& OutError);
 const FString& GetLastPersistenceError() const { return LastPersistenceError; }
 bool HasHostStorageLease() const { return bOwnsHostLease && !bShuttingDown; }
 FOnNXTProfileCommitted OnProfileCommitted;

 bool AdminReadAccount(const FString& User,FNXTAdminAccountView& Out,FString& Error);
 bool AdminListAccounts(int32 Offset,int32 Limit,TArray<FNXTAdminAccountView>& Out,int32& Total,FString& Error);
 bool AdminCommitAccount(const FString& User,int64 ExpectedGeneration,uint64 ExpectedRevision,const FNXTProfile& Profile,const FNXTModeration& Moderation,const FString& Command,const FString& Detail,FString& Error);
 bool AdminCommitAccounts(const TArray<FNXTAdminAccountChange>& Changes,FString& Error);
 bool AdminResetPassword(const FString& User,int64 ExpectedGeneration,uint64 ExpectedRevision,FString& OutPassword,FString& Error);
 bool AdminCreateAccount(const FString& User,const FNXTProfile& Profile,FString& OutPassword,FString& Error);
 bool IsSessionFrozen(const FString& SessionId) const;
 bool IsSessionTradeBlocked(const FString& SessionId) const;
 bool IsSessionLoginAllowed(const FString& SessionId,FString& Error) const;
 static bool ValidateModeration(const FNXTModeration& Moderation,FString& Error);

 // A blank ExpectedFingerprint uses the selected server's automatic public-key
 // challenge. Legacy callers may still supply a pin for an explicit trust check.
 static bool ValidateAuthChallenge(const FNXTAuthChallenge& Challenge,
                                   const FString& ExpectedFingerprint,FString& OutError);
 // KDF work is on a worker thread; callback always executes on the game thread.
 static void BuildClientResponseAsync(const FNXTAuthChallenge& Challenge, const FString& Password,
                                     const FString& ExpectedFingerprint,
                                     TFunction<void(bool, FString, FString)> Completion);
 static bool CanonicalizeUsername(const FString& Input, FString& Output);
 static bool ValidateProfile(const FNXTProfile& Profile, FString& OutError);

private:
 bool IsHost() const;
 bool EnsureIdentity(FString& OutError);
 bool AcquireHostLease(FString& OutError);
 void ReleaseHostLease();
 bool RecoverTradeJournal(FString& OutError,bool bForce=false);
 bool RecoverAdminJournal(FString& OutError);
 bool CommitAdminJournal(UNXTAdminJournalSave* Journal,FString& Error);
 void InvalidateUserAuthentication(const FString& User,bool bEndSession);
 bool RefreshAccountDirectory(FString& Error);
 static bool ValidateEvents(const TArray<FNXTAdminEvent>& Events);
 static bool AccountLoginAllowed(const UNXTAccountSave* Account,FString& Error);
 static bool SnapshotMatchesRecord(const UNXTAccountSave* Account,const FNXTTradeJournalAccount& Record);
 UNXTAccountSave* ReadAccountSnapshot(const FString& User,bool& bExists,FString& OutError,bool* bStorageUnavailable=nullptr);
 UNXTAccountSave* LoadAccount(const FString& User, bool& bExists, FString& OutError);
 FString Slot(const FString& User, int64 Generation) const;
 bool TickPersistence(float DeltaSeconds);
 void QueueDirtySaves();
 void PumpSaveQueue();
 void HarvestSave(bool bWait);
 void RemoveIdleAccount(const FString& User);

 UPROPERTY(Transient) TObjectPtr<UNXTHostIdentitySave> HostIdentity;
 UPROPERTY(Transient) TObjectPtr<UNXTTradeJournalSave> PendingTradeJournal;
 UPROPERTY(Transient) TObjectPtr<UNXTAdminJournalSave> PendingAdminJournal;
 UPROPERTY(Transient) TMap<FString, TObjectPtr<UNXTAccountSave>> Accounts;
 UPROPERTY(Transient) TObjectPtr<UNXTAccountSave> InFlightSnapshot;
 TMap<FString, FString> Sessions;
 TMap<FString, FString> ActiveUsers;
 TMap<FString, FNXTPendingAuth> Pending;
 TMap<FString, uint64> Revisions;
 TMap<FString, uint64> SavedRevisions;
 TArray<FString> SaveQueue;
 FString InFlightUser;
 FString LastPersistenceError;
 uint64 InFlightRevision = 0;
 TFuture<NXTAccountWritePolicy::EOutcome> SaveFuture;
 double LastSaveTime = 0;
 TArray<FString> AccountDirectory;
 bool bAccountDirectoryLoaded=false;
 bool bAdminJournalScanComplete=false;
 bool bAdminJournalUncertain=false;
 bool bTradeJournalScanComplete = false;
 bool bTradeJournalUncertain = false;
 bool bAccountWriteUncertain = false;
 double LastTradeRecoveryAttempt = -1000;
 bool bShuttingDown = false;
 bool bOwnsHostLease = false;
 void* LeaseHandle = nullptr;
 int32 LeaseDescriptor = -1;
 FTSTicker::FDelegateHandle TickHandle;
};
