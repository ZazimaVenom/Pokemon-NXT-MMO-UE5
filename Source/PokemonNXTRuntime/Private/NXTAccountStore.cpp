#include "NXTAccountStore.h"
#include "NXTAccountSave.h"
#include "NXTAccountLimits.h"
#include "NXTAuthCrypto.h"
#include "NXTTradeJournalPolicy.h"
#include "NXTSettings.h"
#include "NXTRankingSubsystem.h"
#include "Misc/DateTime.h"
#include "Async/Async.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PlatformFeatures.h"
#include "SaveGameSystem.h"
#include "UObject/Class.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#elif PLATFORM_UNIX
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace
{
 const TCHAR* HostSlot = TEXT("NXT_HostIdentity_v1");
 const TCHAR* TradeJournalSlot = TEXT("NXT_TradeIntent_v1");
 constexpr int64 MaxTradeJournalBytes = NXTAccountLimits::TradeIntentBytes;
 constexpr int64 MaxAccountBytes = NXTAccountLimits::AccountBytes;
 NXTAccountWritePolicy::ESlotState SlotState(const TCHAR* SlotName)
 {
  ISaveGameSystem* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();
  return System ? NXTAccountWritePolicy::ClassifyExistence(System->DoesSaveGameExistWithResult(SlotName,0))
   : NXTAccountWritePolicy::ESlotState::Unavailable;
 }
 bool SlotSizeAllowed(const FString& SlotName, int64 MaxBytes)
 {
  const int64 Size = IFileManager::Get().FileSize(*(FPaths::ProjectSavedDir()/TEXT("SaveGames")/(SlotName+TEXT(".sav"))));
  return Size <= MaxBytes; // -1 is allowed for a platform-provided save implementation.
 }
 bool AccountBytes(UNXTAccountSave* Account,TArray<uint8>& Out)
 {
  return Account && UGameplayStatics::SaveGameToMemory(Account,Out) && Out.Num() <= MaxAccountBytes;
 }
 NXTAccountWritePolicy::EOutcome SaveAccountBytes(ISaveGameSystem* SaveSystem,const FString& SlotName,const TArray<uint8>& Bytes)
 {
  if (!SaveSystem) return NXTAccountWritePolicy::EOutcome::NotCommitted;
  return NXTAccountWritePolicy::WriteVerified(
   [&]() { return SaveSystem->SaveGame(false,*SlotName,0,Bytes); },
   [&]() { TArray<uint8> Readback; return SaveSystem->LoadGame(false,*SlotName,0,Readback) && Readback==Bytes; },
   [&]() { return NXTAccountWritePolicy::ClassifyExistence(SaveSystem->DoesSaveGameExistWithResult(*SlotName,0))==NXTAccountWritePolicy::ESlotState::Absent; },
   [&]() { return SaveSystem->DeleteGame(false,*SlotName,0); });
 }
 NXTAccountWritePolicy::EOutcome SaveAccountSync(UNXTAccountSave* Account,const FString& SlotName)
 {
  TArray<uint8> Bytes;
  ISaveGameSystem* SaveSystem = IPlatformFeaturesModule::Get().GetSaveGameSystem();
  if (!SaveSystem || !AccountBytes(Account,Bytes)) return NXTAccountWritePolicy::EOutcome::NotCommitted;
  return SaveAccountBytes(SaveSystem,SlotName,Bytes);
 }
 bool SafeIdentifier(const FString& Value, int32 MaxLength)
 {
  if (Value.IsEmpty() || Value.Len() > MaxLength) return false;
  for (TCHAR C : Value) if (!((C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= '0' && C <= '9') || C == '_' || C == '-')) return false;
  return true;
 }
 bool BoundedText(const FString& Value,int32 MaxCharacters,bool AllowNewline=false)
 {
  if (Value.Len()>MaxCharacters) return false;
  for (TCHAR C:Value) if ((C<32 && !(AllowNewline&&(C=='\n'||C=='\r'))) || C==127) return false;
  return true;
 }
 bool ValidPoint(FIntPoint Point) { return Point.X>=0 && Point.Y>=0 && Point.X<=65535 && Point.Y<=65535; }
 bool UniqueIdentifiers(const TArray<FString>& Values,int32 Maximum)
 {
  if (Values.Num()>Maximum) return false; TSet<FString> Seen;
  for (const FString& V:Values) { if (!SafeIdentifier(V,64) || Seen.Contains(V)) return false; Seen.Add(V); }
  return true;
 }
 bool ValidCreature(const FNXTCreature& C)
 {
  if (!SafeIdentifier(C.Species,64) || !SafeIdentifier(C.Variety,16) || !SafeIdentifier(C.Id,64) || (!C.HeldItem.IsEmpty()&&!SafeIdentifier(C.HeldItem,64)) || !BoundedText(C.Status,32) || C.Level < 1 || C.Level > 100 || C.HP < 0 || C.MaxHP < 1 || C.HP > C.MaxHP || C.MaxHP > 10000 || C.Experience < 0 || C.Moves.Num() > 4 || C.PP.Num() != C.Moves.Num() || C.IVs.Num() > 6 || C.EVs.Num() > 6 || C.Nature < 0 || C.Nature > 24 || C.Friendship < 0 || C.Friendship > 255 || C.SleepTurns < 0 || C.SleepTurns > 10 || C.PendingMoves.Num() > 128) return false;
  for (int32 M : C.Moves) if (M < 1 || M > 10000) return false;
  for (int32 P : C.PP) if (P < 0 || P > 100) return false;
  for (int32 V : C.IVs) if (V < 0 || V > 31) return false;
  int32 EVTotal = 0;
  for (int32 V : C.EVs) { if (V < 0 || V > 255) return false; EVTotal += V; }
  if (EVTotal > 510) return false;
  for (int32 M : C.PendingMoves) if (M < 1 || M > 10000) return false;
  if (C.Personality<0 || C.Personality>static_cast<int64>(MAX_uint32) || C.AbilitySlot<0 || C.AbilitySlot>1
   || (!C.PPUps.IsEmpty()&&C.PPUps.Num()!=C.Moves.Num()) || !BoundedText(C.OriginalTrainer,32)
   || (!C.CaptureBall.IsEmpty()&&!SafeIdentifier(C.CaptureBall,64))
   || (!C.HeldSource.IsEmpty()&&C.HeldSource!=TEXT("kanto")&&C.HeldSource!=TEXT("johto"))
   || C.HeldItemId<0 || C.HeldItemId>65535 || !BoundedText(C.HeldMail,512,true)
   || FTCHARToUTF8(*C.HeldMail).Length()>512 || (!C.Condition.IsEmpty()&&C.Condition.Num()!=6)
   || !UniqueIdentifiers(C.EvolutionHistory,877) || !UniqueIdentifiers(C.DeferredEvolutions,877)
   || C.PendingTradeEvolutions.Num()>16 || C.PendingMoveSources.Num()>128 || C.PendingMoveLevels.Num()>128
   || (!C.PendingMoveSources.IsEmpty()&&C.PendingMoveSources.Num()!=C.PendingMoves.Num())
   || (!C.PendingMoveLevels.IsEmpty()&&C.PendingMoveLevels.Num()!=C.PendingMoves.Num())) return false;
  for (int32 V:C.PPUps) if (V<0||V>3) return false;
  for (int32 V:C.Condition) if (V<0||V>255) return false;
  for (const FString& V:C.PendingMoveSources) if (!SafeIdentifier(V,64)) return false;
  for (int32 V:C.PendingMoveLevels) if (V<1||V>100) return false;
  TSet<FString> TradeTokens;
  for (const FString& V:C.PendingTradeEvolutions)
  {
   TArray<FString> Parts; V.ParseIntoArray(Parts,TEXT("|"),false);
   if (Parts.Num()!=3 || !SafeIdentifier(Parts[0],64) || !SafeIdentifier(Parts[1],64)
    || (Parts[2]!=TEXT("trade")&&Parts[2]!=TEXT("tradeItem")) || TradeTokens.Contains(V)) return false;
   TradeTokens.Add(V);
  }
  return true;
 }
}

void UNXTAccountStore::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);
 LastSaveTime = FPlatformTime::Seconds();
 TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&UNXTAccountStore::TickPersistence),1.f);
}
void UNXTAccountStore::Deinitialize()
{
 bShuttingDown = true;
 FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
 HarvestSave(true);
 FlushPendingSaves();
 ReleaseHostLease();
 Pending.Reset(); Sessions.Reset(); ActiveUsers.Reset();
 Super::Deinitialize();
}
bool UNXTAccountStore::IsHost() const
{
 const UWorld* World = GetWorld();
 return World && World->GetNetMode() != NM_Client;
}
bool UNXTAccountStore::CanonicalizeUsername(const FString& Input,FString& Output)
{
 Output = Input.TrimStartAndEnd().ToLower();
 return Output.Len() >= 3 && SafeIdentifier(Output,24) && !Output.StartsWith(TEXT("nxtbot"));
}
bool UNXTAccountStore::ValidateProfile(const FNXTProfile& Profile,FString& OutError)
{
 OutError.Reset();
 if(!UNXTRankingSubsystem::ValidateRivalries(Profile,OutError))return false;
 if (Profile.Appearance!=TEXT("red") && Profile.Appearance!=TEXT("leaf"))
 { OutError=TEXT("Trainer appearance must be red or leaf."); return false; }
 if (Profile.DisplayName.Len() > 32 || !SafeIdentifier(Profile.MapId,64) || Profile.Region.Len() > 32 || Profile.Tile.X < 0 || Profile.Tile.Y < 0 || Profile.Tile.X > 65535 || Profile.Tile.Y > 65535 || Profile.Money < 0 || Profile.Money > 999999999 || Profile.Party.Num() > 6 || Profile.Storage.Num() > 1000 || Profile.Bag.Num() > 1024 || Profile.Badges.Num() > 32 || Profile.Flags.Num() > 32768)
 { OutError = TEXT("Profile exceeds the supported save limits."); return false; }
 TSet<FString> CreatureIds;
 for (const auto* Group:{&Profile.Party,&Profile.Storage}) for (const FNXTCreature& C:*Group)
 { if (C.Id.IsEmpty()||CreatureIds.Contains(C.Id)) { OutError=TEXT("Pokemon identity is missing or duplicated."); return false; } CreatureIds.Add(C.Id); }
 for (const FNXTCreature& C : Profile.Party) if (!ValidCreature(C)) { OutError = TEXT("Party data is invalid."); return false; }
 for (const FNXTCreature& C : Profile.Storage) if (!ValidCreature(C)) { OutError = TEXT("Storage data is invalid."); return false; }
 for (const auto& Pair : Profile.Bag) if (!SafeIdentifier(Pair.Key,64) || Pair.Value < 0 || Pair.Value > 999) { OutError = TEXT("Bag data is invalid."); return false; }
 for (const FString& Flag : Profile.Flags) if (Flag.IsEmpty() || Flag.Len() > 128) { OutError = TEXT("Story data exceeds its save limits."); return false; }
 for (const FString& Badge : Profile.Badges) if (!SafeIdentifier(Badge,64)) { OutError = TEXT("Badge data is invalid."); return false; }
 if (Profile.HeldReserve.Num()>2048 || Profile.MailArchive.Num()>1024 || Profile.FieldCounters.Num()>4096 || Profile.FieldObjects.Num()>2048
  || Profile.ReturnMaps.Num()>32 || Profile.ReturnMaps.Num()!=Profile.ReturnInsideMaps.Num() || Profile.ReturnMaps.Num()!=Profile.ReturnTiles.Num()
  || Profile.LastCenterReturnMaps.Num()>32 || Profile.LastCenterReturnMaps.Num()!=Profile.LastCenterReturnInsideMaps.Num() || Profile.LastCenterReturnMaps.Num()!=Profile.LastCenterReturnTiles.Num()
  || !SafeIdentifier(Profile.LastCenterMap,64) || !ValidPoint(Profile.LastCenterTile)
  || (!Profile.SafariReturnMap.IsEmpty()&&!SafeIdentifier(Profile.SafariReturnMap,64)) || !ValidPoint(Profile.SafariReturnTile)
  || Profile.SafariBalls<0 || Profile.SafariBalls>30 || Profile.SafariSteps<0 || Profile.SafariSteps>600
  || Profile.RepelSteps<0 || Profile.RepelSteps>250 || Profile.Coins<0 || Profile.Coins>9999
  || Profile.CompetitiveRating<0 || Profile.CompetitiveRating>10000 || Profile.CompetitiveWins<0 || Profile.CompetitiveLosses<0
  || Profile.SurfPartner.Len()>64 || (Profile.bSurf&&Profile.bBicycle))
 { OutError=TEXT("Field, item-reserve or travel data exceeds its save limits."); return false; }
 if (Profile.bSurf)
 { bool Found=false; for (const auto& C:Profile.Party) Found|=C.Id==Profile.SurfPartner; if (!Found) { OutError=TEXT("Surf partner is not in the owned party."); return false; } }
 for (int32 I=0;I<Profile.ReturnMaps.Num();++I)
  if (!SafeIdentifier(Profile.ReturnMaps[I],64)||!SafeIdentifier(Profile.ReturnInsideMaps[I],64)||!ValidPoint(Profile.ReturnTiles[I])) { OutError=TEXT("Interior return data is invalid."); return false; }
 for (int32 I=0;I<Profile.LastCenterReturnMaps.Num();++I)
  if (!SafeIdentifier(Profile.LastCenterReturnMaps[I],64)||!SafeIdentifier(Profile.LastCenterReturnInsideMaps[I],64)||!ValidPoint(Profile.LastCenterReturnTiles[I])) { OutError=TEXT("Healing-center return data is invalid."); return false; }
 for (const auto& Entry:Profile.FieldCounters)
  if (Entry.Key.IsEmpty()||!BoundedText(Entry.Key,96)||Entry.Value<0||Entry.Value>1000000000) { OutError=TEXT("Field counters are invalid."); return false; }
 for (const auto& Entry:Profile.FieldObjects)
  if (Entry.Key.IsEmpty()||!BoundedText(Entry.Key,96)||!ValidPoint(Entry.Value)) { OutError=TEXT("Field-object positions are invalid."); return false; }
 for (const auto& Entry:Profile.HeldReserve)
 {
  FString Source,Id; if (!Entry.Key.Split(TEXT(":"),&Source,&Id)||(Source!=TEXT("kanto")&&Source!=TEXT("johto"))
   || Id.IsEmpty()||Id.Len()>5||!Id.IsNumeric()||FCString::Atoi(*Id)<1||FCString::Atoi(*Id)>65535||Entry.Value<0||Entry.Value>999)
  { OutError=TEXT("Held-item reserve data is invalid."); return false; }
  for (TCHAR Digit:Id) if (Digit<'0'||Digit>'9') { OutError=TEXT("Held-item reserve identity is invalid."); return false; }
 }
 for (const FString& Mail:Profile.MailArchive)
 {
  FString Key,Message; if (!Mail.Split(TEXT("|"),&Key,&Message)||!SafeIdentifier(Key,64)||!BoundedText(Message,144,true))
  { OutError=TEXT("Stored mail exceeds its save limits."); return false; }
 }
 return true;
}
FString UNXTAccountStore::Slot(const FString& User,int64 Generation) const
{
 return TEXT("NXT_Account_") + NXTAuthCrypto::SHA256Hex(User) + FString::Printf(TEXT("_%d"),int32(Generation & 1));
}
bool UNXTAccountStore::AcquireHostLease(FString& OutError)
{
 if (bOwnsHostLease) return true;
 const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("SaveGames"));
 if (!IFileManager::Get().MakeDirectory(*Directory,true)) { OutError = TEXT("The host save folder is not writable."); return false; }
 const FString LeasePath = Directory/TEXT("NXT_Host.lock");
#if PLATFORM_WINDOWS
 HANDLE Handle = ::CreateFileW(*LeasePath,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if (Handle != INVALID_HANDLE_VALUE) { LeaseHandle = Handle; bOwnsHostLease = true; }
#elif PLATFORM_UNIX
 FTCHARToUTF8 Path(*LeasePath);
 const int FD = ::open(Path.Get(),O_CREAT|O_RDWR,0600);
 if (FD >= 0)
 {
  if (::flock(FD,LOCK_EX|LOCK_NB) == 0) { LeaseDescriptor = FD; bOwnsHostLease = true; }
  else ::close(FD);
 }
#endif
 if (!bOwnsHostLease) OutError = TEXT("Another host is using this save folder, or the folder is not writable. Close that host or use a separate Saved folder.");
 return bOwnsHostLease;
}
void UNXTAccountStore::ReleaseHostLease()
{
#if PLATFORM_WINDOWS
 if (LeaseHandle) { ::CloseHandle(static_cast<HANDLE>(LeaseHandle)); LeaseHandle = nullptr; }
#elif PLATFORM_UNIX
 if (LeaseDescriptor >= 0) { ::flock(LeaseDescriptor,LOCK_UN); ::close(LeaseDescriptor); LeaseDescriptor = -1; }
#endif
 bOwnsHostLease = false;
}
bool UNXTAccountStore::EnsureIdentity(FString& OutError)
{
 if (!IsHost()) { OutError = TEXT("Only the host can access account saves."); return false; }
 if (!AcquireHostLease(OutError)) return false;
 if (!RecoverTradeJournal(OutError)) return false;
 if (HostIdentity) return true;
 const auto IdentityState=SlotState(HostSlot);
 if (IdentityState==NXTAccountWritePolicy::ESlotState::Unavailable)
 { OutError=TEXT("The host identity save status could not be read. No identity was created or replaced; check host storage and retry."); return false; }
 if (IdentityState==NXTAccountWritePolicy::ESlotState::Present)
 {
  if (SlotSizeAllowed(HostSlot,32768)) HostIdentity = Cast<UNXTHostIdentitySave>(UGameplayStatics::LoadGameFromSlot(HostSlot,0));
  FString Fingerprint;
  if (!HostIdentity || HostIdentity->Schema != 1 || !NXTAuthCrypto::ValidateKeyPair(HostIdentity->PrivateKeyPEM,HostIdentity->PublicKeyPEM) || !NXTAuthCrypto::PublicFingerprint(HostIdentity->PublicKeyPEM,Fingerprint) || Fingerprint != HostIdentity->Fingerprint)
  { HostIdentity = nullptr; OutError = TEXT("The host identity save is damaged. Restore its backup; it has not been overwritten."); return false; }
  return true;
 }
 HostIdentity = Cast<UNXTHostIdentitySave>(UGameplayStatics::CreateSaveGameObject(UNXTHostIdentitySave::StaticClass()));
 if (!HostIdentity || !NXTAuthCrypto::GenerateHostKey(HostIdentity->PrivateKeyPEM,HostIdentity->PublicKeyPEM,HostIdentity->Fingerprint) || !UGameplayStatics::SaveGameToSlot(HostIdentity,HostSlot,0))
 { HostIdentity = nullptr; OutError = TEXT("Unable to create the host identity save."); return false; }
 return true;
}
bool UNXTAccountStore::PrepareHostStorage(FString& OutError)
{
 OutError.Reset();
 if(bShuttingDown){OutError=TEXT("The account host is shutting down.");return false;}
 return EnsureIdentity(OutError);
}
FString UNXTAccountStore::GetHostFingerprint(FString& OutError)
{
 OutError.Reset(); return EnsureIdentity(OutError) ? HostIdentity->Fingerprint : FString();
}
FString UNXTAccountStore::GetHostPublicKey(FString& OutError)
{
 OutError.Reset(); return EnsureIdentity(OutError) ? HostIdentity->PublicKeyPEM : FString();
}
bool UNXTAccountStore::OpenTransportEnvelope(const FString& Envelope,TArray<uint8>& OutPlain,FString& OutError)
{
 OutError.Reset();
 if (!EnsureIdentity(OutError)) return false;
 if (!NXTAuthCrypto::Decrypt(HostIdentity->PrivateKeyPEM,Envelope,OutPlain) || OutPlain.Num()!=98 || OutPlain[0]!=1 || OutPlain[1]!=2)
 { NXTAuthCrypto::Wipe(OutPlain); OutError=TEXT("Invalid encrypted connection token."); return false; }
 return true;
}
UNXTAccountSave* UNXTAccountStore::ReadAccountSnapshot(const FString& User,bool& bExists,FString& OutError,bool* bStorageUnavailable)
{
 bExists = false; OutError.Reset();
 if (bStorageUnavailable) *bStorageUnavailable=false;
 // A GameInstance can leave its listen world before final flush completes. The
 // private reader's authority is the acquired host lease; public entry points
 // still require IsHost, and no remote client's profile selects a disk slot.
 if (!bOwnsHostLease) { OutError = TEXT("Account storage is not locked by this host."); return nullptr; }
 UNXTAccountSave* Best = nullptr;
 for (int64 Index = 0; Index < 2; ++Index)
 {
  const FString SlotName = Slot(User,Index);
  const auto State=SlotState(*SlotName);
  if (State==NXTAccountWritePolicy::ESlotState::Absent) continue;
  bExists = true;
  if (State==NXTAccountWritePolicy::ESlotState::Unavailable)
  {
   // The unobservable slot may be newer than the readable alternate. Neither
   // registration nor journal recovery may replace it based on an older view.
   if (bStorageUnavailable) *bStorageUnavailable=true;
   OutError=TEXT("An account snapshot status could not be read. No account was created or reset; check host storage and retry."); return nullptr;
  }
  if (!SlotSizeAllowed(SlotName,MaxAccountBytes)) continue;
  UNXTAccountSave* Loaded = Cast<UNXTAccountSave>(UGameplayStatics::LoadGameFromSlot(SlotName,0));
  TArray<uint8> Salt, Verifier; FString Validation;
  if (!Loaded || Loaded->Schema != 1 || Loaded->Generation < 1 || Loaded->Generation > MAX_int64-100 || Loaded->CanonicalUser != User || Loaded->Iterations != NXTAuthCrypto::KdfIterations || !NXTAuthCrypto::Unhex(Loaded->SaltHex,32,Salt) || !NXTAuthCrypto::Unhex(Loaded->VerifierHex,32,Verifier) || !ValidateProfile(Loaded->Profile,Validation) || !ValidateModeration(Loaded->Moderation,Validation) || !ValidateEvents(Loaded->Warnings) || !ValidateEvents(Loaded->AdminEvents) || !ValidateEvents(Loaded->TradeEvents)) continue;
  NXTAuthCrypto::Wipe(Verifier);
  if (!Best || Loaded->Generation > Best->Generation) Best = Loaded;
 }
 if (!Best && bExists) OutError = TEXT("Account save is unavailable or damaged; the host must restore it. No data was reset.");
 return Best;
}
UNXTAccountSave* UNXTAccountStore::LoadAccount(const FString& User,bool& bExists,FString& OutError)
{
 bExists=false; OutError.Reset();
 if (!IsHost() || !RecoverTradeJournal(OutError)) return nullptr;
 if (const auto* Found=Accounts.Find(User)) { bExists=true; return Found->Get(); }
 UNXTAccountSave* Account=ReadAccountSnapshot(User,bExists,OutError);
 if (Account) { Accounts.Add(User,Account); Revisions.Add(User,0); SavedRevisions.Add(User,0); }
 return Account;
}
bool UNXTAccountStore::RecoverTradeJournal(FString& OutError,bool bForce)
{
 OutError.Reset();
 if (!bOwnsHostLease) { OutError=TEXT("Host account storage is not locked for writing."); return false; }
 if (bAccountWriteUncertain)
 { OutError=TEXT("Account writes and sign-ins are stopped because a save outcome could not be confirmed. Preserve the save folder and inspect the host log before restarting."); return false; }
 if (bTradeJournalUncertain)
 { OutError=TEXT("Account writes are stopped because a trade journal needs host recovery. Preserve the save folder and inspect the host log."); return false; }
 if (!RecoverAdminJournal(OutError)) return false;
 if (!bTradeJournalScanComplete)
 {
  const auto JournalState=SlotState(TradeJournalSlot);
  if (JournalState==NXTAccountWritePolicy::ESlotState::Unavailable)
  { LastPersistenceError=OutError=TEXT("The trade recovery journal status could not be read. Account writes and sign-ins are paused until host storage can be checked."); return false; }
  if (JournalState==NXTAccountWritePolicy::ESlotState::Present)
  {
   if (SlotSizeAllowed(TradeJournalSlot,MaxTradeJournalBytes)) PendingTradeJournal=Cast<UNXTTradeJournalSave>(UGameplayStatics::LoadGameFromSlot(TradeJournalSlot,0));
   if (!PendingTradeJournal)
   { bTradeJournalUncertain=true; LastPersistenceError=OutError=TEXT("The trade recovery journal is damaged. Account writes and sign-ins are stopped; restore the complete save folder together."); return false; }
  }
  bTradeJournalScanComplete=true;
 }
 if (!PendingTradeJournal) return true;
 const double Now=FPlatformTime::Seconds();
 if (!bForce && Now-LastTradeRecoveryAttempt<1)
 { OutError=TEXT("A committed trade is waiting for host storage recovery. Please wait."); return false; }
 LastTradeRecoveryAttempt=Now;
 FGuid Transaction;
 auto ValidRecord=[](const FNXTTradeJournalAccount& R)
 {
  FString User,Error; TArray<uint8> Salt,Verifier;
  const bool Valid=UNXTAccountStore::CanonicalizeUsername(R.CanonicalUser,User) && User==R.CanonicalUser
   && R.BeforeGeneration>=1 && R.BeforeGeneration<MAX_int64-100 && R.AfterGeneration==R.BeforeGeneration+1
   && R.Iterations==NXTAuthCrypto::KdfIterations && NXTAuthCrypto::Unhex(R.SaltHex,32,Salt)
   && NXTAuthCrypto::Unhex(R.VerifierHex,32,Verifier) && UNXTAccountStore::ValidateProfile(R.Profile,Error)
   && UNXTAccountStore::ValidateModeration(R.Moderation,Error) && ValidateEvents(R.Warnings) && ValidateEvents(R.AdminEvents) && ValidateEvents(R.TradeEvents);
  NXTAuthCrypto::Wipe(Verifier); return Valid;
 };
 if (PendingTradeJournal->Schema!=1 || !FGuid::ParseExact(PendingTradeJournal->TransactionId,EGuidFormats::Digits,Transaction)
  || PendingTradeJournal->AccountA.CanonicalUser==PendingTradeJournal->AccountB.CanonicalUser
  || !ValidRecord(PendingTradeJournal->AccountA) || !ValidRecord(PendingTradeJournal->AccountB))
 { bTradeJournalUncertain=true; LastPersistenceError=OutError=TEXT("The trade recovery journal failed validation. Account writes are stopped; no snapshots were overwritten."); return false; }
 const FNXTTradeJournalAccount* Records[2]={&PendingTradeJournal->AccountA,&PendingTradeJournal->AccountB};
 // Validate BOTH current snapshots before writing either side. A newer or
 // unrelated generation means this journal cannot safely overwrite the host.
 for (const FNXTTradeJournalAccount* R:Records)
 {
  bool Exists=false,StorageUnavailable=false; FString ReadError;
  UNXTAccountSave* Current=ReadAccountSnapshot(R->CanonicalUser,Exists,ReadError,&StorageUnavailable);
  if (StorageUnavailable) { LastPersistenceError=OutError=ReadError; return false; }
  if (!Current) continue; // The committed journal is also a complete recovery copy.
  if (Current->Generation>R->AfterGeneration || Current->SaltHex!=R->SaltHex || Current->VerifierHex!=R->VerifierHex
   || (Current->Generation==R->AfterGeneration && !SnapshotMatchesRecord(Current,*R)))
  { bTradeJournalUncertain=true; LastPersistenceError=OutError=TEXT("Trade recovery conflicts with a newer or different account snapshot. Account writes are stopped; restore the matching save set."); return false; }
 }
 TArray<uint8> Desired[2];
 ISaveGameSystem* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();
 if (!System) { LastPersistenceError=OutError=TEXT("Trade committed; native storage is unavailable."); return false; }
 for (int32 Owner=0;Owner<2;++Owner)
 {
  const FNXTTradeJournalAccount* R=Records[Owner];
  UNXTAccountSave* Snapshot=Cast<UNXTAccountSave>(UGameplayStatics::CreateSaveGameObject(UNXTAccountSave::StaticClass()));
  Snapshot->CanonicalUser=R->CanonicalUser; Snapshot->Generation=R->AfterGeneration; Snapshot->SaltHex=R->SaltHex;
  Snapshot->VerifierHex=R->VerifierHex; Snapshot->Iterations=R->Iterations; Snapshot->Profile=R->Profile;
  Snapshot->Moderation=R->Moderation;Snapshot->Warnings=R->Warnings;Snapshot->AdminEvents=R->AdminEvents;Snapshot->TradeEvents=R->TradeEvents;
  if (!AccountBytes(Snapshot,Desired[Owner]))
  { LastPersistenceError=OutError=TEXT("Trade committed; account serialization is waiting for host recovery."); return false; }
 }
 // BOTH slots of BOTH owners cross the ownership boundary before intent removal.
 // The same ordering is exercised by the portable fault-injection tests.
 const auto Completion=NXTTradeJournalPolicy::CompleteIntent([&](int Owner,int Parity)
 {
  const FString Target=Slot(Records[Owner]->CanonicalUser,Parity);
  if (!System->SaveGame(false,*Target,0,Desired[Owner])) return false;
  TArray<uint8> Verified;
  return System->LoadGame(false,*Target,0,Verified) && Verified==Desired[Owner];
 },[&]() { return UGameplayStatics::DeleteGameInSlot(TradeJournalSlot,0); });
 if (Completion!=NXTTradeJournalPolicy::ECompletion::Complete)
 {
  LastPersistenceError=OutError=Completion==NXTTradeJournalPolicy::ECompletion::SnapshotWriteFailed
   ? TEXT("Trade committed; the host is waiting for disk recovery before either trainer can continue.")
   : TEXT("Trade committed; the host could not clear its recovery journal. Account actions are paused.");
  return false;
 }
 for (const FNXTTradeJournalAccount* R:Records)
 {
  if (auto* Existing=Accounts.Find(R->CanonicalUser))
  { (*Existing)->Generation=R->AfterGeneration; (*Existing)->Profile=R->Profile;(*Existing)->Moderation=R->Moderation;(*Existing)->Warnings=R->Warnings;(*Existing)->AdminEvents=R->AdminEvents;(*Existing)->TradeEvents=R->TradeEvents; SavedRevisions.Add(R->CanonicalUser,Revisions.FindRef(R->CanonicalUser)); }
  OnProfileCommitted.Broadcast(R->CanonicalUser,R->Profile,R->AfterGeneration);
 }
 PendingTradeJournal=nullptr; LastPersistenceError.Reset(); return true;
}
bool UNXTAccountStore::CommitProfilesAtomically(const FString& SessionA,const FNXTProfile& ProfileA,
 const FString& SessionB,const FNXTProfile& ProfileB,FString& OutError)
{
 OutError.Reset();
 if (!IsHost() || bShuttingDown || !EnsureIdentity(OutError)) { if (OutError.IsEmpty()) OutError=TEXT("The account host is unavailable."); return false; }
 const FString* A=Sessions.Find(SessionA); const FString* B=Sessions.Find(SessionB);
 if (!A || !B || *A==*B || !Accounts.Contains(*A) || !Accounts.Contains(*B))
 { OutError=TEXT("Both different trainers must still be signed in to complete this trade."); return false; }
 const FString UserA=*A,UserB=*B;
 if (!ValidateProfile(ProfileA,OutError) || !ValidateProfile(ProfileB,OutError)) return false;
 if (ProfileA.Party.IsEmpty() || ProfileB.Party.IsEmpty()) { OutError=TEXT("Both trainers must retain a party Pokemon."); return false; }
 HarvestSave(true); // Never overlap the transaction with a background account write.
 if (!RecoverTradeJournal(OutError)) return false;
 UNXTAccountSave* CurrentA=Accounts[UserA]; UNXTAccountSave* CurrentB=Accounts[UserB];
 if (CurrentA->Moderation.bTradeBlocked || CurrentB->Moderation.bTradeBlocked || CurrentA->Moderation.bFrozen || CurrentB->Moderation.bFrozen
  || !AccountLoginAllowed(CurrentA,OutError) || !AccountLoginAllowed(CurrentB,OutError))
 { if(OutError.IsEmpty())OutError=TEXT("An account is restricted from trading.");return false; }
 if (ProfileA.DisplayName!=CurrentA->Profile.DisplayName || ProfileB.DisplayName!=CurrentB->Profile.DisplayName)
 { OutError=TEXT("Trade cannot change account identity."); return false; }
 auto CollectIds=[](const FNXTProfile& P,TSet<FString>& Ids)
 {
  for (const auto* Group:{&P.Party,&P.Storage}) for (const FNXTCreature& Creature:*Group)
  { if (Creature.Id.IsEmpty() || Ids.Contains(Creature.Id)) return false; Ids.Add(Creature.Id); }
  return true;
 };
 TSet<FString> BeforeIds,AfterIds;
 if (!CollectIds(CurrentA->Profile,BeforeIds) || !CollectIds(CurrentB->Profile,BeforeIds)
  || !CollectIds(ProfileA,AfterIds) || !CollectIds(ProfileB,AfterIds) || BeforeIds.Num()!=AfterIds.Num())
 { OutError=TEXT("Trade Pokemon identities are inconsistent; no trade was committed."); return false; }
 for (const FString& Id:BeforeIds) if (!AfterIds.Contains(Id)) { OutError=TEXT("Trade cannot create or remove Pokemon identities."); return false; }
 UNXTTradeJournalSave* Journal=Cast<UNXTTradeJournalSave>(UGameplayStatics::CreateSaveGameObject(UNXTTradeJournalSave::StaticClass()));
 Journal->TransactionId=FGuid::NewGuid().ToString(EGuidFormats::Digits);
 auto Fill=[](FNXTTradeJournalAccount& R,const UNXTAccountSave* Current,const FNXTProfile& Profile)
 {
  R.CanonicalUser=Current->CanonicalUser; R.BeforeGeneration=Current->Generation; R.AfterGeneration=Current->Generation+1;
  R.SaltHex=Current->SaltHex; R.VerifierHex=Current->VerifierHex; R.Iterations=Current->Iterations; R.Profile=Profile;
  R.Moderation=Current->Moderation;R.Warnings=Current->Warnings;R.AdminEvents=Current->AdminEvents;R.TradeEvents=Current->TradeEvents;
 };
 Fill(Journal->AccountA,CurrentA,ProfileA); Fill(Journal->AccountB,CurrentB,ProfileB);
 for(auto* R:{&Journal->AccountA,&Journal->AccountB})
 { FNXTAdminEvent Event;Event.UnixSeconds=FDateTime::UtcNow().ToUnixTimestamp();Event.Generation=R->AfterGeneration;Event.Command=TEXT("trade");
   Event.Detail=TEXT("Transaction ")+Journal->TransactionId+TEXT(" with ")+(R==&Journal->AccountA?UserB:UserA);
   R->TradeEvents.Add(MoveTemp(Event));if(R->TradeEvents.Num()>100)R->TradeEvents.RemoveAt(0,R->TradeEvents.Num()-100); }
 // Check each account's normal cap as well as the combined journal cap.
 UNXTAccountSave* Check=DuplicateObject<UNXTAccountSave>(CurrentA,this); Check->Profile=ProfileA;Check->TradeEvents=Journal->AccountA.TradeEvents; TArray<uint8> CheckBytes;
 if (!AccountBytes(Check,CheckBytes)) { OutError=TEXT("First account exceeds the save limit."); return false; }
 Check=DuplicateObject<UNXTAccountSave>(CurrentB,this); Check->Profile=ProfileB;Check->TradeEvents=Journal->AccountB.TradeEvents;
 if (!AccountBytes(Check,CheckBytes)) { OutError=TEXT("Second account exceeds the save limit."); return false; }
 TArray<uint8> Bytes;
 if (!UGameplayStatics::SaveGameToMemory(Journal,Bytes) || Bytes.Num()>MaxTradeJournalBytes)
 { OutError=TEXT("The trade recovery snapshot exceeds its bounded save limit."); return false; }
 ISaveGameSystem* SaveSystem=IPlatformFeaturesModule::Get().GetSaveGameSystem();
 if (!SaveSystem) { OutError=TEXT("Native save storage is unavailable."); return false; }
 bool WriteReportedSuccess=false;
 const auto IntentOutcome=NXTAccountWritePolicy::WriteVerified(
  [&]() { WriteReportedSuccess=SaveSystem->SaveGame(false,TradeJournalSlot,0,Bytes); return WriteReportedSuccess; },
  [&]() { TArray<uint8> Observed; return SaveSystem->LoadGame(false,TradeJournalSlot,0,Observed) && Observed==Bytes; },
  [&]() { return NXTAccountWritePolicy::ClassifyExistence(SaveSystem->DoesSaveGameExistWithResult(TradeJournalSlot,0))==NXTAccountWritePolicy::ESlotState::Absent; },
  [&]() { return SaveSystem->DeleteGame(false,TradeJournalSlot,0); });
 if (IntentOutcome!=NXTAccountWritePolicy::EOutcome::Committed)
 {
  if (IntentOutcome==NXTAccountWritePolicy::EOutcome::Uncertain)
  {
   bTradeJournalUncertain=true;
   LastPersistenceError=OutError=TEXT("The trade outcome could not be confirmed. Account writes are stopped; the host must recover its save folder before either trainer continues.");
  }
  else OutError=TEXT("The host could not save the trade intent. No trade was committed.");
  return false;
 }
 if (!WriteReportedSuccess) { UE_LOG(LogTemp,Warning,TEXT("Pokemon NXT: trade journal write reported failure, but complete intent bytes were recovered and verified; treating the intent as committed.")); }
 // Commit point: the complete two-account intent is present and byte-verified.
 PendingTradeJournal=Journal; bTradeJournalScanComplete=true;
 CurrentA->Profile=ProfileA; CurrentB->Profile=ProfileB;CurrentA->TradeEvents=Journal->AccountA.TradeEvents;CurrentB->TradeEvents=Journal->AccountB.TradeEvents;
 SavedRevisions.Add(UserA,++Revisions.FindOrAdd(UserA)); SavedRevisions.Add(UserB,++Revisions.FindOrAdd(UserB));
 SaveQueue.Remove(UserA); SaveQueue.Remove(UserB);
 if (!RecoverTradeJournal(OutError,true)) return true;
 OutError.Reset(); return true;
}
bool UNXTAccountStore::BeginAuthentication(const FString& SessionId,const FString& Username,bool bRegister,FNXTAuthChallenge& OutChallenge,FString& OutError)
{
 OutError.Reset(); OutChallenge = FNXTAuthChallenge();
 if (!IsHost() || bShuttingDown || SessionId.IsEmpty() || SessionId.Len() > 128) { OutError = TEXT("Authentication is unavailable."); return false; }
 if (Sessions.Contains(SessionId)) { OutError = TEXT("This connection is already signed in."); return false; }
 const double Now = FPlatformTime::Seconds();
 if (Pending.Num() >= 512) { OutError = TEXT("Host pending sign-in limit reached. Please retry shortly."); return false; }
 FString User;
 if (!CanonicalizeUsername(Username,User)) { OutError = TEXT("Use 3–24 letters, numbers, underscores or hyphens. Names starting with NXTBot are reserved."); return false; }
 if (!Accounts.Contains(User) && Accounts.Num() >= FMath::Max(128,FMath::Clamp(GetDefault<UNXTSettings>()->PlayerCap,1,100)+64)) { OutError = TEXT("The host is waiting for pending account saves. Try again shortly."); return false; }
 if (bRegister && !GetDefault<UNXTSettings>()->bAllowRegistration) { OutError = TEXT("Account creation is disabled on this host."); return false; }
 if (!EnsureIdentity(OutError)) return false;
 bool bExists = false; UNXTAccountSave* Account = LoadAccount(User,bExists,OutError);
 if (!OutError.IsEmpty()) return false;
 if (Account && !AccountLoginAllowed(Account,OutError)) { RemoveIdleAccount(User);return false; }
 if (bRegister && bExists) { OutError = TEXT("That account name is unavailable."); RemoveIdleAccount(User); return false; }
 TArray<uint8> Nonce, Salt;
 if (!NXTAuthCrypto::RandomBytes(32,Nonce) || !NXTAuthCrypto::RandomBytes(32,Salt)) { OutError = TEXT("Secure authentication is unavailable."); return false; }
 FNXTPendingAuth Attempt;
 Attempt.Challenge.User = User;
 Attempt.Challenge.SaltHex = Account ? Account->SaltHex : NXTAuthCrypto::Hex(Salt);
 Attempt.Challenge.NonceHex = NXTAuthCrypto::Hex(Nonce);
 Attempt.Challenge.PublicKeyPEM = HostIdentity->PublicKeyPEM;
 Attempt.Challenge.Fingerprint = HostIdentity->Fingerprint;
 Attempt.Challenge.bRegister = bRegister;
 Attempt.ExpiresAt = Now + FMath::Clamp(GetDefault<UNXTSettings>()->LoginTimeoutSeconds,10.f,120.f);
 OutChallenge = Attempt.Challenge;
 Pending.Add(SessionId,MoveTemp(Attempt));
 RemoveIdleAccount(User);
 return true;
}
bool UNXTAccountStore::CompleteAuthentication(const FString& SessionId,const FString& ResponseBase64,FNXTProfile& OutProfile,FString& OutError)
{
 OutError = TEXT("Sign-in failed or expired. Please try again.");
 if (!IsHost() || bShuttingDown || !HostIdentity || Sessions.Contains(SessionId)) return false;
 if (!RecoverTradeJournal(OutError)) return false;
 OutError = TEXT("Sign-in failed or expired. Please try again.");
 FNXTPendingAuth Attempt;
 if (!Pending.RemoveAndCopyValue(SessionId,Attempt) || Attempt.ExpiresAt < FPlatformTime::Seconds()) return false;
 TArray<uint8> Plain, ExpectedNonce, ExpectedUser, Nonce, UserHash, Credential;
 ON_SCOPE_EXIT { NXTAuthCrypto::Wipe(Plain); NXTAuthCrypto::Wipe(Credential); };
 if (!NXTAuthCrypto::Decrypt(HostIdentity->PrivateKeyPEM,ResponseBase64,Plain) || Plain.Num() != 98 || Plain[0] != 1 || Plain[1] != uint8(Attempt.Challenge.bRegister ? 1 : 0)) return false;
 Nonce.Append(Plain.GetData()+2,32); UserHash.Append(Plain.GetData()+34,32); Credential.Append(Plain.GetData()+66,32);
 if (!NXTAuthCrypto::Unhex(Attempt.Challenge.NonceHex,32,ExpectedNonce) || !NXTAuthCrypto::Unhex(NXTAuthCrypto::SHA256Hex(Attempt.Challenge.User),32,ExpectedUser) || !NXTAuthCrypto::Equal(Nonce,ExpectedNonce) || !NXTAuthCrypto::Equal(UserHash,ExpectedUser)) return false;
 bool bExists = false; FString LoadError;
 UNXTAccountSave* Account = LoadAccount(Attempt.Challenge.User,bExists,LoadError);
 if (!LoadError.IsEmpty()) { OutError = LoadError; return false; }
 if (Account && !AccountLoginAllowed(Account,OutError)) {RemoveIdleAccount(Attempt.Challenge.User);return false;}
 if (Attempt.Challenge.bRegister)
 {
  if (bExists || !GetDefault<UNXTSettings>()->bAllowRegistration) { RemoveIdleAccount(Attempt.Challenge.User); return false; }
  Account = Cast<UNXTAccountSave>(UGameplayStatics::CreateSaveGameObject(UNXTAccountSave::StaticClass()));
  if (!Account) return false;
  Account->CanonicalUser = Attempt.Challenge.User; Account->SaltHex = Attempt.Challenge.SaltHex;
  Account->VerifierHex = NXTAuthCrypto::Hex(Credential); Account->Generation = 1;
  Account->Profile.DisplayName = Attempt.Challenge.User;
  const auto Outcome=SaveAccountSync(Account,Slot(Account->CanonicalUser,Account->Generation));
  if (Outcome!=NXTAccountWritePolicy::EOutcome::Committed)
  {
   bAccountWriteUncertain=Outcome==NXTAccountWritePolicy::EOutcome::Uncertain;
   LastPersistenceError=OutError=bAccountWriteUncertain
    ? TEXT("The account creation outcome could not be confirmed. Host account writes and sign-ins are stopped; preserve the save folder for recovery.")
    : TEXT("The host could not save the new account. Account creation was not completed.");
   if (bAccountWriteUncertain) { UE_LOG(LogTemp,Error,TEXT("Pokemon NXT: account registration save outcome is uncertain; account writes stopped.")); }
   return false;
  }
  Accounts.Add(Account->CanonicalUser,Account); Revisions.Add(Account->CanonicalUser,0); SavedRevisions.Add(Account->CanonicalUser,0);
  bAccountDirectoryLoaded=false;OnProfileCommitted.Broadcast(Account->CanonicalUser,Account->Profile,Account->Generation);
 }
 else
 {
  if (!Account) return false;
  TArray<uint8> Verifier, ExpectedProof;
  ON_SCOPE_EXIT { NXTAuthCrypto::Wipe(Verifier); NXTAuthCrypto::Wipe(ExpectedProof); };
  if (!NXTAuthCrypto::Unhex(Account->VerifierHex,32,Verifier) || !NXTAuthCrypto::Proof(Verifier,Attempt.Challenge.User,Attempt.Challenge.SaltHex,Attempt.Challenge.NonceHex,ExpectedProof) || !NXTAuthCrypto::Equal(ExpectedProof,Credential))
  { RemoveIdleAccount(Attempt.Challenge.User); return false; }
 }
 if (ActiveUsers.Contains(Account->CanonicalUser)) { OutError = TEXT("That account is already signed in."); return false; }
 Sessions.Add(SessionId,Account->CanonicalUser); ActiveUsers.Add(Account->CanonicalUser,SessionId);
 OutProfile = Account->Profile; OutError.Reset(); return true;
}
bool UNXTAccountStore::GetProfile(const FString& SessionId,FNXTProfile& OutProfile) const
{
 if (!IsHost()) return false;
 const FString* User = Sessions.Find(SessionId); if (!User) return false;
 const auto* Account = Accounts.Find(*User); if (!Account || !Account->Get()) return false;
 FString ControlError;if(!AccountLoginAllowed(Account->Get(),ControlError))return false;
 OutProfile = (*Account)->Profile; return true;
}
bool UNXTAccountStore::MarkProfileDirty(const FString& SessionId,const FNXTProfile& Profile,FString& OutError)
{
 OutError.Reset();
 if (!IsHost() || bShuttingDown) { OutError = TEXT("The host is unavailable."); return false; }
 if (!RecoverTradeJournal(OutError)) return false;
 const FString* User = Sessions.Find(SessionId);
 if (!User || !Accounts.Contains(*User)) { OutError = TEXT("Sign in before changing account data."); return false; }
 if (!ValidateProfile(Profile,OutError) || !IsSessionLoginAllowed(SessionId,OutError)) return false;
 Accounts[*User]->Profile = Profile; ++Revisions.FindOrAdd(*User); return true;
}
bool UNXTAccountStore::UpdateProfile(const FString& SessionId,const FNXTProfile& Profile,FString& OutError)
{
 OutError.Reset();
 if (!IsHost() || bShuttingDown) { OutError = TEXT("The host is unavailable."); return false; }
 if (!RecoverTradeJournal(OutError)) return false;
 const FString* User = Sessions.Find(SessionId);
 if (!User || !Accounts.Contains(*User)) { OutError = TEXT("Sign in before changing account data."); return false; }
 if (!ValidateProfile(Profile,OutError) || !IsSessionLoginAllowed(SessionId,OutError)) return false;
 HarvestSave(false);
 if (!RecoverTradeJournal(OutError)) return false;
 if (InFlightUser == *User) { OutError = TEXT("An account autosave is finishing. Please retry this action shortly."); return false; }
 UNXTAccountSave* Current = Accounts[*User];
 UNXTAccountSave* Snapshot = DuplicateObject<UNXTAccountSave>(Current,this);
 Snapshot->Profile = Profile; Snapshot->Generation = Current->Generation+1;
 const auto Outcome=SaveAccountSync(Snapshot,Slot(*User,Snapshot->Generation));
 if (Outcome!=NXTAccountWritePolicy::EOutcome::Committed)
 {
  bAccountWriteUncertain=Outcome==NXTAccountWritePolicy::EOutcome::Uncertain;
  LastPersistenceError=OutError=bAccountWriteUncertain
   ? TEXT("This action's save outcome could not be confirmed. Account writes are stopped; the host must recover its save folder before play continues.")
   : TEXT("The host could not save this action. No reward or cost was committed.");
  if (bAccountWriteUncertain) { UE_LOG(LogTemp,Error,TEXT("Pokemon NXT: account action save outcome is uncertain; account writes stopped.")); }
  return false;
 }
 Current->Profile = Profile; Current->Generation = Snapshot->Generation;
 const uint64 Revision = ++Revisions.FindOrAdd(*User); SavedRevisions.Add(*User,Revision);
 SaveQueue.Remove(*User); LastPersistenceError.Reset();OnProfileCommitted.Broadcast(*User,Current->Profile,Current->Generation); return true;
}
void UNXTAccountStore::EndSession(const FString& SessionId)
{
 Pending.Remove(SessionId);
 FString User;
 if (!Sessions.RemoveAndCopyValue(SessionId,User)) return;
 ActiveUsers.Remove(User);
 if (Revisions.FindRef(User) != SavedRevisions.FindRef(User)) SaveQueue.AddUnique(User);
 PumpSaveQueue(); RemoveIdleAccount(User);
}
void UNXTAccountStore::RemoveIdleAccount(const FString& User)
{
 if (ActiveUsers.Contains(User) || InFlightUser == User || SaveQueue.Contains(User) || Revisions.FindRef(User) != SavedRevisions.FindRef(User)) return;
 Accounts.Remove(User); Revisions.Remove(User); SavedRevisions.Remove(User);
}
bool UNXTAccountStore::TickPersistence(float DeltaSeconds)
{
 if (bShuttingDown) return false;
 if (!IsHost()) return true;
 FString RecoveryError; if (bOwnsHostLease && !RecoverTradeJournal(RecoveryError)) return true;
 HarvestSave(false);
 const double Now = FPlatformTime::Seconds();
 for (auto It = Pending.CreateIterator(); It; ++It) if (It.Value().ExpiresAt < Now) It.RemoveCurrent();
 if (Now-LastSaveTime >= FMath::Clamp(GetDefault<UNXTSettings>()->AccountSaveSeconds,15.f,300.f))
 { LastSaveTime = Now; QueueDirtySaves(); }
 PumpSaveQueue(); return true;
}
void UNXTAccountStore::QueueDirtySaves()
{
 for (const auto& Pair : Accounts) if (Revisions.FindRef(Pair.Key) != SavedRevisions.FindRef(Pair.Key)) SaveQueue.AddUnique(Pair.Key);
}
void UNXTAccountStore::HarvestSave(bool bWait)
{
 if (!SaveFuture.IsValid() || (!bWait && !SaveFuture.IsReady())) return;
 const auto Outcome = SaveFuture.Get();
 const bool bSuccess=Outcome==NXTAccountWritePolicy::EOutcome::Committed;
 SaveFuture = TFuture<NXTAccountWritePolicy::EOutcome>();
 const FString User = InFlightUser;
 if (bSuccess && Accounts.Contains(User))
 {
  Accounts[User]->Generation = InFlightSnapshot->Generation;
  SavedRevisions.FindOrAdd(User) = FMath::Max(SavedRevisions.FindRef(User),InFlightRevision);
  OnProfileCommitted.Broadcast(User,InFlightSnapshot->Profile,InFlightSnapshot->Generation);
 }
 else if (Outcome==NXTAccountWritePolicy::EOutcome::Uncertain)
 {
  bAccountWriteUncertain=true;
  LastPersistenceError=TEXT("An account autosave outcome could not be confirmed. Account writes and sign-ins are stopped; preserve the save folder for host recovery.");
  UE_LOG(LogTemp,Error,TEXT("Pokemon NXT: account autosave outcome is uncertain; account writes stopped."));
 }
 else if (!bSuccess)
 {
  LastPersistenceError = TEXT("An account autosave failed. Unsaved state remains in memory and will be retried.");
  UE_LOG(LogTemp,Error,TEXT("Pokemon NXT: account autosave failed; previous snapshot retained."));
 }
 InFlightSnapshot = nullptr; InFlightUser.Reset(); InFlightRevision = 0;
 if (!bShuttingDown)
 {
  if (bSuccess && !ActiveUsers.Contains(User) && Revisions.FindRef(User) != SavedRevisions.FindRef(User)) SaveQueue.AddUnique(User);
  RemoveIdleAccount(User);
 }
}
void UNXTAccountStore::PumpSaveQueue()
{
 HarvestSave(false);
 if (!IsHost() || bShuttingDown || HasPendingTradeRecovery() || InFlightSnapshot || SaveQueue.IsEmpty()) return;
 const FString User = SaveQueue[0]; SaveQueue.RemoveAt(0);
 const auto* Found = Accounts.Find(User);
 if (!Found || !Found->Get() || Revisions.FindRef(User) == SavedRevisions.FindRef(User)) { RemoveIdleAccount(User); return; }
 UNXTAccountSave* Current = Found->Get();
 InFlightSnapshot = DuplicateObject<UNXTAccountSave>(Current,this);
 InFlightSnapshot->Generation = Current->Generation+1;
 InFlightUser = User; InFlightRevision = Revisions.FindRef(User);
 TArray<uint8> Bytes;
 ISaveGameSystem* SaveSystem = IPlatformFeaturesModule::Get().GetSaveGameSystem();
 if (!SaveSystem || !AccountBytes(InFlightSnapshot,Bytes))
 {
  LastPersistenceError = TEXT("Account serialization failed or exceeded the 8 MiB save limit.");
  InFlightSnapshot = nullptr; InFlightUser.Reset(); InFlightRevision = 0; return;
 }
 const FString SlotName = Slot(User,InFlightSnapshot->Generation);
 // Only detached serialized bytes cross threads. UObject/profile data stays on
 // the game thread. The retained future is joined before shutdown/final flush.
 SaveFuture = Async(EAsyncExecution::ThreadPool,[SaveSystem,SlotName,Bytes=MoveTemp(Bytes)]()
 { return SaveAccountBytes(SaveSystem,SlotName,Bytes); });
}
void UNXTAccountStore::FlushPendingSaves()
{
 if (!bOwnsHostLease) return;
 HarvestSave(true);
 FString RecoveryError;
 if (!RecoverTradeJournal(RecoveryError,true))
 {
  // Callers use this status to decide whether a clean shutdown may proceed.
  // Some recovery failures report only through the out parameter, so retain it.
  LastPersistenceError=RecoveryError.IsEmpty()?TEXT("Account recovery has not completed. Preserve the save folder and retry after storage is available."):RecoveryError;
  return;
 }
 SaveQueue.Reset();
 bool bAllWritesSucceeded=true;
 for (auto& Pair : Accounts)
 {
  const FString& User = Pair.Key; UNXTAccountSave* Current = Pair.Value;
  if (!Current)
  {bAllWritesSucceeded=false;LastPersistenceError=TEXT("An account snapshot is unavailable in memory; the host cannot confirm a complete save.");continue;}
  if (Revisions.FindRef(User) == SavedRevisions.FindRef(User)) continue;
  UNXTAccountSave* Snapshot = DuplicateObject<UNXTAccountSave>(Current,this);
  Snapshot->Generation = Current->Generation+1;
  const auto Outcome=SaveAccountSync(Snapshot,Slot(User,Snapshot->Generation));
  if (Outcome==NXTAccountWritePolicy::EOutcome::Committed)
  { Current->Generation = Snapshot->Generation; SavedRevisions.Add(User,Revisions.FindRef(User));OnProfileCommitted.Broadcast(User,Snapshot->Profile,Snapshot->Generation); }
  else if (Outcome==NXTAccountWritePolicy::EOutcome::Uncertain)
  { bAllWritesSucceeded=false;bAccountWriteUncertain=true; LastPersistenceError=TEXT("Final account save outcome could not be confirmed. Preserve the save folder for host recovery."); UE_LOG(LogTemp,Error,TEXT("Pokemon NXT: final account save outcome is uncertain; remaining writes stopped.")); break; }
  else
  { bAllWritesSucceeded=false;LastPersistenceError = TEXT("The host could not finish saving an account. Check free disk space and save-folder permissions."); UE_LOG(LogTemp,Error,TEXT("Pokemon NXT: final account save failed.")); }
 }
 bool bFullySaved=bAllWritesSucceeded&&!HasPendingTradeRecovery()&&!SaveFuture.IsValid()&&!InFlightSnapshot&&SaveQueue.IsEmpty();
 for(const auto& Pair:Accounts)
  bFullySaved&=Pair.Value!=nullptr&&Revisions.FindRef(Pair.Key)==SavedRevisions.FindRef(Pair.Key);
 // A successful retry retires an old transient error; neither a pending intent
 // nor an unverified/dirty snapshot is ever hidden by that reset.
 if(bFullySaved)LastPersistenceError.Reset();
 else if(LastPersistenceError.IsEmpty())LastPersistenceError=TEXT("Not all account changes are durable yet. Retry saving before closing the host.");
}
bool UNXTAccountStore::ValidateAuthChallenge(const FNXTAuthChallenge& Challenge,const FString& ExpectedFingerprint,FString& OutError)
{
 OutError.Reset();
 FString ActualFingerprint,Canonical;
 TArray<uint8> Salt,Nonce,ActualPinBytes,ExpectedPinBytes;
 if(!CanonicalizeUsername(Challenge.User,Canonical)||Canonical!=Challenge.User
  ||Challenge.Iterations!=NXTAuthCrypto::KdfIterations
  ||!NXTAuthCrypto::Unhex(Challenge.SaltHex,32,Salt)
  ||!NXTAuthCrypto::Unhex(Challenge.NonceHex,32,Nonce)
  ||!NXTAuthCrypto::PublicFingerprint(Challenge.PublicKeyPEM,ActualFingerprint)
  ||!NXTAuthCrypto::Unhex(ActualFingerprint,32,ActualPinBytes)
  ||!ActualFingerprint.Equals(Challenge.Fingerprint,ESearchCase::IgnoreCase))
 {OutError=TEXT("The host sent an invalid authentication challenge.");return false;}
 // No user-entered trust material is required for ordinary host-and-play.
 // The account response remains encrypted to the selected server's public key.
 FString Expected=ExpectedFingerprint.TrimStartAndEnd().ToLower();
 Expected.ReplaceInline(TEXT(":"),TEXT(""));Expected.ReplaceInline(TEXT(" "),TEXT(""));
 if(!Expected.IsEmpty()&&(!NXTAuthCrypto::Unhex(Expected,32,ExpectedPinBytes)
  ||!NXTAuthCrypto::Equal(ExpectedPinBytes,ActualPinBytes)))
 {OutError=TEXT("The selected server does not match the explicitly configured host key.");return false;}
 return true;
}
void UNXTAccountStore::BuildClientResponseAsync(const FNXTAuthChallenge& Challenge,const FString& Password,const FString& ExpectedFingerprint,TFunction<void(bool,FString,FString)> Completion)
{
 FString Secret = Password;
 Async(EAsyncExecution::ThreadPool,[Challenge,Secret=MoveTemp(Secret),ExpectedFingerprint,Completion=MoveTemp(Completion)]() mutable
 {
  FString Response, Error;
  bool bSuccess = false;
  TArray<uint8> Nonce, UserHash, Verifier, Credential, Plain;
  if (!ValidateAuthChallenge(Challenge,ExpectedFingerprint,Error)) { /* Preserve validation error. */ }
  else if (!NXTAuthCrypto::Unhex(Challenge.NonceHex,32,Nonce)) Error = TEXT("The host sent an invalid authentication challenge.");
  else if (Secret.Len() < 10 || Secret.Len() > 128) Error = TEXT("Use a password containing 10–128 characters.");
  else if (!NXTAuthCrypto::Derive(Secret,Challenge.SaltHex,Challenge.Iterations,Verifier)) Error = TEXT("Unable to derive a secure sign-in response.");
  else
  {
   bool bCredential = true;
   if (Challenge.bRegister) Credential = Verifier;
   else bCredential = NXTAuthCrypto::Proof(Verifier,Challenge.User,Challenge.SaltHex,Challenge.NonceHex,Credential);
   if (bCredential && NXTAuthCrypto::Unhex(NXTAuthCrypto::SHA256Hex(Challenge.User),32,UserHash))
   {
    Plain.Add(1); Plain.Add(Challenge.bRegister ? 1 : 0); Plain.Append(Nonce); Plain.Append(UserHash); Plain.Append(Credential);
    bSuccess = NXTAuthCrypto::Encrypt(Challenge.PublicKeyPEM,Plain,Response);
   }
   if (!bSuccess) Error = TEXT("Unable to encrypt the sign-in response.");
  }
  NXTAuthCrypto::Wipe(Verifier); NXTAuthCrypto::Wipe(Credential); NXTAuthCrypto::Wipe(Plain);
  if (Secret.Len()) FMemory::Memzero(Secret.GetCharArray().GetData(),Secret.GetCharArray().Num()*sizeof(TCHAR));
  Secret.Empty();
  AsyncTask(ENamedThreads::GameThread,[Completion=MoveTemp(Completion),bSuccess,Response=MoveTemp(Response),Error=MoveTemp(Error)]() mutable
  { if (Completion) Completion(bSuccess,MoveTemp(Response),MoveTemp(Error)); });
 });
}
