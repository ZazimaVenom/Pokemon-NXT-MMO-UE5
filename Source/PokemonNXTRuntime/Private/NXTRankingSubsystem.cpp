#include "NXTRankingSubsystem.h"
#include "NXTAccountStore.h"
#include "NXTAccountWritePolicy.h"
#include "NXTRankingRules.h"
#include "NXTRivalSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "PlatformFeatures.h"
#include "SaveGameSystem.h"

namespace
{
constexpr int64 MaxCacheBytes=32LL*1024*1024;
FString CacheSlot(int64 Generation){return FString::Printf(TEXT("NXT_Rankings_v1_%d"),int32(Generation&1));}
NXTRankingRules::Counters ToRules(const FNXTRivalryRecord& V)
{return {V.Battles,V.HumanWins,V.BotWins,V.Rivalry,V.LastBattle};}
bool Registered(const FNXTProfile& Profile)
{return NXTRankingRules::Registered(Profile.bCompetitiveRegistered,Profile.CompetitiveRating,Profile.CompetitiveWins,Profile.CompetitiveLosses);}
bool BoundedName(const FString& Name,int32 Maximum)
{
 if(Name.IsEmpty()||Name.Len()>Maximum)return false;
 for(TCHAR C:Name)if(C<32||C==127)return false;
 return true;
}
bool ValidStoredHuman(const FNXTHumanRankingRecord& Record)
{
 FString Canonical;
 return UNXTAccountStore::CanonicalizeUsername(Record.User,Canonical)&&Canonical==Record.User
  &&BoundedName(Record.Name,32)&&Record.Rating>=0&&Record.Rating<=10000&&Record.Wins>=0&&Record.Losses>=0
  &&Record.Generation>=1&&Record.Generation<MAX_int64-100&&Record.UpdatedAt>=0&&Record.UpdatedAt<=NXTRankingRules::MaximumTimestamp;
}
void CompactText(FArchive& Archive,FString& Text,uint16 MaximumBytes)
{
 TArray<uint8> Bytes;uint16 Count=0;
 if(Archive.IsSaving())
 {
  FTCHARToUTF8 Encoded(*Text);if(Encoded.Length()>MaximumBytes){Archive.SetError();return;}
  Count=uint16(Encoded.Length());Bytes.Append(reinterpret_cast<const uint8*>(Encoded.Get()),Count);
 }
 Archive<<Count;if(Count>MaximumBytes){Archive.SetError();return;}
 if(Archive.IsLoading())Bytes.SetNumUninitialized(Count);
 if(Count)Archive.Serialize(Bytes.GetData(),Count);
 if(Archive.IsLoading()&&!Archive.IsError())
 {if(!Count)Text.Empty();else{FUTF8ToTCHAR Decoded(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()),Count);Text=FString(Decoded.Length(),Decoded.Get());}}
}
FNXTRankedEntry RivalView(const FNXTRivalView& V)
{
 FNXTRankedEntry Out;Out.StableId=TEXT("rival:")+FString::FromInt(V.Id);Out.RivalId=V.Id;
 Out.Name=V.Name;Out.Rating=V.Rating;Out.Wins=V.Wins;Out.Losses=V.Losses;Out.Tier=V.Tier;
 Out.bAutonomous=true;Out.bBusy=V.bBusy;Out.Owned=V.Owned;return Out;
}
bool RankedBefore(const FNXTRankedEntry& A,const FNXTRankedEntry& B)
{
 NXTRankingRules::Key Left{A.Rating,A.Wins,TCHAR_TO_UTF8(*A.Name.ToLower()),TCHAR_TO_UTF8(*A.StableId)};
 NXTRankingRules::Key Right{B.Rating,B.Wins,TCHAR_TO_UTF8(*B.Name.ToLower()),TCHAR_TO_UTF8(*B.StableId)};
 return NXTRankingRules::Before(Left,Right);
}
}

bool FNXTRivalryRecord::Serialize(FArchive& Archive)
{
 uint8 Version=1;Archive<<Version;
 if(Version!=1){Archive.SetError();return true;}
 Archive<<Battles<<HumanWins<<BotWins<<Rivalry<<LastBattle;
 if(!NXTRankingRules::Valid(ToRules(*this)))Archive.SetError();
 return true;
}
bool FNXTHumanRankingRecord::Serialize(FArchive& Archive)
{
 uint8 Version=1;Archive<<Version;if(Version!=1){Archive.SetError();return true;}
 CompactText(Archive,User,24);CompactText(Archive,Name,128);
 Archive<<Rating<<Wins<<Losses<<Generation<<UpdatedAt;
 if(!Archive.IsError()&&!ValidStoredHuman(*this))Archive.SetError();return true;
}
void UNXTRankingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);Collection.InitializeDependency<UNXTAccountStore>();
 Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();
 CommitHandle=Store->OnProfileCommitted.AddUObject(this,&UNXTRankingSubsystem::ObserveCommittedProfile);
 TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&UNXTRankingSubsystem::Tick),.1f);
}
void UNXTRankingSubsystem::Deinitialize()
{
 FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
 if(Store)Store->OnProfileCommitted.Remove(CommitHandle);
 if(bReady&&bDirty&&IsHost())SaveCache();
 Humans.Empty();Mixed.Empty();Super::Deinitialize();
}
bool UNXTRankingSubsystem::IsHost() const
{return GetWorld()&&GetWorld()->GetNetMode()!=NM_Client;}
bool UNXTRankingSubsystem::ValidateRivalries(const FNXTProfile& Profile,FString& Error)
{
 if(Profile.CompetitiveUpdatedAt<0||Profile.CompetitiveUpdatedAt>NXTRankingRules::MaximumTimestamp||Profile.Rivalries.Num()>NXTRankingRules::MaxRivals)
 {Error=TEXT("Competitive state exceeds its bounded save limits.");return false;}
 for(const auto& Pair:Profile.Rivalries)
  if(Pair.Key<1||Pair.Key>NXTRankingRules::MaxRivals||!NXTRankingRules::Valid(ToRules(Pair.Value)))
  {Error=TEXT("Personal rivalry counters are invalid.");return false;}
 return true;
}
bool UNXTRankingSubsystem::EnsureCompetitiveProfile(FNXTProfile& Profile,int64 UnixSeconds)
{
 if(Profile.bCompetitiveRegistered)return false;
 Profile.bCompetitiveRegistered=true;
 Profile.CompetitiveUpdatedAt=FMath::Clamp<int64>(UnixSeconds,0,NXTRankingRules::MaximumTimestamp);
 return true;
}
bool UNXTRankingSubsystem::RecordRivalResult(FNXTProfile& Profile,int32 RivalId,bool bHumanWon,int64 UnixSeconds,FString& Error)
{
 Error.Reset();if(!ValidateRivalries(Profile,Error))return false;
 const FNXTRivalryRecord Existing=Profile.Rivalries.FindRef(RivalId);auto Counters=ToRules(Existing);
 if(!NXTRankingRules::Record(Counters,RivalId,bHumanWon,UnixSeconds))
 {Error=TEXT("The personal rivalry result could not be validated.");return false;}
 FNXTRivalryRecord Updated;Updated.Battles=Counters.Battles;Updated.HumanWins=Counters.HumanWins;
 Updated.BotWins=Counters.BotWins;Updated.Rivalry=Counters.Rivalry;Updated.LastBattle=Counters.LastBattle;
 Profile.Rivalries.Add(RivalId,Updated);Profile.bCompetitiveRegistered=true;
 Profile.CompetitiveUpdatedAt=FMath::Max(Profile.CompetitiveUpdatedAt,UnixSeconds);return true;
}
bool UNXTRankingSubsystem::ValidHuman(const FNXTHumanRankingRecord& Record)
{
 return ValidStoredHuman(Record);
}
FNXTRankedEntry UNXTRankingSubsystem::HumanView(const FNXTHumanRankingRecord& Record)
{
 FNXTRankedEntry Out;Out.StableId=TEXT("human:")+Record.User;Out.Name=Record.Name;Out.Rating=Record.Rating;
 Out.Wins=Record.Wins;Out.Losses=Record.Losses;Out.Tier=UNXTRivalSubsystem::TierForRating(Record.Rating);
 Out.LastAction=Record.UpdatedAt;return Out;
}
void UNXTRankingSubsystem::ObserveCommittedProfile(const FString& User,const FNXTProfile& Profile,int64 Generation)
{
 if(!IsHost())return;
 const auto* Existing=Humans.Find(User);
 // A restored account may legitimately have a lower generation than a stale
 // derived cache. Only observations verified during this scan can supersede it.
 if(Existing&&!NXTRankingRules::AcceptObservation(UnverifiedUsers.Contains(User),Existing->Generation,Generation))return;
 UnverifiedUsers.Remove(User);
 if(!Registered(Profile))
 {if(Humans.Remove(User)){bDirty=true;MixedAt=-1000;}return;}
 FNXTHumanRankingRecord Record;Record.User=User;Record.Name=Profile.DisplayName;Record.Rating=Profile.CompetitiveRating;
 Record.Wins=Profile.CompetitiveWins;Record.Losses=Profile.CompetitiveLosses;Record.Generation=Generation;Record.UpdatedAt=Profile.CompetitiveUpdatedAt;
 if(!ValidHuman(Record))
 {bReady=false;RebuildError=TEXT("A committed competitive account has invalid ranking metadata.");return;}
 if(!Existing&&Humans.Num()>=NXTRankingRules::MaxHumans&&!UnverifiedUsers.IsEmpty())
 {
  // A full cache from an older/restored account set cannot crowd out a newly
  // verified account. Evict only a row that has not been verified this scan.
  const FString Victim=*UnverifiedUsers.CreateConstIterator();Humans.Remove(Victim);UnverifiedUsers.Remove(Victim);
 }
 if(!Existing&&Humans.Num()>=NXTRankingRules::MaxHumans)
 {bReady=false;bRebuilding=false;RebuildError=TEXT("The ranking index exceeds its 100,000-human limit; no partial leaderboard was published.");return;}
 const bool Changed=!Existing||Existing->Name!=Record.Name||Existing->Rating!=Record.Rating||Existing->Wins!=Record.Wins
  ||Existing->Losses!=Record.Losses||Existing->UpdatedAt!=Record.UpdatedAt;
 Humans.Add(User,MoveTemp(Record));if(Changed){bDirty=true;MixedAt=-1000;}
}
void UNXTRankingSubsystem::ReadCache()
{
 if(bCacheRead||!IsHost()||!Store||!Store->HasHostStorageLease())return;bCacheRead=true;
 ISaveGameSystem* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();if(!System)return;
 UNXTRankingSave* Best=nullptr;
 for(int32 Parity=0;Parity<2;++Parity)
 {
  const FString Slot=CacheSlot(Parity);const auto State=NXTAccountWritePolicy::ClassifyExistence(System->DoesSaveGameExistWithResult(*Slot,0));
  if(State!=NXTAccountWritePolicy::ESlotState::Present)continue;
  const int64 Size=IFileManager::Get().FileSize(*(FPaths::ProjectSavedDir()/TEXT("SaveGames")/(Slot+TEXT(".sav"))));
  if(Size>MaxCacheBytes)continue;
  TArray<uint8> Bytes;if(!System->LoadGame(false,*Slot,0,Bytes)||Bytes.Num()>MaxCacheBytes)continue;
  auto* Cache=Cast<UNXTRankingSave>(UGameplayStatics::LoadGameFromMemory(Bytes));
  if(!Cache||Cache->Schema!=1||Cache->Generation<1||Cache->Generation>MAX_int64-100||Cache->Humans.Num()>NXTRankingRules::MaxHumans)continue;
  bool Valid=true;TSet<FString> Users;
  for(const auto& Human:Cache->Humans){if(!ValidHuman(Human)||Users.Contains(Human.User)){Valid=false;break;}Users.Add(Human.User);}
  if(Valid&&(!Best||Cache->Generation>Best->Generation))Best=Cache;
 }
 if(Best)
 {
  CacheGeneration=Best->Generation;
  for(const auto& Human:Best->Humans)if(!Humans.Contains(Human.User)){Humans.Add(Human.User,Human);UnverifiedUsers.Add(Human.User);}
 }
 // The cache is never published until every current account slot has been
 // enumerated and verified. A stale/corrupt cache cannot grant gameplay state.
}
void UNXTRankingSubsystem::StartRebuild()
{
 ReadCache();bStarted=true;bReady=false;bRebuilding=true;ScanOffset=0;ScanTotal=-1;
 ScannedUsers.Empty();RebuildError.Reset();Mixed.Empty();MixedAt=-1000;
 UnverifiedUsers.Empty();for(const auto& Pair:Humans)UnverifiedUsers.Add(Pair.Key);
}
void UNXTRankingSubsystem::RebuildBatch()
{
 if(!bRebuilding||!IsHost()||!Store)return;
 TArray<FNXTAdminAccountView> Accounts;int32 Total=0;FString Error;
 if(!Store->AdminListAccounts(ScanOffset,32,Accounts,Total,Error))
 {RebuildError=TEXT("Rankings could not verify the host accounts: ")+Error;bRebuilding=false;return;}
 if(Total>NXTRankingRules::MaxHumans)
 {RebuildError=TEXT("The ranking scan exceeds its 100,000-account limit; no partial leaderboard was published.");bRebuilding=false;return;}
 if(ScanTotal>=0&&ScanTotal!=Total)
 {
  if(++RebuildAttempts>3){RebuildError=TEXT("Accounts changed during the ranking rebuild. Refresh the ladder to retry.");bRebuilding=false;return;}
  StartRebuild();return;
 }
 ScanTotal=Total;
 for(const auto& Account:Accounts)
 {
  if(ScannedUsers.Contains(Account.User))
  {
   if(++RebuildAttempts>3){RebuildError=TEXT("Account order changed during the ranking rebuild. Refresh to retry.");bRebuilding=false;return;}
   StartRebuild();return;
  }
  ScannedUsers.Add(Account.User);ObserveCommittedProfile(Account.User,Account.Profile,Account.Generation);
  if(!RebuildError.IsEmpty()){bRebuilding=false;return;}
 }
 ScanOffset+=Accounts.Num();
 if(ScanOffset<Total)
 {if(Accounts.IsEmpty()){RebuildError=TEXT("The account scan stopped before the full ranking population was verified.");bRebuilding=false;}return;}
 if(ScannedUsers.Num()!=Total){RebuildError=TEXT("The account scan returned an incomplete or duplicated ranking population.");bRebuilding=false;return;}
 for(auto It=Humans.CreateIterator();It;++It)if(!ScannedUsers.Contains(It.Key()))It.RemoveCurrent();
 UnverifiedUsers.Empty();
 bRebuilding=false;bReady=true;bDirty=true;MixedAt=-1000;RebuildAttempts=0;RebuildError.Reset();
}
void UNXTRankingSubsystem::SaveCache()
{
 if(!bReady||!bDirty||!IsHost()||!Store||!Store->HasHostStorageLease()||Store->HasPendingTradeRecovery())return;
 if(CacheGeneration>=MAX_int64-101){PersistenceError=TEXT("The ranking cache generation cannot advance.");return;}
 auto* Cache=Cast<UNXTRankingSave>(UGameplayStatics::CreateSaveGameObject(UNXTRankingSave::StaticClass()));
 Cache->Generation=CacheGeneration+1;Humans.GenerateValueArray(Cache->Humans);
 Cache->Humans.Sort([](const FNXTHumanRankingRecord& A,const FNXTHumanRankingRecord& B){return A.User<B.User;});
 TArray<uint8> Bytes;ISaveGameSystem* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();
 if(!System||!UGameplayStatics::SaveGameToMemory(Cache,Bytes)||Bytes.Num()>MaxCacheBytes)
 {PersistenceError=TEXT("Ranking cache serialization failed or exceeded 32 MiB; authoritative account saves are retained.");return;}
 const FString Slot=CacheSlot(Cache->Generation);
 const auto Result=NXTAccountWritePolicy::WriteVerified(
  [&](){return System->SaveGame(false,*Slot,0,Bytes);},
  [&](){TArray<uint8> Read;return System->LoadGame(false,*Slot,0,Read)&&Read==Bytes;},
  [&](){return NXTAccountWritePolicy::ClassifyExistence(System->DoesSaveGameExistWithResult(*Slot,0))==NXTAccountWritePolicy::ESlotState::Absent;},
  [&](){return System->DeleteGame(false,*Slot,0);});
 if(Result==NXTAccountWritePolicy::EOutcome::Committed){CacheGeneration=Cache->Generation;bDirty=false;PersistenceError.Reset();}
 else PersistenceError=TEXT("The derived ranking cache could not be saved; the next host rebuild uses authoritative account saves.");
}
bool UNXTRankingSubsystem::Tick(float)
{
 if(!IsHost())return true;
 if(bRebuilding)RebuildBatch();
 const double Now=FPlatformTime::Seconds();if(bReady&&bDirty&&Now>=NextSave){NextSave=Now+5.;SaveCache();}
 return true;
}
void UNXTRankingSubsystem::RefreshMixed()
{
 const double Now=FPlatformTime::Seconds();if(Now-MixedAt<1)return;
 Mixed.Empty();Statistics=FNXTRankingPage();Mixed.Reserve(Humans.Num()+NXTRankingRules::MaxRivals);
 for(const auto& Pair:Humans)Mixed.Add(HumanView(Pair.Value));
 if(auto* Rivals=GetWorld()->GetSubsystem<UNXTRivalSubsystem>())
 {
  const auto Bots=Rivals->SnapshotCompetition();Statistics.RivalPopulation=Bots.Num();double Sum=0;
  for(const auto& Bot:Bots)
  {
   Mixed.Add(RivalView(Bot));Sum+=Bot.Rating;Statistics.TopRivalRating=FMath::Max(Statistics.TopRivalRating,Bot.Rating);
   Statistics.TotalRivalWins+=Bot.Wins;Statistics.TotalRivalLosses+=Bot.Losses;
  }
  if(!Bots.IsEmpty())Statistics.AverageRivalRating=float(FMath::RoundToInt(Sum/Bots.Num()*10.))/10.f;
 }
 Mixed.Sort(RankedBefore);MixedAt=Now;
}
bool UNXTRankingSubsystem::BuildPage(const FNXTProfile& Profile,int32 Page,bool bPersonal,FNXTRankingPage& Out,FString& Error)
{
 Out=FNXTRankingPage();Error.Reset();
 if(!IsHost()){Error=TEXT("Rankings are available from the authoritative host only.");return false;}
 if(!bStarted){StartRebuild();RebuildBatch();}
 else if(!bReady&&!bRebuilding&&!RebuildError.IsEmpty())
 {const FString Previous=RebuildError;RebuildAttempts=0;StartRebuild();Error=Previous;return false;}
 if(!bReady){Error=RebuildError.IsEmpty()?FString::Printf(TEXT("Loading offline rankings (%d accounts checked). Refresh shortly."),ScanOffset):RebuildError;return false;}
 if(!ValidateRivalries(Profile,Error))return false;
 RefreshMixed();Out=Statistics;Out.bPersonal=bPersonal;Out.HumanRank=1;
 const FString Self=TEXT("human:")+Profile.DisplayName.ToLower();
 for(const auto& Entry:Mixed)if(Entry.StableId!=Self&&Entry.Rating>Profile.CompetitiveRating)++Out.HumanRank;
 if(!bPersonal)
 {
  Out.Total=Mixed.Num();Out.Page=NXTRankingRules::PageFor(Page,Out.Total);
  const int32 Begin=Out.Page*NXTRankingRules::PageSize;
  for(int32 I=Begin;I<FMath::Min(Begin+NXTRankingRules::PageSize,Mixed.Num());++I)Out.Entries.Add(Mixed[I]);
  return true;
 }
 TArray<FNXTRivalryView> Personal;Personal.Reserve(Profile.Rivalries.Num());
 auto* Rivals=GetWorld()->GetSubsystem<UNXTRivalSubsystem>();
 for(const auto& Pair:Profile.Rivalries)
 {
  FNXTRivalryView View;FNXTRivalView Bot;
  if(Rivals&&Rivals->GetCompetitionRival(Pair.Key,Bot))View.Trainer=RivalView(Bot);
  else {View.Trainer.StableId=TEXT("rival:")+FString::FromInt(Pair.Key);View.Trainer.RivalId=Pair.Key;View.Trainer.Name=TEXT("Rival ")+FString::FromInt(Pair.Key);View.Trainer.bAutonomous=true;View.Trainer.bBusy=true;View.Trainer.Tier=TEXT("Inactive");}
  View.Battles=Pair.Value.Battles;View.HumanWins=Pair.Value.HumanWins;View.BotWins=Pair.Value.BotWins;
  View.Rivalry=Pair.Value.Rivalry;View.LastBattle=Pair.Value.LastBattle;Personal.Add(MoveTemp(View));
 }
 Personal.Sort([](const FNXTRivalryView& A,const FNXTRivalryView& B)
 {if(A.Rivalry!=B.Rivalry)return A.Rivalry>B.Rivalry;if(A.Trainer.Rating!=B.Trainer.Rating)return A.Trainer.Rating>B.Trainer.Rating;return A.Trainer.RivalId<B.Trainer.RivalId;});
 Out.Total=Personal.Num();Out.Page=NXTRankingRules::PageFor(Page,Out.Total);const int32 Begin=Out.Page*NXTRankingRules::PageSize;
 for(int32 I=Begin;I<FMath::Min(Begin+NXTRankingRules::PageSize,Personal.Num());++I)Out.Rivalries.Add(Personal[I]);
 return true;
}
