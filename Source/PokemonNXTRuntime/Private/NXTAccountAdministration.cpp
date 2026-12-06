#include "NXTAccountStore.h"
#include "NXTAccountSave.h"
#include "NXTAccountLimits.h"
#include "NXTAuthCrypto.h"
#include "NXTHostControlPolicy.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PlatformFeatures.h"
#include "SaveGameSystem.h"

namespace
{
constexpr int64 AdminJournalLimit=NXTAccountLimits::AdminIntentBytes;
constexpr int64 AccountLimit=NXTAccountLimits::AccountBytes;
const TCHAR* AdminJournalSlot=TEXT("NXT_AdminIntent_v1");
bool SafeText(const FString& S,int32 Max)
{if(S.Len()>Max)return false;for(TCHAR C:S)if(C<32||C==127)return false;return true;}
bool SameEvents(const TArray<FNXTAdminEvent>& A,const TArray<FNXTAdminEvent>& B)
{
 if(A.Num()!=B.Num())return false;
 for(int32 I=0;I<A.Num();++I)
  if(A[I].UnixSeconds!=B[I].UnixSeconds||A[I].Generation!=B[I].Generation||A[I].Command!=B[I].Command||A[I].Detail!=B[I].Detail)return false;
 return true;
}
void AppendEvent(TArray<FNXTAdminEvent>& Events,const FString& Command,const FString& Detail,int64 Generation)
{
 FNXTAdminEvent Event;Event.UnixSeconds=FDateTime::UtcNow().ToUnixTimestamp();Event.Generation=Generation;Event.Command=Command;Event.Detail=Detail;
 Events.Add(MoveTemp(Event));if(Events.Num()>100)Events.RemoveAt(0,Events.Num()-100);
}
void FillRecord(FNXTTradeJournalAccount& Record,const UNXTAccountSave* Account)
{
 Record.CanonicalUser=Account->CanonicalUser;Record.BeforeGeneration=Account->Generation;Record.AfterGeneration=Account->Generation+1;
 Record.SaltHex=Account->SaltHex;Record.VerifierHex=Account->VerifierHex;Record.Iterations=Account->Iterations;Record.Profile=Account->Profile;
 Record.Moderation=Account->Moderation;Record.Warnings=Account->Warnings;Record.AdminEvents=Account->AdminEvents;Record.TradeEvents=Account->TradeEvents;
}
void ApplyRecord(UNXTAccountSave* Account,const FNXTTradeJournalAccount& Record)
{
 Account->CanonicalUser=Record.CanonicalUser;Account->Generation=Record.AfterGeneration;Account->SaltHex=Record.SaltHex;
 Account->VerifierHex=Record.VerifierHex;Account->Iterations=Record.Iterations;Account->Profile=Record.Profile;
 Account->Moderation=Record.Moderation;Account->Warnings=Record.Warnings;Account->AdminEvents=Record.AdminEvents;Account->TradeEvents=Record.TradeEvents;
}
bool ReadExact(ISaveGameSystem* System,const FString& Slot,const TArray<uint8>& Desired)
{TArray<uint8> Bytes;return System&&System->LoadGame(false,*Slot,0,Bytes)&&Bytes==Desired;}
bool WithinFileLimit(const FString& Slot,int64 Limit)
{return IFileManager::Get().FileSize(*(FPaths::ProjectSavedDir()/TEXT("SaveGames")/(Slot+TEXT(".sav"))))<=Limit;}
bool GeneratePassword(FString& Password,FString& SaltHex,FString& VerifierHex)
{
 TArray<uint8> Secret,Salt,Verifier;
 ON_SCOPE_EXIT{NXTAuthCrypto::Wipe(Secret);NXTAuthCrypto::Wipe(Salt);NXTAuthCrypto::Wipe(Verifier);};
 if(!NXTAuthCrypto::RandomBytes(24,Secret)||!NXTAuthCrypto::RandomBytes(32,Salt))return false;
 Password=NXTAuthCrypto::Hex(Secret);SaltHex=NXTAuthCrypto::Hex(Salt);
 if(!NXTAuthCrypto::Derive(Password,SaltHex,NXTAuthCrypto::KdfIterations,Verifier))
 {FMemory::Memzero(Password.GetCharArray().GetData(),Password.GetCharArray().Num()*sizeof(TCHAR));Password.Empty();return false;}
 VerifierHex=NXTAuthCrypto::Hex(Verifier);return true;
}
}

bool UNXTAccountStore::ValidateModeration(const FNXTModeration& M,FString& Error)
{
 if(M.BanUntil<0||M.BanUntil>253402300799LL||!SafeText(M.BanReason,240)||!SafeText(M.LockReason,240))
 {Error=TEXT("Account moderation data exceeds its bounds.");return false;}
 return true;
}
bool UNXTAccountStore::ValidateEvents(const TArray<FNXTAdminEvent>& Events)
{
 if(Events.Num()>100)return false;
 for(const auto& E:Events)
  if(E.UnixSeconds<0||E.UnixSeconds>253402300799LL||E.Generation<1||E.Generation>=MAX_int64-100||E.Command.IsEmpty()||!SafeText(E.Command,32)||!SafeText(E.Detail,1024))return false;
 return true;
}
bool UNXTAccountStore::AccountLoginAllowed(const UNXTAccountSave* Account,FString& Error)
{
 if(!Account){Error=TEXT("This account is unavailable.");return false;}
 const auto& M=Account->Moderation;
 if(!ValidateModeration(M,Error))return false;
 if(!NXTHostControlPolicy::LoginAllowed(M.bBanned,M.BanUntil,M.bLocked,FDateTime::UtcNow().ToUnixTimestamp()))
 {Error=M.bLocked?TEXT("This account is locked by the host administrator."):TEXT("This account is banned from this host.");return false;}
 return true;
}
bool UNXTAccountStore::IsSessionLoginAllowed(const FString& SessionId,FString& Error) const
{
 Error.Reset();if(!IsHost()){Error=TEXT("Only the host may inspect account controls.");return false;}
 const FString* User=Sessions.Find(SessionId);const auto* Account=User?Accounts.Find(*User):nullptr;
 return AccountLoginAllowed(Account?Account->Get():nullptr,Error);
}
bool UNXTAccountStore::IsSessionFrozen(const FString& SessionId) const
{
 if(!IsHost())return true;const FString* User=Sessions.Find(SessionId);const auto* Account=User?Accounts.Find(*User):nullptr;
 return !Account||!Account->Get()||(*Account)->Moderation.bFrozen;
}
bool UNXTAccountStore::IsSessionTradeBlocked(const FString& SessionId) const
{
 if(!IsHost())return true;const FString* User=Sessions.Find(SessionId);const auto* Account=User?Accounts.Find(*User):nullptr;
 return !Account||!Account->Get()||(*Account)->Moderation.bTradeBlocked;
}
bool UNXTAccountStore::SnapshotMatchesRecord(const UNXTAccountSave* Account,const FNXTTradeJournalAccount& R)
{
 return Account&&Account->CanonicalUser==R.CanonicalUser&&Account->Generation==R.AfterGeneration&&Account->SaltHex==R.SaltHex
  &&Account->VerifierHex==R.VerifierHex&&Account->Iterations==R.Iterations
  &&FNXTProfile::StaticStruct()->CompareScriptStruct(&Account->Profile,&R.Profile,0)
  &&FNXTModeration::StaticStruct()->CompareScriptStruct(&Account->Moderation,&R.Moderation,0)
  &&SameEvents(Account->Warnings,R.Warnings)&&SameEvents(Account->AdminEvents,R.AdminEvents)&&SameEvents(Account->TradeEvents,R.TradeEvents);
}
void UNXTAccountStore::InvalidateUserAuthentication(const FString& User,bool EndActiveSession)
{
 for(auto It=Pending.CreateIterator();It;++It)if(It.Value().Challenge.User==User)It.RemoveCurrent();
 if(EndActiveSession)
 {
  FString Session;if(ActiveUsers.RemoveAndCopyValue(User,Session))Sessions.Remove(Session);
 }
}
bool UNXTAccountStore::AdminReadAccount(const FString& Input,FNXTAdminAccountView& Out,FString& Error)
{
 Out=FNXTAdminAccountView();Error.Reset();FString User;
 if(!CanonicalizeUsername(Input,User)){Error=TEXT("Invalid account name.");return false;}
 if(!IsHost()||bShuttingDown||!EnsureIdentity(Error)){if(Error.IsEmpty())Error=TEXT("Only the running host may administer accounts.");return false;}
 HarvestSave(true);if(!RecoverTradeJournal(Error,true))return false;
 bool Exists=false;auto* Account=LoadAccount(User,Exists,Error);
 if(!Account){if(Error.IsEmpty())Error=TEXT("Account not found.");return false;}
 Out.User=User;Out.Profile=Account->Profile;Out.Moderation=Account->Moderation;Out.Generation=Account->Generation;Out.Revision=Revisions.FindRef(User);
 Out.bOnline=ActiveUsers.Contains(User);Out.SessionId=ActiveUsers.FindRef(User);Out.Warnings=Account->Warnings;Out.AdminEvents=Account->AdminEvents;Out.TradeEvents=Account->TradeEvents;
 RemoveIdleAccount(User);return true;
}
bool UNXTAccountStore::RefreshAccountDirectory(FString& Error)
{
 if(bAccountDirectoryLoaded)return true;
 TArray<FString> Files;const FString Prefix=TEXT("NXT_Account_");
 IFileManager::Get().FindFiles(Files,*(FPaths::ProjectSavedDir()/TEXT("SaveGames")/TEXT("NXT_Account_*.sav")),true,false);
 if(Files.Num()>200000){Error=TEXT("Account directory exceeds the bounded 100000-account inspection limit.");return false;}
 TSet<FString> Digests;
 for(const auto& Name:Files)
 {
  if(!Name.StartsWith(Prefix)||(!Name.EndsWith(TEXT("_0.sav"))&&!Name.EndsWith(TEXT("_1.sav")))||Name.Len()!=Prefix.Len()+64+6)
  {Error=TEXT("Malformed account snapshot filename; no directory entries were omitted.");return false;}
  FString Digest=Name.Mid(Prefix.Len(),64);for(TCHAR C:Digest)if(!FChar::IsHexDigit(C)){Error=TEXT("Malformed account snapshot digest.");return false;}
  Digests.Add(Digest.ToLower());
 }
 AccountDirectory=Digests.Array();AccountDirectory.Sort();bAccountDirectoryLoaded=true;return true;
}
bool UNXTAccountStore::AdminListAccounts(int32 Offset,int32 Limit,TArray<FNXTAdminAccountView>& Out,int32& Total,FString& Error)
{
 Out.Reset();Total=0;Error.Reset();
 if(Offset<0||Limit<1||Limit>32){Error=TEXT("Account pages use 1 to 32 rows and a nonnegative offset.");return false;}
 if(!IsHost()||bShuttingDown||!EnsureIdentity(Error)||!RefreshAccountDirectory(Error))return false;
 Total=AccountDirectory.Num();
 if(Offset>=Total)return true;
 for(int32 I=Offset;I<FMath::Min(Total,Offset+Limit);++I)
 {
  FString User;
  for(int32 Parity=0;Parity<2&&User.IsEmpty();++Parity)
  {
   const FString Name=TEXT("NXT_Account_")+AccountDirectory[I]+FString::Printf(TEXT("_%d"),Parity);
   auto* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();if(!System){Error=TEXT("Native account storage is unavailable.");return false;}
   const auto State=NXTAccountWritePolicy::ClassifyExistence(System->DoesSaveGameExistWithResult(*Name,0));
   if(State==NXTAccountWritePolicy::ESlotState::Unavailable){Error=TEXT("Account directory entry cannot be read.");return false;}
   if(State==NXTAccountWritePolicy::ESlotState::Absent||!WithinFileLimit(Name,AccountLimit))continue;
   auto* Candidate=Cast<UNXTAccountSave>(UGameplayStatics::LoadGameFromSlot(Name,0));FString Canonical;
   if(Candidate&&CanonicalizeUsername(Candidate->CanonicalUser,Canonical)&&Canonical==Candidate->CanonicalUser&&NXTAuthCrypto::SHA256Hex(Canonical)==AccountDirectory[I])User=Canonical;
  }
  if(User.IsEmpty()){Error=TEXT("An account directory entry has no readable canonical identity. Repair that account before listing all accounts.");return false;}
  FNXTAdminAccountView View;if(!AdminReadAccount(User,View,Error))return false;Out.Add(MoveTemp(View));
 }
 return true;
}

bool UNXTAccountStore::RecoverAdminJournal(FString& Error)
{
 if(bAdminJournalUncertain){Error=TEXT("An administrative account transaction needs host recovery. Account writes and sign-ins are stopped.");return false;}
 auto* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();if(!System){Error=TEXT("Native account storage is unavailable.");return false;}
 if(!bAdminJournalScanComplete)
 {
  const auto State=NXTAccountWritePolicy::ClassifyExistence(System->DoesSaveGameExistWithResult(AdminJournalSlot,0));
  if(State==NXTAccountWritePolicy::ESlotState::Unavailable){Error=TEXT("The administrative recovery journal status is unavailable.");return false;}
  if(State==NXTAccountWritePolicy::ESlotState::Present)
  {
   if(WithinFileLimit(AdminJournalSlot,AdminJournalLimit))PendingAdminJournal=Cast<UNXTAdminJournalSave>(UGameplayStatics::LoadGameFromSlot(AdminJournalSlot,0));
   if(!PendingAdminJournal){bAdminJournalUncertain=true;Error=TEXT("The administrative recovery journal is damaged; no accounts were overwritten.");return false;}
  }
  bAdminJournalScanComplete=true;
 }
 if(!PendingAdminJournal)return true;
 FGuid Transaction;TSet<FString> Names;int64 TotalBytes=0;
 if(PendingAdminJournal->Schema!=1||!FGuid::ParseExact(PendingAdminJournal->TransactionId,EGuidFormats::Digits,Transaction)||PendingAdminJournal->Accounts.IsEmpty()||PendingAdminJournal->Accounts.Num()>1000)
 {bAdminJournalUncertain=true;Error=TEXT("Administrative transaction header is invalid.");return false;}
 // Verify every precondition before writing any account. Missing/corrupt slots
 // can be recovered from this complete intent; unknown storage cannot be guessed.
 for(const auto& Entry:PendingAdminJournal->Accounts)
 {
  const auto& R=Entry.Desired;FString User,Validation;TArray<uint8> Salt,Verifier,BeforeSalt,BeforeVerifier;
  const bool Valid=CanonicalizeUsername(R.CanonicalUser,User)&&User==R.CanonicalUser&&!Names.Contains(User)
   &&(Entry.bCreated?R.BeforeGeneration==0:R.BeforeGeneration>=1)
   &&R.BeforeGeneration<MAX_int64-100&&R.AfterGeneration==R.BeforeGeneration+1&&R.Iterations==NXTAuthCrypto::KdfIterations
   &&NXTAuthCrypto::Unhex(R.SaltHex,32,Salt)&&NXTAuthCrypto::Unhex(R.VerifierHex,32,Verifier)
   &&(Entry.bCreated||(NXTAuthCrypto::Unhex(Entry.BeforeSaltHex,32,BeforeSalt)&&NXTAuthCrypto::Unhex(Entry.BeforeVerifierHex,32,BeforeVerifier)))
   &&ValidateProfile(R.Profile,Validation)&&ValidateModeration(R.Moderation,Validation)&&ValidateEvents(R.Warnings)&&ValidateEvents(R.AdminEvents)&&ValidateEvents(R.TradeEvents);
  NXTAuthCrypto::Wipe(Verifier);NXTAuthCrypto::Wipe(BeforeVerifier);
  if(!Valid){bAdminJournalUncertain=true;Error=TEXT("Administrative transaction account data is invalid; no snapshots were overwritten.");return false;}
  Names.Add(User);bool Exists=false,Unavailable=false;auto* Current=ReadAccountSnapshot(User,Exists,Validation,&Unavailable);
  if(Unavailable){Error=Validation;return false;}
  if(Current&&((Current->Generation==R.AfterGeneration&&!SnapshotMatchesRecord(Current,R))
   ||Current->Generation>R.AfterGeneration
   ||(Current->Generation<R.AfterGeneration&&(Entry.bCreated||Current->Generation>R.BeforeGeneration||Current->SaltHex!=Entry.BeforeSaltHex||Current->VerifierHex!=Entry.BeforeVerifierHex))))
  {bAdminJournalUncertain=true;Error=TEXT("Administrative transaction conflicts with a different account snapshot; preserve the complete save folder.");return false;}
  auto* Snapshot=NewObject<UNXTAccountSave>(this);ApplyRecord(Snapshot,R);TArray<uint8> Bytes;
  if(!UGameplayStatics::SaveGameToMemory(Snapshot,Bytes)||Bytes.Num()>AccountLimit||(TotalBytes+=Bytes.Num())>AdminJournalLimit)
  {bAdminJournalUncertain=true;Error=TEXT("Administrative transaction exceeds bounded account serialization limits.");return false;}
 }
 const auto Outcome=NXTHostControlPolicy::CompleteBatch(PendingAdminJournal->Accounts.Num(),[&](int32 Owner,int32 Parity)
 {
  const auto& R=PendingAdminJournal->Accounts[Owner].Desired;auto* Snapshot=NewObject<UNXTAccountSave>(this);ApplyRecord(Snapshot,R);TArray<uint8> Bytes;
  if(!UGameplayStatics::SaveGameToMemory(Snapshot,Bytes)||Bytes.Num()>AccountLimit)return false;
  const FString Name=Slot(R.CanonicalUser,Parity);System->SaveGame(false,*Name,0,Bytes);return ReadExact(System,Name,Bytes);
 },[&](){return System->DeleteGame(false,AdminJournalSlot,0);});
 if(Outcome!=NXTHostControlPolicy::ERecovery::Complete)
 {LastPersistenceError=Error=TEXT("Administrative changes are committed; account activity is paused until all snapshots and the recovery journal complete.");return false;}
 for(const auto& Entry:PendingAdminJournal->Accounts)
 {
  const auto& R=Entry.Desired;
  if(auto* Cached=Accounts.Find(R.CanonicalUser)){ApplyRecord(Cached->Get(),R);SavedRevisions.Add(R.CanonicalUser,Revisions.FindRef(R.CanonicalUser));}
  OnProfileCommitted.Broadcast(R.CanonicalUser,R.Profile,R.AfterGeneration);
 }
 PendingAdminJournal=nullptr;LastPersistenceError.Reset();bAccountDirectoryLoaded=false;return true;
}
bool UNXTAccountStore::CommitAdminJournal(UNXTAdminJournalSave* Journal,FString& Error)
{
 if(!Journal||!IsHost()||!bOwnsHostLease||HasPendingTradeRecovery()){Error=TEXT("Host account recovery must finish before administration.");return false;}
 TArray<uint8> Bytes;if(!UGameplayStatics::SaveGameToMemory(Journal,Bytes)||Bytes.Num()>AdminJournalLimit)
 {Error=TEXT("Administrative transaction exceeds 32 MiB; no changes were committed.");return false;}
 auto* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();if(!System){Error=TEXT("Native storage is unavailable.");return false;}
 const auto Outcome=NXTAccountWritePolicy::WriteVerified([&](){return System->SaveGame(false,AdminJournalSlot,0,Bytes);},
  [&](){return ReadExact(System,AdminJournalSlot,Bytes);},
  [&](){return NXTAccountWritePolicy::ClassifyExistence(System->DoesSaveGameExistWithResult(AdminJournalSlot,0))==NXTAccountWritePolicy::ESlotState::Absent;},
  [&](){return System->DeleteGame(false,AdminJournalSlot,0);});
 if(Outcome!=NXTAccountWritePolicy::EOutcome::Committed)
 {bAdminJournalUncertain=Outcome==NXTAccountWritePolicy::EOutcome::Uncertain;LastPersistenceError=Error=bAdminJournalUncertain?TEXT("Administrative commit outcome is uncertain. Account writes are stopped for recovery."):TEXT("Administrative changes could not be committed; no change was published.");return false;}
 // The durable intent is the commit point. Never report a rollback after this.
 PendingAdminJournal=Journal;bAdminJournalScanComplete=true;
 for(const auto& Entry:Journal->Accounts)
 {
  const auto& R=Entry.Desired;UNXTAccountSave* Current=Accounts.FindRef(R.CanonicalUser);
  if(!Current){Current=NewObject<UNXTAccountSave>(this);Accounts.Add(R.CanonicalUser,Current);}
  ApplyRecord(Current,R);SavedRevisions.Add(R.CanonicalUser,++Revisions.FindOrAdd(R.CanonicalUser));SaveQueue.Remove(R.CanonicalUser);
  const bool Reset=Entry.BeforeSaltHex!=R.SaltHex||Entry.BeforeVerifierHex!=R.VerifierHex;
  InvalidateUserAuthentication(R.CanonicalUser,Reset||R.Moderation.bLocked||!NXTHostControlPolicy::LoginAllowed(R.Moderation.bBanned,R.Moderation.BanUntil,false,FDateTime::UtcNow().ToUnixTimestamp()));
 }
 bAccountDirectoryLoaded=false;
 if(!RecoverAdminJournal(Error))return true;
 Error.Reset();return true;
}
bool UNXTAccountStore::AdminCommitAccount(const FString& User,int64 Generation,uint64 Revision,const FNXTProfile& Profile,const FNXTModeration& Moderation,const FString& Command,const FString& Detail,FString& Error)
{
 FNXTAdminAccountChange Change;Change.User=User;Change.ExpectedGeneration=Generation;Change.ExpectedRevision=Revision;Change.Profile=Profile;Change.Moderation=Moderation;Change.Command=Command;Change.Detail=Detail;
 return AdminCommitAccounts({Change},Error);
}
bool UNXTAccountStore::AdminCommitAccounts(const TArray<FNXTAdminAccountChange>& Changes,FString& Error)
{
 Error.Reset();if(!IsHost()||bShuttingDown||!EnsureIdentity(Error)){if(Error.IsEmpty())Error=TEXT("Host administration is unavailable.");return false;}
 HarvestSave(true);if(!RecoverTradeJournal(Error,true))return false;
 if(Changes.IsEmpty()||Changes.Num()>1000){Error=TEXT("Administrative batches require 1 to 1000 accounts.");return false;}
 auto* Journal=NewObject<UNXTAdminJournalSave>(this);Journal->TransactionId=FGuid::NewGuid().ToString(EGuidFormats::Digits);TSet<FString> Seen;int64 TotalBytes=0;
 ON_SCOPE_EXIT{for(const auto& User:Seen)RemoveIdleAccount(User);};
 for(const auto& Change:Changes)
 {
  FString User;if(!CanonicalizeUsername(Change.User,User)||Seen.Contains(User)){Error=TEXT("Administrative account selection is invalid or duplicated.");return false;}
  Seen.Add(User);bool Exists=false;auto* Current=LoadAccount(User,Exists,Error);if(!Current){if(Error.IsEmpty())Error=TEXT("Account not found.");return false;}
  if(!NXTHostControlPolicy::SnapshotGuard(Change.ExpectedGeneration,Change.ExpectedRevision,Current->Generation,Revisions.FindRef(User)))
  {Error=TEXT("The account changed after preview. Review and confirm the command again.");return false;}
  if(Change.Profile.DisplayName!=Current->Profile.DisplayName||!ValidateProfile(Change.Profile,Error)||!ValidateModeration(Change.Moderation,Error)||Change.Command.IsEmpty()||!SafeText(Change.Command,32)||!SafeText(Change.Detail,1024))
  {if(Error.IsEmpty())Error=TEXT("Administrative change or audit detail is invalid.");return false;}
  FNXTAdminJournalEntry Entry;FillRecord(Entry.Desired,Current);Entry.BeforeSaltHex=Current->SaltHex;Entry.BeforeVerifierHex=Current->VerifierHex;
  Entry.Desired.Profile=Change.Profile;Entry.Desired.Moderation=Change.Moderation;AppendEvent(Entry.Desired.AdminEvents,Change.Command,Change.Detail,Entry.Desired.AfterGeneration);
  if(Change.Command==TEXT("warn"))AppendEvent(Entry.Desired.Warnings,Change.Command,Change.Detail,Entry.Desired.AfterGeneration);
  auto* Snapshot=NewObject<UNXTAccountSave>(this);ApplyRecord(Snapshot,Entry.Desired);TArray<uint8> Bytes;
  if(!UGameplayStatics::SaveGameToMemory(Snapshot,Bytes)||Bytes.Num()>AccountLimit||(TotalBytes+=Bytes.Num())>AdminJournalLimit)
  {Error=TEXT("Administrative changes exceed an account or batch save limit. No changes were committed.");return false;}
  Journal->Accounts.Add(MoveTemp(Entry));
 }
 return CommitAdminJournal(Journal,Error);
}
bool UNXTAccountStore::AdminResetPassword(const FString& Input,int64 Generation,uint64 Revision,FString& OutPassword,FString& Error)
{
 OutPassword.Reset();FNXTAdminAccountView View;if(!AdminReadAccount(Input,View,Error))return false;
 if(!NXTHostControlPolicy::SnapshotGuard(Generation,Revision,View.Generation,View.Revision)){Error=TEXT("The account changed after preview; confirm again.");return false;}
 bool Exists=false;auto* Current=LoadAccount(View.User,Exists,Error);if(!Current)return false;
 ON_SCOPE_EXIT{RemoveIdleAccount(View.User);};
 auto* Journal=NewObject<UNXTAdminJournalSave>(this);Journal->TransactionId=FGuid::NewGuid().ToString(EGuidFormats::Digits);FNXTAdminJournalEntry Entry;
 FillRecord(Entry.Desired,Current);Entry.BeforeSaltHex=Current->SaltHex;Entry.BeforeVerifierHex=Current->VerifierHex;
 if(!GeneratePassword(OutPassword,Entry.Desired.SaltHex,Entry.Desired.VerifierHex)){Error=TEXT("Secure password generation failed.");return false;}
 AppendEvent(Entry.Desired.AdminEvents,TEXT("resetpassword"),TEXT("Host generated a replacement password; secret omitted."),Entry.Desired.AfterGeneration);
 Journal->Accounts.Add(MoveTemp(Entry));if(CommitAdminJournal(Journal,Error))return true;
 FMemory::Memzero(OutPassword.GetCharArray().GetData(),OutPassword.GetCharArray().Num()*sizeof(TCHAR));OutPassword.Empty();return false;
}
bool UNXTAccountStore::AdminCreateAccount(const FString& Input,const FNXTProfile& Profile,FString& OutPassword,FString& Error)
{
 OutPassword.Reset();Error.Reset();FString User;
 if(!CanonicalizeUsername(Input,User)||Profile.DisplayName!=User||!ValidateProfile(Profile,Error)){if(Error.IsEmpty())Error=TEXT("Invalid new account name/profile.");return false;}
 if(!IsHost()||bShuttingDown||!EnsureIdentity(Error))return false;HarvestSave(true);if(!RecoverTradeJournal(Error,true))return false;
 bool Exists=false;auto* Existing=LoadAccount(User,Exists,Error);if(Exists||Existing||!Error.IsEmpty()){if(Error.IsEmpty())Error=TEXT("That account already exists.");RemoveIdleAccount(User);return false;}
 auto* Journal=NewObject<UNXTAdminJournalSave>(this);Journal->TransactionId=FGuid::NewGuid().ToString(EGuidFormats::Digits);FNXTAdminJournalEntry Entry;Entry.bCreated=true;
 auto& R=Entry.Desired;R.CanonicalUser=User;R.BeforeGeneration=0;R.AfterGeneration=1;R.Profile=Profile;R.Iterations=NXTAuthCrypto::KdfIterations;
 if(!GeneratePassword(OutPassword,R.SaltHex,R.VerifierHex)){Error=TEXT("Secure account generation failed.");return false;}
 AppendEvent(R.AdminEvents,TEXT("createaccount"),TEXT("Ordinary account created by local host; password omitted."),1);Journal->Accounts.Add(MoveTemp(Entry));
 if(CommitAdminJournal(Journal,Error)){RemoveIdleAccount(User);return true;}
 FMemory::Memzero(OutPassword.GetCharArray().GetData(),OutPassword.GetCharArray().Num()*sizeof(TCHAR));OutPassword.Empty();return false;
}
