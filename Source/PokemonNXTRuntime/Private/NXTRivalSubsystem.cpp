#include "NXTRivalSubsystem.h"
#include "NXTRivalActor.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "NXTGameplay.h"
#include "NXTFieldGameplay.h"
#include "NXTPlayerPawn.h"
#include "NXTGameMode.h"
#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <cstdio>
#endif

DEFINE_LOG_CATEGORY_STATIC(LogNXTRivals,Log,All);
namespace
{
using FCompactWriter = TJsonWriter<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>;
uint32 NextRandom(uint32& Seed) { Seed = Seed * 1664525u + 1013904223u; return Seed; }
double NowSeconds()
{
 // Persist epoch-shaped times but advance from the monotonic clock while the
 // host runs. An NTP/manual wall-clock change must not freeze active rivals.
 static const double Epoch=[](){const FDateTime Now=FDateTime::UtcNow();return double(Now.ToUnixTimestamp())+Now.GetMillisecond()/1000.0;}();
 static const double Started=FPlatformTime::Seconds();
 return Epoch+(FPlatformTime::Seconds()-Started);
}
int32 SaturatingIncrement(int32 N) { return N < MAX_int32 ? N + 1 : MAX_int32; }
FString RivalLabel(const UNXTWorldData* Data,const TCHAR* Catalog,const FString& Key)
{const TSharedPtr<FJsonObject>* Table=nullptr;const TSharedPtr<FJsonObject>* Entry=nullptr;FString Name;if(Data&&Data->Root&&Data->Root->TryGetObjectField(Catalog,Table)&&(*Table)->TryGetObjectField(Key,Entry)&&(*Entry)->TryGetStringField(TEXT("name"),Name))return Name;return Key;}
bool SafeText(const FString& Text, int32 Max, bool bEmpty = false)
{
 if ((!bEmpty && Text.IsEmpty()) || Text.Len() > Max) return false;
 for (TCHAR C : Text) if (C < 32 || C > 126) return false;
 return true;
}
bool Integer(const TSharedPtr<FJsonObject>& O,const TCHAR* K,int32& Out,int32 Min,int32 Max)
{
 double N = 0;
 if (!O->TryGetNumberField(K,N) || !FMath::IsFinite(N) || N < Min || N > Max || N != FMath::FloorToDouble(N)) return false;
 Out = int32(N); return true;
}
bool TimeValue(const TSharedPtr<FJsonObject>& O,const TCHAR* K,double& Out)
{
 return O->TryGetNumberField(K,Out) && FMath::IsFinite(Out) && Out >= 0 && Out <= 1000000000000.0;
}
TArray<TSharedPtr<FJsonValue>> IntValues(const TArray<int32>& Values)
{
 TArray<TSharedPtr<FJsonValue>> Out;for(int32 V:Values)Out.Add(MakeShared<FJsonValueNumber>(V));return Out;
}
TArray<TSharedPtr<FJsonValue>> StringValues(const TArray<FString>& Values)
{
 TArray<TSharedPtr<FJsonValue>> Out;for(const FString& V:Values)Out.Add(MakeShared<FJsonValueString>(V));return Out;
}
TSharedPtr<FJsonValue> CompactCreature(const FNXTCreature& C)
{
 TArray<TSharedPtr<FJsonValue>> A;
 auto S=[&](const FString& V){A.Add(MakeShared<FJsonValueString>(V));};
 auto N=[&](double V){A.Add(MakeShared<FJsonValueNumber>(V));};
 auto I=[&](const TArray<int32>& V){A.Add(MakeShared<FJsonValueArray>(IntValues(V)));};
 S(C.Id);S(C.Species);S(C.Variety);N(C.Level);N(C.Experience);N(C.HP);N(C.MaxHP);
 I(C.Moves);I(C.PP);I(C.IVs);I(C.EVs);N(C.Nature);N(C.Friendship);N(C.SleepTurns);I(C.PendingMoves);
 S(C.Status);S(C.HeldItem);I(C.PPUps);N(double(C.Personality));N(C.AbilitySlot);
 S(C.OriginalTrainer);S(C.CaptureBall);S(C.HeldSource);N(C.HeldItemId);S(C.HeldMail);I(C.Condition);
 A.Add(MakeShared<FJsonValueArray>(StringValues(C.PendingMoveSources)));I(C.PendingMoveLevels);
 return MakeShared<FJsonValueArray>(A);
}
TSharedRef<FJsonObject> RecordJson(const FNXTRivalRecord& R,bool bIncludeCreatures=true)
{
 auto O=MakeShared<FJsonObject>();
 O->SetNumberField(TEXT("id"),R.Id);O->SetStringField(TEXT("name"),R.Profile.DisplayName);
 O->SetStringField(TEXT("region"),R.Profile.Region);O->SetStringField(TEXT("map"),R.Profile.MapId);
 O->SetNumberField(TEXT("x"),R.Profile.Tile.X);O->SetNumberField(TEXT("y"),R.Profile.Tile.Y);
 O->SetNumberField(TEXT("rating"),R.Rating);O->SetNumberField(TEXT("wins"),R.Wins);O->SetNumberField(TEXT("losses"),R.Losses);
 O->SetNumberField(TEXT("seed"),double(R.Seed));O->SetNumberField(TEXT("travel"),R.TravelCount);
 O->SetNumberField(TEXT("nextTravel"),R.NextTravel);O->SetNumberField(TEXT("nextAction"),R.NextAction);
 O->SetNumberField(TEXT("entered"),R.MapEnteredAt);O->SetNumberField(TEXT("nextRanked"),R.NextRanked);O->SetNumberField(TEXT("nextField"),R.NextField);
 O->SetNumberField(TEXT("mapWins"),R.MapWildWins);O->SetNumberField(TEXT("wildLosses"),R.ConsecutiveWildLosses);
 O->SetNumberField(TEXT("direction"),R.Direction);O->SetNumberField(TEXT("money"),R.Profile.Money);
 O->SetNumberField(TEXT("balls"),R.Profile.Bag.FindRef(TEXT("pokeball")));
 O->SetNumberField(TEXT("potions"),R.Profile.Bag.FindRef(TEXT("potion")));
 TArray<TSharedPtr<FJsonValue>> Party,Storage;
 if(bIncludeCreatures)
 {
  for(const auto& C:R.Profile.Party)Party.Add(CompactCreature(C));
  for(const auto& C:R.Profile.Storage)Storage.Add(CompactCreature(C));
 }
 O->SetArrayField(TEXT("party"),Party);O->SetArrayField(TEXT("storage"),Storage);return O;
}
bool ParseCompactCreature(const TSharedPtr<FJsonValue>& Value,FNXTCreature& C)
{
 if(!Value.IsValid()||Value->Type!=EJson::Array)return false;
 const auto& A=Value->AsArray();if(A.Num()!=28)return false;
 auto S=[&](int32 I,FString& V){return A[I]->TryGetString(V);};
 auto N=[&](int32 I,int32& V,int32 Min,int32 Max){double X=0;if(!A[I]->TryGetNumber(X)||!FMath::IsFinite(X)||X<Min||X>Max||X!=FMath::FloorToDouble(X))return false;V=int32(X);return true;};
 auto IA=[&](int32 I,TArray<int32>& Out,int32 Min,int32 Max,int32 LowCount,int32 HighCount)
 {
  if(A[I]->Type!=EJson::Array)return false;const auto& Values=A[I]->AsArray();
  if(Values.Num()<LowCount||Values.Num()>HighCount)return false;
  for(const auto& V:Values){double X=0;if(!V->TryGetNumber(X)||!FMath::IsFinite(X)||X<Min||X>Max||X!=FMath::FloorToDouble(X))return false;Out.Add(int32(X));}return true;
 };
 if(!S(0,C.Id)||!S(1,C.Species)||!S(2,C.Variety)||!N(3,C.Level,1,100)||!N(4,C.Experience,0,MAX_int32)||
    !N(5,C.HP,0,9999)||!N(6,C.MaxHP,1,9999)||!IA(7,C.Moves,1,65535,0,4)||!IA(8,C.PP,0,99,0,4)||
    !IA(9,C.IVs,0,31,6,6)||!IA(10,C.EVs,0,255,6,6)||!N(11,C.Nature,0,24)||!N(12,C.Friendship,0,255)||
    !N(13,C.SleepTurns,0,10)||!IA(14,C.PendingMoves,1,65535,0,100)||!S(15,C.Status)||!S(16,C.HeldItem)||
    !IA(17,C.PPUps,0,3,0,4)||!N(19,C.AbilitySlot,0,1)||!S(20,C.OriginalTrainer)||!S(21,C.CaptureBall)||
    !S(22,C.HeldSource)||!N(23,C.HeldItemId,0,65535)||!S(24,C.HeldMail)||!IA(25,C.Condition,0,255,0,6)||
    !IA(27,C.PendingMoveLevels,0,100,0,100)||A[26]->Type!=EJson::Array)return false;
 double Personality=0;if(!A[18]->TryGetNumber(Personality)||!FMath::IsFinite(Personality)||Personality<0||Personality>double(MAX_uint32)||Personality!=FMath::FloorToDouble(Personality))return false;
 C.Personality=int64(Personality);const auto& Sources=A[26]->AsArray();if(Sources.Num()>100)return false;
 for(const auto& V:Sources){FString Source;if(!V->TryGetString(Source)||!SafeText(Source,32,true))return false;C.PendingMoveSources.Add(Source);}
 return true;
}
bool ParseCreature(const TSharedPtr<FJsonObject>& O,FNXTCreature& C)
{
 if (!O.IsValid() || !O->TryGetStringField(TEXT("id"),C.Id) || !O->TryGetStringField(TEXT("species"),C.Species) ||
     !O->TryGetStringField(TEXT("variety"),C.Variety) || !O->TryGetStringField(TEXT("status"),C.Status) ||
     !O->TryGetStringField(TEXT("held"),C.HeldItem) || !Integer(O,TEXT("level"),C.Level,1,100) ||
     !Integer(O,TEXT("xp"),C.Experience,0,MAX_int32) || !Integer(O,TEXT("hp"),C.HP,0,9999) ||
     !Integer(O,TEXT("maxHp"),C.MaxHP,1,9999) || !Integer(O,TEXT("nature"),C.Nature,0,24) ||
     !Integer(O,TEXT("friendship"),C.Friendship,0,255) || !Integer(O,TEXT("sleep"),C.SleepTurns,0,10)) return false;
 auto ParseIntArray=[&O](const TCHAR* Key,TArray<int32>& Out,int32 Min,int32 Max,int32 MinCount,int32 MaxCount)
 {
  const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
  if (!O->TryGetArrayField(Key,Values) || Values->Num()<MinCount || Values->Num()>MaxCount) return false;
  for (const auto& V : *Values)
  {
   double N=0;if (!V->TryGetNumber(N) || !FMath::IsFinite(N) || N<Min || N>Max || N!=FMath::FloorToDouble(N)) return false;
   Out.Add(int32(N));
  }
  return true;
 };
 if (!ParseIntArray(TEXT("ivs"),C.IVs,0,31,6,6) || !ParseIntArray(TEXT("evs"),C.EVs,0,255,6,6) ||
     !ParseIntArray(TEXT("pending"),C.PendingMoves,1,65535,0,100)) return false;
 const TArray<TSharedPtr<FJsonValue>>* Moves = nullptr;
 const TArray<TSharedPtr<FJsonValue>>* PP = nullptr;
 if (!O->TryGetArrayField(TEXT("moves"),Moves) || !O->TryGetArrayField(TEXT("pp"),PP) || Moves->Num()>4 || Moves->Num()!=PP->Num()) return false;
 for (int32 I=0; I<Moves->Num(); ++I)
 {
  double M=0,P=0;
  if (!(*Moves)[I]->TryGetNumber(M) || !(*PP)[I]->TryGetNumber(P) || !FMath::IsFinite(M) || !FMath::IsFinite(P) ||
      M < 1 || M > 65535 || P < 0 || P > 99 || M != FMath::FloorToDouble(M) || P != FMath::FloorToDouble(P)) return false;
  C.Moves.Add(int32(M)); C.PP.Add(int32(P));
 }
 return true;
}
bool ParseRecord(const TSharedPtr<FJsonObject>& O,FNXTRivalRecord& R)
{
 static const TSet<FString> Allowed={TEXT("id"),TEXT("name"),TEXT("region"),TEXT("map"),TEXT("x"),TEXT("y"),TEXT("rating"),TEXT("wins"),TEXT("losses"),TEXT("seed"),TEXT("travel"),TEXT("nextTravel"),TEXT("nextAction"),TEXT("nextRanked"),TEXT("nextField"),TEXT("entered"),TEXT("mapWins"),TEXT("wildLosses"),TEXT("direction"),TEXT("money"),TEXT("balls"),TEXT("potions"),TEXT("party"),TEXT("storage")};
 if(!O.IsValid())return false;for(const auto& Pair:O->Values)if(!Allowed.Contains(FString(*Pair.Key)))return false;
 double Seed=0; int32 Balls=0;
 if (!O.IsValid() || !Integer(O,TEXT("id"),R.Id,1,5000) || !O->TryGetStringField(TEXT("name"),R.Profile.DisplayName) ||
     !O->TryGetStringField(TEXT("region"),R.Profile.Region) || !O->TryGetStringField(TEXT("map"),R.Profile.MapId) ||
     !Integer(O,TEXT("x"),R.Profile.Tile.X,0,65535) || !Integer(O,TEXT("y"),R.Profile.Tile.Y,0,65535) ||
     !Integer(O,TEXT("rating"),R.Rating,0,10000) || !Integer(O,TEXT("wins"),R.Wins,0,MAX_int32) ||
     !Integer(O,TEXT("losses"),R.Losses,0,MAX_int32) || !Integer(O,TEXT("travel"),R.TravelCount,0,MAX_int32) ||
     !Integer(O,TEXT("direction"),R.Direction,0,3) || !Integer(O,TEXT("money"),R.Profile.Money,0,MAX_int32) ||
     !Integer(O,TEXT("balls"),Balls,0,999) || !TimeValue(O,TEXT("nextTravel"),R.NextTravel) ||
     !TimeValue(O,TEXT("nextAction"),R.NextAction) || !O->TryGetNumberField(TEXT("seed"),Seed) ||
     !FMath::IsFinite(Seed) || Seed<0 || Seed>double(MAX_uint32) || Seed != FMath::FloorToDouble(Seed)) return false;
 R.Seed=uint32(Seed); R.Profile.Bag.Add(TEXT("pokeball"),Balls);
 const TArray<TSharedPtr<FJsonValue>>* Party=nullptr;
 if (!O->TryGetArrayField(TEXT("party"),Party) || Party->Num()<1 || Party->Num()>6) return false;
 for (const auto& P : *Party)
 {
  FNXTCreature C;
  if (P->Type==EJson::Array ? !ParseCompactCreature(P,C) : !ParseCreature(P->AsObject(),C)) return false;
  R.Profile.Party.Add(MoveTemp(C));
 }
 const TArray<TSharedPtr<FJsonValue>>* Storage=nullptr;
 if(O->TryGetArrayField(TEXT("storage"),Storage))
 {
  if(Storage->Num()+R.Profile.Party.Num()>UNXTRivalSubsystem::MaxOwned)return false;
  for(const auto& V:*Storage){FNXTCreature C;if(!ParseCompactCreature(V,C))return false;R.Profile.Storage.Add(MoveTemp(C));}
 }
 int32 Potions=0;
 if(O->HasField(TEXT("potions"))&&!Integer(O,TEXT("potions"),Potions,0,999))return false;
 R.Profile.Bag.Add(TEXT("potion"),Potions);
 if(O->HasField(TEXT("entered"))&&!TimeValue(O,TEXT("entered"),R.MapEnteredAt))return false;
 if(O->HasField(TEXT("nextRanked"))&&!TimeValue(O,TEXT("nextRanked"),R.NextRanked))return false;
 if(O->HasField(TEXT("nextField"))&&!TimeValue(O,TEXT("nextField"),R.NextField))return false;
 if(O->HasField(TEXT("mapWins"))&&!Integer(O,TEXT("mapWins"),R.MapWildWins,0,MAX_int32))return false;
 if(O->HasField(TEXT("wildLosses"))&&!Integer(O,TEXT("wildLosses"),R.ConsecutiveWildLosses,0,MAX_int32))return false;
 FString Error; return UNXTRivalSubsystem::ValidateRecord(R,Error);
}
bool AtomicReplace(const FString& From,const FString& To)
{
#if PLATFORM_WINDOWS
 return ::MoveFileExW(*From,*To,MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
 FTCHARToUTF8 A(*From),B(*To);
 if (::rename(A.Get(),B.Get()) != 0) return false;
 FTCHARToUTF8 Parent(*FPaths::GetPath(To));
 int FD = ::open(Parent.Get(),O_RDONLY);
 if(FD<0)return false;
 const bool Flushed=::fsync(FD)==0;::close(FD);
 return Flushed;
#endif
}
}

bool UNXTRivalSubsystem::ValidateRecord(const FNXTRivalRecord& R,FString& Error)
{
 auto Fail=[&Error](const TCHAR* E){Error=E; return false;};
 if (R.Id<1 || R.Id>MaxPopulation || R.Profile.DisplayName != FString::Printf(TEXT("NXTBot%04d"),R.Id) ||
     !SafeText(R.Profile.MapId,64) || (R.Profile.Region!=TEXT("Kanto") && R.Profile.Region!=TEXT("Johto")) ||
     R.Profile.Tile.X<0 || R.Profile.Tile.X>65535 || R.Profile.Tile.Y<0 || R.Profile.Tile.Y>65535 ||
     R.Rating<0 || R.Rating>10000 || R.Wins<0 || R.Losses<0 || R.TravelCount<0 ||
     !FMath::IsFinite(R.NextTravel) || !FMath::IsFinite(R.NextAction) || R.NextTravel<0 || R.NextAction<0 ||
     R.NextTravel>1000000000000.0 || R.NextAction>1000000000000.0 || R.Direction<0 || R.Direction>3 ||
     R.Profile.Party.Num()<1 || R.Profile.Party.Num()>MaxParty || R.Profile.Party.Num()+R.Profile.Storage.Num()>MaxOwned || R.Profile.Money<0 ||
     R.Profile.Bag.FindRef(TEXT("pokeball"))<0 || R.Profile.Bag.FindRef(TEXT("pokeball"))>999 ||
     R.Profile.Bag.FindRef(TEXT("potion"))<0 || R.Profile.Bag.FindRef(TEXT("potion"))>999 ||
     !FMath::IsFinite(R.MapEnteredAt)||R.MapEnteredAt<0||R.MapEnteredAt>1000000000000.0||
     !FMath::IsFinite(R.NextRanked)||R.NextRanked<0||R.NextRanked>1000000000000.0||
     !FMath::IsFinite(R.NextField)||R.NextField<0||R.NextField>1000000000000.0||R.MapWildWins<0||R.ConsecutiveWildLosses<0)
  return Fail(TEXT("Invalid or out-of-bounds rival record."));
 TSet<FString> Ids;
 static const TSet<FString> Varieties={TEXT("normal"),TEXT("shiny"),TEXT("ancient"),TEXT("metallic"),TEXT("mystic"),TEXT("shadow")};
 TArray<const FNXTCreature*> Owned;for(const auto& C:R.Profile.Party)Owned.Add(&C);for(const auto& C:R.Profile.Storage)Owned.Add(&C);
 for (const FNXTCreature* Pointer : Owned)
 {
  const FNXTCreature& C=*Pointer;
  if (!SafeText(C.Id,64) || Ids.Contains(C.Id) || !SafeText(C.Species,64) || !Varieties.Contains(C.Variety) ||
      !SafeText(C.Status,24,true) || !SafeText(C.HeldItem,64,true) || C.Level<1 || C.Level>100 ||
      C.Experience<0 || C.MaxHP<1 || C.MaxHP>9999 || C.HP<0 || C.HP>C.MaxHP || C.Moves.Num()>4 || C.PP.Num()!=C.Moves.Num())
   return Fail(TEXT("Invalid or out-of-bounds rival team."));
  Ids.Add(C.Id);
  if(C.Personality<0||C.Personality>MAX_uint32||C.AbilitySlot<0||C.AbilitySlot>1||C.PPUps.Num()>4||
     !SafeText(C.OriginalTrainer,64,true)||!SafeText(C.CaptureBall,64,true)||!SafeText(C.HeldSource,32,true)||
     C.HeldItemId<0||C.HeldItemId>65535||!SafeText(C.HeldMail,512,true)||C.Condition.Num()>6||
     C.PendingMoveSources.Num()>100||C.PendingMoveLevels.Num()>100)return Fail(TEXT("Invalid rival mechanical state."));
  for(int32 V:C.PPUps)if(V<0||V>3)return Fail(TEXT("Invalid PP Ups."));
  for(int32 V:C.Condition)if(V<0||V>255)return Fail(TEXT("Invalid condition."));
  for(int32 V:C.PendingMoveLevels)if(V<0||V>100)return Fail(TEXT("Invalid pending move level."));
  for(const auto& V:C.PendingMoveSources)if(!SafeText(V,32,true))return Fail(TEXT("Invalid pending move source."));

  if (C.IVs.Num()!=6 || C.EVs.Num()!=6 || C.Nature<0 || C.Nature>24 || C.Friendship<0 || C.Friendship>255 ||
      C.SleepTurns<0 || C.SleepTurns>10 || C.PendingMoves.Num()>100) return Fail(TEXT("Invalid rival growth fields."));
  int32 EVTotal=0;
  for (int32 I=0;I<6;++I) {if (C.IVs[I]<0 || C.IVs[I]>31 || C.EVs[I]<0 || C.EVs[I]>255) return Fail(TEXT("Invalid rival IV/EV."));EVTotal+=C.EVs[I];}
  if (EVTotal>510) return Fail(TEXT("Rival EV total exceeds 510."));
  for (int32 Move : C.PendingMoves) if (Move<1 || Move>65535) return Fail(TEXT("Invalid pending rival move."));
  for (int32 I=0;I<C.Moves.Num();++I) if (C.Moves[I]<1 || C.Moves[I]>65535 || C.PP[I]<0 || C.PP[I]>99)
   return Fail(TEXT("Invalid rival move or PP."));
  FString Encoded;auto Writer=TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Encoded);
  if(!FJsonSerializer::Serialize(CompactCreature(C)->AsArray(),Writer)||FTCHARToUTF8(*Encoded).Length()>NXTRivalRules::MaxCreatureBytes)
   return Fail(TEXT("Current rival creature exceeds the 2048-byte mechanical-state limit."));
 }
 return true;
}

static FNXTRivalWriteResult WriteRecordFile(const FString& Path,const TArray<FNXTRivalRecord>& Snapshot,int32 FirstId)
{
 const int32 MaxPopulation=int32(NXTRivalRules::RivalsPerShard);const int32 MaxRecordBytes=int32(NXTRivalRules::MaxRecordBytes);const int64 MaxSnapshotBytes=int64(NXTRivalRules::MaxShardBytes);
 FNXTRivalWriteResult Result;
 if(Snapshot.Num()>MaxPopulation){Result.Error=TEXT("A rival shard cannot contain more than 100 records.");return Result;}
 auto& Files=FPlatformFileManager::Get().GetPlatformFile();
 if(!Files.CreateDirectoryTree(*FPaths::GetPath(Path))){Result.Error=TEXT("Rival save directory unavailable.");return Result;}
 const FString Temp=Path+TEXT(".tmp");TUniquePtr<IFileHandle> Handle(Files.OpenWrite(*Temp,false,false));
 auto Fail=[&](const TCHAR* Error){Result.Error=Error;Handle.Reset();Files.DeleteFile(*Temp);return Result;};
 if(!Handle)return Fail(TEXT("Cannot open rival snapshot temporary file."));
 auto Write=[&](const FString& Text)
 {
  FTCHARToUTF8 B(*Text);if(Result.Bytes+B.Length()>MaxSnapshotBytes)return false;
  if(!Handle->Write(reinterpret_cast<const uint8*>(B.Get()),B.Length()))return false;Result.Bytes+=B.Length();return true;
 };
 if(!Write(FString::Printf(TEXT("{\"schema\":2,\"first\":%d,\"records\":[\n"),FirstId)))return Fail(TEXT("Cannot write snapshot header."));
 for(int32 I=0;I<Snapshot.Num();++I)
 {
  const auto& R=Snapshot[I];
  if(R.Id!=FirstId+I||!UNXTRivalSubsystem::ValidateRecord(R,Result.Error))return Fail(TEXT("Invalid rival state; previous snapshot retained."));
  // Check each independent reservation before constructing one record DOM.
  FString Metadata;FJsonSerializer::Serialize(RecordJson(R,false),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Metadata));
  if(FTCHARToUTF8(*Metadata).Length()>NXTRivalRules::MaxMetadataBytes)return Fail(TEXT("Rival metadata exceeds reserved bounds."));
  TArray<const FNXTCreature*> Owned;for(const auto& C:R.Profile.Party)Owned.Add(&C);for(const auto& C:R.Profile.Storage)Owned.Add(&C);
  for(const auto* C:Owned)
  {
   FString Encoded;auto Writer=TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Encoded);
   if(!FJsonSerializer::Serialize(CompactCreature(*C)->AsArray(),Writer)||FTCHARToUTF8(*Encoded).Length()>NXTRivalRules::MaxCreatureBytes)
    return Fail(TEXT("Rival creature exceeds reserved bounds; previous snapshot retained."));
  }
  FString Encoded;
  if(!FJsonSerializer::Serialize(RecordJson(R),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Encoded)))return Fail(TEXT("Rival serialization failed."));
  if(FTCHARToUTF8(*Encoded).Length()>MaxRecordBytes||!Write((I?TEXT(",\n"):TEXT(""))+Encoded))return Fail(TEXT("Rival shard exceeds 25 MiB or write failed; previous snapshot retained."));
 }
 if(!Write(TEXT("\n]}"))||!Handle->Flush(true))return Fail(TEXT("Rival write/flush failed; previous snapshot retained."));
 Handle.Reset();
 if(!AtomicReplace(Temp,Path))return Fail(TEXT("Rival replacement or directory flush failed; current files retained for recovery."));
 Result.bSuccess=true;return Result;
}
static bool ReadRecordFile(const FString& Path,TArray<FNXTRivalRecord>& Out,FString& Error,int32 ExpectedFirst,int32 ExpectedCount,bool bLegacy)
{
 const int64 MaxSnapshotBytes=int64(bLegacy?NXTRivalRules::MaxSnapshotBytes:NXTRivalRules::MaxShardBytes);
 auto& Files=FPlatformFileManager::Get().GetPlatformFile();const int64 Size=Files.FileSize(*Path);
 if(Size<0||Size>MaxSnapshotBytes){Error=bLegacy?TEXT("Legacy rival save missing or exceeds 32 MiB."):TEXT("Rival shard missing or exceeds 25 MiB.");return false;}
 TUniquePtr<IFileHandle> Handle(Files.OpenRead(*Path));if(!Handle){Error=TEXT("Cannot open rival save.");return false;}
 int64 Remaining=Size;TArray<FNXTRivalRecord> Loaded;
 const auto Stream=NXTRivalRules::ReadRecordStream([&](char* Buffer,std::size_t Capacity)->std::size_t
 {
  const auto Count=FMath::Min<int64>(Remaining,int64(Capacity));if(Count<=0)return 0;
  if(!Handle->Read(reinterpret_cast<uint8*>(Buffer),Count)){Remaining=-1;return 0;}Remaining-=Count;return std::size_t(Count);
 },[&](const std::string& Text)
 {
  if(Loaded.Num()>=(bLegacy?UNXTRivalSubsystem::MaxPopulation:int32(NXTRivalRules::RivalsPerShard)))return false;
  TSharedPtr<FJsonObject> Object;const FString Json=UTF8_TO_TCHAR(Text.c_str());
  if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Object)||!Object.IsValid())return false;
  FNXTRivalRecord R;if(!ParseRecord(Object,R)||R.Id!=Loaded.Num()+ExpectedFirst)return false;
  Loaded.Add(MoveTemp(R));return true;
 });
 if(!Stream.Ok||Remaining!=0){Error=TEXT("Invalid rival save; file retained: ")+FString(UTF8_TO_TCHAR(Stream.Error.c_str()));return false;}
 TSharedPtr<FJsonObject> Envelope;const FString Json=UTF8_TO_TCHAR(Stream.Envelope.c_str());int32 Schema=0;
 if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Envelope)||!Envelope.IsValid()||
    Envelope->Values.Num()!=(bLegacy?2:3)||!Integer(Envelope,TEXT("schema"),Schema,bLegacy?1:2,2)||!Envelope->HasTypedField<EJson::Array>(TEXT("records")))
 {Error=TEXT("Unsupported rival save envelope; file retained.");return false;}
 int32 First=ExpectedFirst;
 if(!bLegacy&&(!Integer(Envelope,TEXT("first"),First,1,5000)||First!=ExpectedFirst||
    !NXTRivalRules::ValidCommittedShardPrefix(std::size_t(Loaded.Num()),std::size_t(ExpectedCount))))
 {Error=TEXT("Rival shard identity/count mismatch; files retained.");return false;}
 // Only an intact, fully validated ordered suffix may be uncommitted. Missing
 // committed IDs and malformed suffixes still fail closed without touching disk.
 if(!bLegacy&&Loaded.Num()>ExpectedCount)Loaded.SetNum(ExpectedCount);
 Out=MoveTemp(Loaded);return true;
}
static FString ShardPath(const FString& IndexPath,int32 Shard)
{
 return FPaths::Combine(FPaths::GetPath(IndexPath),FString::Printf(TEXT("rivals_%02d.json"),Shard));
}
static FNXTRivalWriteResult WriteIndex(const FString& Path,int32 Count)
{
 FNXTRivalWriteResult Result;const FString Text=FString::Printf(TEXT("{\"schema\":3,\"count\":%d,\"shardSize\":100,\"shards\":%d}\n"),Count,int32(NXTRivalRules::ShardCount(Count)));
 const FString Temp=Path+TEXT(".tmp");auto& Files=FPlatformFileManager::Get().GetPlatformFile();
 if(!Files.CreateDirectoryTree(*FPaths::GetPath(Path))){Result.Error=TEXT("Cannot create rival index directory.");return Result;}
 FTCHARToUTF8 Bytes(*Text);Result.Bytes=Bytes.Length();TUniquePtr<IFileHandle> Handle(Files.OpenWrite(*Temp,false,false));
 if(!Handle||!Handle->Write(reinterpret_cast<const uint8*>(Bytes.Get()),Bytes.Length())||!Handle->Flush(true))
 {Result.Error=TEXT("Cannot write rival index; previous index retained.");Handle.Reset();Files.DeleteFile(*Temp);return Result;}
 Handle.Reset();Result.bSuccess=AtomicReplace(Temp,Path);if(!Result.bSuccess){Result.Error=TEXT("Cannot replace rival index.");Files.DeleteFile(*Temp);}return Result;
}
static bool ReadIndexCount(const FString& Path,int32& OutCount)
{
 auto& Files=FPlatformFileManager::Get().GetPlatformFile();const int64 Bytes=Files.FileSize(*Path);
 if(Bytes<0||Bytes>1024)return false;
 FString Text;TSharedPtr<FJsonObject> Index;int32 Schema=0,ShardSize=0,Shards=0;
 return FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Index)&&Index.IsValid()&&
  Index->Values.Num()==4&&Integer(Index,TEXT("schema"),Schema,3,3)&&Integer(Index,TEXT("count"),OutCount,0,5000)&&
  Integer(Index,TEXT("shardSize"),ShardSize,100,100)&&Integer(Index,TEXT("shards"),Shards,0,50)&&Shards==int32(NXTRivalRules::ShardCount(OutCount));
}
FNXTRivalWriteResult UNXTRivalSubsystem::WriteSnapshot(const FString& Path,const TArray<FNXTRivalRecord>& Snapshot)
{
 FNXTRivalWriteResult Result;
 if(Snapshot.Num()>MaxPopulation){Result.Error=TEXT("Rival population exceeds 5000.");return Result;}
 // Validate the full request before touching any current shard. No full JSON DOM.
 for(int32 I=0;I<Snapshot.Num();++I)
 {
  if(Snapshot[I].Id!=I+1){Result.Error=TEXT("Rival snapshot identities must be consecutive from 1.");return Result;}
  if(!ValidateRecord(Snapshot[I],Result.Error))return Result;
 }
 // Live settings retain inactive records and never shrink this count. For an
 // explicit smaller codec snapshot, commit its index first: an interruption
 // before truncation is then recoverable using the intact committed prefix.
 int32 PreviousCount=0;
 if(ReadIndexCount(Path,PreviousCount)&&Snapshot.Num()<PreviousCount)
 {
  const auto Reduced=WriteIndex(Path,Snapshot.Num());if(!Reduced.bSuccess)return Reduced;Result.Bytes+=Reduced.Bytes;
 }
 for(int32 Start=0;Start<Snapshot.Num();Start+=int32(NXTRivalRules::RivalsPerShard))
 {
  TArray<FNXTRivalRecord> Group;const int32 Count=FMath::Min(int32(NXTRivalRules::RivalsPerShard),Snapshot.Num()-Start);
  Group.Append(Snapshot.GetData()+Start,Count);
  const auto Written=WriteRecordFile(ShardPath(Path,Start/int32(NXTRivalRules::RivalsPerShard)),Group,Start+1);
  if(!Written.bSuccess)return Written;Result.Bytes+=Written.Bytes;
 }
 const auto Index=WriteIndex(Path,Snapshot.Num());if(!Index.bSuccess)return Index;Result.Bytes+=Index.Bytes;Result.bSuccess=true;return Result;
}
bool UNXTRivalSubsystem::ReadSnapshot(const FString& Path,TArray<FNXTRivalRecord>& Out,FString& Error)
{
 Error.Reset();
 auto& Files=FPlatformFileManager::Get().GetPlatformFile();const int64 Size=Files.FileSize(*Path);
 if(Size>=0&&Size<=1024)
 {
  FString Text;TSharedPtr<FJsonObject> Index;int32 Schema=0;
  if(FFileHelper::LoadFileToString(Text,*Path)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Index)&&Index.IsValid()&&Integer(Index,TEXT("schema"),Schema,3,3))
  {
   int32 Count=0,ShardSize=0,Shards=0;
   if(Index->Values.Num()!=4||!Integer(Index,TEXT("count"),Count,0,5000)||!Integer(Index,TEXT("shardSize"),ShardSize,100,100)||
      !Integer(Index,TEXT("shards"),Shards,0,int32(NXTRivalRules::MaxShards))||Shards!=int32(NXTRivalRules::ShardCount(Count)))
   {Error=TEXT("Invalid rival shard index; files retained.");return false;}
   TArray<FNXTRivalRecord> Loaded;Loaded.Reserve(Count);
   for(int32 S=0;S<Shards;++S)
   {
    TArray<FNXTRivalRecord> Group;const int32 First=S*100+1,Expected=FMath::Min(100,Count-S*100);
    if(!ReadRecordFile(ShardPath(Path,S),Group,Error,First,Expected,false))return false;
    Loaded.Append(MoveTemp(Group));
   }
   Out=MoveTemp(Loaded);return true;
  }
 }
 // Lossless migration input: older single-file schemas 1 and 2 remain readable.
 return ReadRecordFile(Path,Out,Error,1,-1,true);
}

bool UNXTRivalSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
 return Type==EWorldType::Game || Type==EWorldType::PIE;
}
TStatId UNXTRivalSubsystem::GetStatId() const
{
 RETURN_QUICK_DECLARE_CYCLE_STAT(UNXTRivalSubsystem,STATGROUP_Tickables);
}
bool UNXTRivalSubsystem::AcquireLease()
{
 auto& Files=FPlatformFileManager::Get().GetPlatformFile();
 if (!Files.CreateDirectoryTree(*FPaths::GetPath(SavePath))) return false;
 const FString LeasePath=SavePath+TEXT(".lock");
#if PLATFORM_WINDOWS
 HANDLE Handle=::CreateFileW(*LeasePath,GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if (Handle==INVALID_HANDLE_VALUE) return false;
 LeaseHandle=Handle;
#else
 FTCHARToUTF8 Path(*LeasePath);
 int FD=::open(Path.Get(),O_RDWR|O_CREAT,0600);
 if (FD<0) return false;
 if (::flock(FD,LOCK_EX|LOCK_NB)!=0) {::close(FD);return false;}
 LeaseHandle=reinterpret_cast<void*>(intptr_t(FD+1));
#endif
 return true;
}
void UNXTRivalSubsystem::ReleaseLease()
{
 if (!LeaseHandle) return;
#if PLATFORM_WINDOWS
 ::CloseHandle(LeaseHandle);
#else
 int FD=int(reinterpret_cast<intptr_t>(LeaseHandle))-1;
 ::flock(FD,LOCK_UN); ::close(FD);
#endif
 LeaseHandle=nullptr;
}
void UNXTRivalSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
 Super::OnWorldBeginPlay(InWorld);
 if (InWorld.GetNetMode()==NM_Client || !Cast<ANXTWorldGameMode>(InWorld.GetAuthGameMode()) || !InWorld.GetGameInstance()) return;
 Data=InWorld.GetGameInstance()->GetSubsystem<UNXTWorldData>();
 Gameplay=InWorld.GetGameInstance()->GetSubsystem<UNXTGameplay>();
 if (!Data || !Data->Root.IsValid() || !Gameplay) {PersistenceError=TEXT("Rival data or gameplay subsystem unavailable.");return;}
 SavePath=FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("PokemonNXT/Rivals/current.json")));
 if (!AcquireLease()) {PersistenceError=TEXT("Another host owns the rival save, or save folder is not writable.");UE_LOG(LogNXTRivals,Error,TEXT("%s"),*PersistenceError);return;}
 auto& Files=FPlatformFileManager::Get().GetPlatformFile();
 if(!Files.FileExists(*SavePath))
 {
  for(int32 S=0;S<int32(NXTRivalRules::MaxShards);++S)if(Files.FileExists(*ShardPath(SavePath,S)))
  {PersistenceError=TEXT("Rival index is missing while current shard files exist. Files retained; use Tools/recover_rival_index.py offline with a reviewed population count before restarting rivals.");UE_LOG(LogNXTRivals,Error,TEXT("%s"),*PersistenceError);ReleaseLease();return;}
 }
 if (Files.FileExists(*SavePath) && !ReadSnapshot(SavePath,Records,PersistenceError))
 {UE_LOG(LogNXTRivals,Error,TEXT("%s"),*PersistenceError);ReleaseLease();return;}
 // These are incomplete replacements from an interrupted writer, not archives.
 // Only remove them after acquiring the lease and validating the current state.
 Files.DeleteFile(*(SavePath+TEXT(".tmp")));
 for(int32 S=0;S<int32(NXTRivalRules::MaxShards);++S)Files.DeleteFile(*(ShardPath(SavePath,S)+TEXT(".tmp")));
 // Validate content references before activating. Never silently overwrite an incompatible save.
 const TSharedPtr<FJsonObject>* Species=nullptr;
 if (!Data->Root->TryGetObjectField(TEXT("species"),Species)) {PersistenceError=TEXT("Species catalog unavailable.");ReleaseLease();return;}
 for (const auto& R : Records)
 {
  if (!Data->Map(R.Profile.MapId).IsValid()) {PersistenceError=TEXT("Rival save references an unknown map.");ReleaseLease();return;}
  TArray<const FNXTCreature*> Owned;for(const auto& C:R.Profile.Party)Owned.Add(&C);for(const auto& C:R.Profile.Storage)Owned.Add(&C);
  for (const auto* C : Owned) if (!(*Species)->HasField(C->Species))
  {PersistenceError=TEXT("Rival save references an unknown species.");ReleaseLease();return;}
 }
 ActiveCount=FMath::Clamp(GetDefault<UNXTSettings>()->RivalCount,0,MaxPopulation);
 BuildTrainingCatalog();RebuildMapIndex(); SeedMissing(); RebuildMapIndex();
 GlobalOwned=0;for(const auto& R:Records)GlobalOwned+=R.Profile.Party.Num()+R.Profile.Storage.Num();
 const double Now=NowSeconds();
 for (int32 I=0;I<ActiveCount;++I)
 {
  auto& R=Records[I];
  // No multi-hour catch-up queue: each trainer resumes from its latest bounded state.
  R.NextAction=Now+(R.Id%30);
  R.NextRanked=Now+FMath::Clamp(R.NextRanked-Now,double(R.Id%90),255.);R.NextField=Now+(R.Id%45);
  R.MapEnteredAt=FMath::Clamp(R.MapEnteredAt,Now-86400.,Now);
  ClearHistories(R);
  R.NextTravel=Now+NXTRivalFieldRules::TravelDelay(R.Id,R.TravelCount,TravelSettings());
  Gameplay->HealParty(R.Profile);
 }
 bRunning=true; MarkDirty();
 RequestSave();
 UE_LOG(LogNXTRivals,Log,TEXT("Activated %d rivals, preserving %d records; current-state snapshots only."),ActiveCount,Records.Num());
}
void UNXTRivalSubsystem::Deinitialize()
{
 const bool WasRunning=bRunning; bRunning=false;
 CompletePendingWrite(true);
 if (WasRunning && bDirty && LeaseHandle)
 {
  const auto Result=WriteSnapshot(SavePath,Records);
  if (!Result.bSuccess) { UE_LOG(LogNXTRivals,Error,TEXT("Shutdown rival save failed: %s"),*Result.Error); }
 }
 for (auto& Pair : Proxies) if (IsValid(Pair.Value)) Pair.Value->Destroy();
 Proxies.Empty();
 if (IsValid(Gameplay)) for (const auto& R : Records) Gameplay->EndSession(R.Profile.DisplayName);
 WildBattles.Empty(); WildTurns.Empty();WildOwnedBefore.Empty();RecentOpponents.Empty(); Engaged.Empty(); EngagementOwners.Empty();Records.Empty();
 FieldRuntime.Empty();MaterializedCohorts.Empty();MaterializedLayouts.Empty();HumanPositions.Empty();NextObservedDeparture.Empty();Activity.Empty();
 ReleaseLease(); Super::Deinitialize();
}
void UNXTRivalSubsystem::SeedMissing()
{
 static const TCHAR* Starters[]={TEXT("fr_1"),TEXT("fr_4"),TEXT("fr_7"),TEXT("fr_152"),TEXT("fr_155"),TEXT("fr_158")};
 const double Now=NowSeconds();
 while (Records.Num()<ActiveCount)
 {
  FNXTRivalRecord R; R.Id=Records.Num()+1;
  R.Profile.DisplayName=FString::Printf(TEXT("NXTBot%04d"),R.Id);
  const FString Name=R.Profile.DisplayName;
  Gameplay->NewProfile(R.Profile,R.Id%2 ? TEXT("Kanto") : TEXT("Johto"),Starters[(R.Id*7)%6]);
  // Source bots use the same configured starting money/supplies and six-starter
  // selection as humans. Keep that initial identity; later partners are captures.
  R.Profile.DisplayName=Name;R.Profile.Appearance=R.Id%2?TEXT("red"):TEXT("leaf");R.Profile.Storage.Empty();
  R.Rating=850+(R.Id*29)%351; R.Seed=uint32(R.Id)*2654435761u;
  R.NextTravel=Now+NXTRivalFieldRules::TravelDelay(R.Id,R.TravelCount,TravelSettings()); R.NextAction=Now+R.Id%30;R.NextRanked=Now+R.Id%90;R.NextField=Now+R.Id%45;
  Relocate(R,Now);
  ByMap.FindOrAdd(R.Profile.MapId).Add(R.Id);
  Records.Add(MoveTemp(R));
 }
}
void UNXTRivalSubsystem::BuildTrainingCatalog()
{
 TrainingMaps.Empty();TrainingTiles.Empty();TrainingTerrain.Empty();FieldBlocked.Empty();TrainingProfiles.Empty();
 const TSharedPtr<FJsonObject>* Maps=nullptr;if(!Data->Root->TryGetObjectField(TEXT("maps"),Maps))return;
 TArray<FString> Keys;for(const auto& Entry:(*Maps)->Values)Keys.Add(FString(*Entry.Key));Keys.Sort();
 for(const auto& Key:Keys)
 {
  const auto Map=Data->Map(Key);if(!Map.IsValid())continue;
  const int32 Type=Map->GetIntegerField(TEXT("mapType"));const FString Name=Map->GetStringField(TEXT("name")).ToLower();
  bool Playable=true;Map->TryGetBoolField(TEXT("playable"),Playable);
  if(!Playable||Name.EndsWith(TEXT(" city"))||Name.EndsWith(TEXT(" town"))||Name.EndsWith(TEXT(" island")))continue;
  if(Type!=3&&Type!=4&&!(Type==1&&(Name.Contains(TEXT("route "))||Name.Contains(TEXT("forest"))||Name.Contains(TEXT("national park"))||Name.Contains(TEXT("ruins of alph")))))continue;
  const TArray<TSharedPtr<FJsonValue>>* Behaviors=nullptr;if(!Map->TryGetArrayField(TEXT("behavior"),Behaviors))continue;
  const int32 W=Map->GetIntegerField(TEXT("width")),H=Map->GetIntegerField(TEXT("height"));
  const TArray<TSharedPtr<FJsonValue>>* Zones=nullptr;Map->TryGetArrayField(TEXT("encounterZones"),Zones);
  const TArray<TSharedPtr<FJsonValue>>* Warps=nullptr;Map->TryGetArrayField(TEXT("warps"),Warps);
  TSet<FIntPoint> WarpTiles;if(Warps)for(const auto& V:*Warps){const auto O=V->AsObject();if(O.IsValid())WarpTiles.Add(FIntPoint(O->GetIntegerField(TEXT("x")),O->GetIntegerField(TEXT("y"))));}
  const TArray<TSharedPtr<FJsonValue>>* Objects=nullptr;if(Map->TryGetArrayField(TEXT("objects"),Objects))for(const auto& V:*Objects){const auto O=V->AsObject();if(O)WarpTiles.Add(FIntPoint(O->GetIntegerField(TEXT("x")),O->GetIntegerField(TEXT("y"))));}
  FieldBlocked.Add(Key,WarpTiles);
  TArray<FIntPoint> Tiles;TArray<float> Samples;TSet<FString> SeenRows;FNXTTrainingProfile Profile;
  for(int32 Y=0;Y<H;++Y)for(int32 X=0;X<W;++X)
  {
   const FIntPoint Tile(X,Y);const int32 Index=Y*W+X;if(!Behaviors->IsValidIndex(Index)||WarpTiles.Contains(Tile)||!Data->IsWalkable(Key,Tile))continue;
   auto Area=Map;
   if(Zones)for(const auto& V:*Zones)
   {
    const auto Zone=V->AsObject();const TArray<TSharedPtr<FJsonValue>>* Rect=nullptr;
    if(Zone.IsValid()&&Zone->TryGetArrayField(TEXT("rect"),Rect)&&Rect->Num()==4&&X>=(*Rect)[0]->AsNumber()&&Y>=(*Rect)[1]->AsNumber()&&X<(*Rect)[2]->AsNumber()&&Y<(*Rect)[3]->AsNumber()){Area=Zone;break;}
   }
   FString Terrain;Area->TryGetStringField(TEXT("encounterTerrain"),Terrain);const int32 B=int32((*Behaviors)[Index]->AsNumber());
   if(!(B==2||B==8||B==11||(Terrain==TEXT("floor")&&(B==0||B==7||(B>=32&&B<=39)))))continue;
   const TSharedPtr<FJsonObject>* Tables=nullptr;if(!Area->TryGetObjectField(TEXT("encounters"),Tables))continue;bool Eligible=false;
   for(const TCHAR* Method:{TEXT("land"),TEXT("land_morning"),TEXT("land_day"),TEXT("land_night")})
   {
    const TArray<TSharedPtr<FJsonValue>>* Slots=nullptr;if(!(*Tables)->TryGetArrayField(Method,Slots))continue;
    for(const auto& V:*Slots)
    {
     const auto Slot=V->AsObject();if(!Slot.IsValid())continue;Eligible=true;
     FString Row;FJsonSerializer::Serialize(Slot.ToSharedRef(),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Row));
     if(SeenRows.Contains(Row))continue;SeenRows.Add(Row);
     const float Low=Slot->GetNumberField(TEXT("min")),High=Slot->GetNumberField(TEXT("max"));
     Profile.Minimum=FMath::Min(Profile.Minimum,Low);Profile.Maximum=FMath::Max(Profile.Maximum,High);
     const int32 Weight=FMath::Clamp(Slot->GetIntegerField(TEXT("weight")),1,100);for(int32 I=0;I<Weight;++I)Samples.Add((Low+High)*.5f);
    }
   }
   if(Eligible)Tiles.Add(Tile);
  }
  if(Tiles.IsEmpty()||Samples.IsEmpty())continue;Samples.Sort();for(float V:Samples)Profile.Mean+=V;Profile.Mean/=Samples.Num();
  Profile.Q90=Samples[FMath::Min(Samples.Num()-1,int32((Samples.Num()-1)*.9))];
  auto& Terrain=TrainingTerrain.FindOrAdd(Key);for(FIntPoint Tile:Tiles)Terrain.Add(Tile);
  // Source training anchors are sampled to 128 points. Full terrain membership
  // stays separate so movement still recognizes grass between sample points.
  if(Tiles.Num()>128){TArray<FIntPoint> Sample;const int32 Stride=FMath::Max(1,Tiles.Num()/128);for(int32 I=0;I<Tiles.Num()&&Sample.Num()<128;I+=Stride)Sample.Add(Tiles[I]);Tiles=MoveTemp(Sample);}
  TrainingTiles.Add(Key,MoveTemp(Tiles));TrainingProfiles.Add(Key,Profile);
  TrainingMaps.FindOrAdd(Key.StartsWith(TEXT("kanto_"))?TEXT("Kanto"):TEXT("Johto")).Add(Key);
 }
}
NXTRivalFieldRules::TravelSettings UNXTRivalSubsystem::TravelSettings() const
{
 const auto* S=GetDefault<UNXTSettings>();NXTRivalFieldRules::TravelSettings T;
 T.Minimum=S->RivalTravelMinSeconds;T.Maximum=S->RivalTravelMaxSeconds;T.LossRetreats=S->RivalTravelLossRetreats;T.SafeMargin=S->RivalTravelSafeLevelMargin;T.ProgressMargin=S->RivalTravelProgressLevelMargin;T.WinTarget=S->RivalTravelMapWinTarget;T.MinimumDwell=S->RivalTravelMinDwellSeconds;T.RetreatDwell=S->RivalTravelRetreatDwellSeconds;T.Floor=S->RivalMapResidentFloor;T.DepartureSeconds=S->RivalActiveMapDepartureSeconds;
 return NXTRivalFieldRules::Clamp(T);
}
double UNXTRivalSubsystem::PartyLevel(const FNXTRivalRecord& R) const
{TArray<int32> Levels;for(const auto& C:R.Profile.Party)Levels.Add(C.Level);Levels.Sort(TGreater<int32>());double Level=0;for(int32 I=0;I<FMath::Min(3,Levels.Num());++I)Level+=Levels[I];return Level/FMath::Max(1,FMath::Min(3,Levels.Num()));}
bool UNXTRivalSubsystem::Relocate(FNXTRivalRecord& R,double Now,NXTRivalFieldRules::TravelReason Reason)
{
 const auto* Maps=TrainingMaps.Find(R.Profile.Region);if(!Maps||Maps->IsEmpty())return false;
 const auto Config=TravelSettings();const auto* CurrentResidents=ByMap.Find(R.Profile.MapId);const auto* CurrentTiles=TrainingTiles.Find(R.Profile.MapId);
 const int32 Floor=CurrentTiles?NXTRivalFieldRules::ResidentFloor(Config.Floor,CurrentTiles->Num()):0;
 if(!NXTRivalFieldRules::MayDepart(Reason,CurrentResidents?CurrentResidents->Num():0,Floor)){R.NextTravel=Now+NXTRivalFieldRules::TravelDelay(R.Id,R.TravelCount,Config);return false;}
 if(Proxies.Contains(R.Id)&&HumanPositions.Contains(R.Profile.MapId)&&Now<NextObservedDeparture.FindRef(R.Profile.MapId))return false;
 const float Level=PartyLevel(R);
 const bool Retreat=Reason==NXTRivalFieldRules::TravelReason::Retreat||Reason==NXTRivalFieldRules::TravelReason::Unsafe||Reason==NXTRivalFieldRules::TravelReason::Repair;
 const bool Progress=Reason==NXTRivalFieldRules::TravelReason::Progress;
 const float SafeMargin=Retreat?FMath::Max(2,Config.SafeMargin-1):Config.SafeMargin+FMath::Min(6.f,FMath::FloorToFloat(Level/20.f));
 const float Desired=Retreat?FMath::Max(2.f,Level-1.f):FMath::Clamp(Level+1.f+float(NXTRivalRules::TrainingPersonality(R.Id))*2.5f,2.f,100.f);
 TArray<FString> Candidates;for(const auto& Id:*Maps){const auto& P=TrainingProfiles.FindChecked(Id);if(P.Q90<=Level+SafeMargin&&P.Minimum<=Level+2)Candidates.Add(Id);}
 if(Candidates.IsEmpty())Candidates=*Maps;
 struct FChoice{float Score;FString Id;};TArray<FChoice> Scores;const auto* Current=TrainingProfiles.Find(R.Profile.MapId);const auto* Recent=RecentMaps.Find(R.Id);
 for(const auto& Id:Candidates)
 {
  if(Id==R.Profile.MapId&&Candidates.Num()>1)continue;const auto& P=TrainingProfiles.FindChecked(Id);
  float Score=FMath::Abs(P.Mean-Desired)*10.f+FMath::Max(0.f,P.Q90-(Level+SafeMargin))*90.f+FMath::Max(0.f,P.Minimum-(Level+2))*120.f;
  if(Recent&&Recent->Contains(Id))Score+=34;if(P.Q90<Level-8)Score+=(Level-8-P.Q90)*4;
  if(Progress&&Current&&P.Mean<=Current->Mean)Score+=45;if(Retreat&&Current&&P.Q90>=Current->Q90)Score+=65;
  const auto* Residents=ByMap.Find(Id);const float Capacity=FMath::Clamp(TrainingTiles.FindChecked(Id).Num()/6.f,4.f,24.f);
  Score+=(Residents?Residents->Num():0)/Capacity*36.f;uint32 Letters=0;for(TCHAR C:Id)Letters+=uint32(C);
  Score+=float((uint32(R.Id)*131u+uint32(R.TravelCount)*17u+Letters)%41)/10.f;Scores.Add({Score,Id});
 }
 Scores.Sort([&](const FChoice& A,const FChoice& B){if(A.Score!=B.Score)return A.Score<B.Score;const float QA=TrainingProfiles.FindChecked(A.Id).Q90,QB=TrainingProfiles.FindChecked(B.Id).Q90;return QA!=QB?QA<QB:A.Id<B.Id;});
 if(!Scores.IsEmpty())
 {
  TArray<FString> Near;for(int32 I=0;I<FMath::Min(12,Scores.Num());++I)if(Scores[I].Score<=Scores[0].Score+12)Near.Add(Scores[I].Id);
  const FString Chosen=Near[(uint32(R.Id)+uint32(R.TravelCount))%uint32(Near.Num())];const auto& Tiles=TrainingTiles.FindChecked(Chosen);
  if(Chosen==R.Profile.MapId){R.NextTravel=Now+NXTRivalFieldRules::TravelDelay(R.Id,R.TravelCount,Config);return false;}
  const FString Previous=R.Profile.MapId;const bool WasVisible=Proxies.Contains(R.Id);
  if(R.Profile.MapId!=Chosen){auto& RecentList=RecentMaps.FindOrAdd(R.Id);RecentList.Add(R.Profile.MapId);if(RecentList.Num()>5)RecentList.RemoveAt(0,RecentList.Num()-5);}
  TSet<FIntPoint> Occupied;if(const auto* Residents=ByMap.Find(Chosen))for(int32 Id:*Residents)if(Id!=R.Id)if(const auto* Other=Find(Id))Occupied.Add(Other->Profile.Tile);
  R.Profile.MapId=Chosen;const int32 Start=int32((uint32(R.Id)*37u+uint32(R.TravelCount)*19u)%uint32(Tiles.Num()));R.Profile.Tile=Tiles[Start];
  for(int32 Offset=0;Offset<Tiles.Num();++Offset)if(!Occupied.Contains(Tiles[(Start+Offset)%Tiles.Num()])){R.Profile.Tile=Tiles[(Start+Offset)%Tiles.Num()];break;}
  R.MapEnteredAt=Now;R.TravelCount=SaturatingIncrement(R.TravelCount);
  R.MapWildWins=0;R.ConsecutiveWildLosses=0;FieldRuntime.Remove(R.Id);
  if(auto* Old=ByMap.Find(Previous))Old->Remove(R.Id);if(Find(R.Id))ByMap.FindOrAdd(Chosen).AddUnique(R.Id);
  if(auto* Cohort=MaterializedCohorts.Find(Previous))Cohort->Remove(R.Id);MaterializedLayouts.Remove(Previous);
  if(WasVisible&&HumanPositions.Contains(Previous))NextObservedDeparture.Add(Previous,Now+Config.DepartureSeconds);
  R.NextTravel=Now+NXTRivalFieldRules::TravelDelay(R.Id,R.TravelCount,Config);
  if(bRunning){AddActivity(R,FString::Printf(TEXT("Traveled from %s to %s for level-appropriate training."),*RivalLabel(Data,TEXT("maps"),Previous),*RivalLabel(Data,TEXT("maps"),Chosen)),R.Rating);MarkDirty();}
  return true;
 }
 R.NextTravel=Now+NXTRivalFieldRules::TravelDelay(R.Id,R.TravelCount,Config);return false;
}

void UNXTRivalSubsystem::RebuildMapIndex()
{
 ByMap.Empty();
 for (int32 I=0;I<FMath::Min(ActiveCount,Records.Num());++I) ByMap.FindOrAdd(Records[I].Profile.MapId).Add(Records[I].Id);
}
void UNXTRivalSubsystem::RefreshObservers()
{
 HumanPositions.Empty();
 for(FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
  if(const auto* PC=It->Get())if(const auto* Pawn=Cast<ANXTPlayerPawn>(PC->GetPawn()))HumanPositions.FindOrAdd(Pawn->MapId).Add(Pawn->Tile);
}
bool UNXTRivalSubsystem::CanFieldStep(const FNXTRivalRecord& R,FIntPoint From,FIntPoint To) const
{
 if(const auto* Blocked=FieldBlocked.Find(R.Profile.MapId);Blocked&&Blocked->Contains(To))return false;
 const auto* Field=GetWorld()->GetGameInstance()->GetSubsystem<UNXTFieldGameplay>();
 return Field&&Field->CanMove(R.Profile,From,To);
}
FNXTRivalFieldRuntime& UNXTRivalSubsystem::RuntimeFor(const FNXTRivalRecord& R)
{
 auto& Runtime=FieldRuntime.FindOrAdd(R.Id);
 if(Runtime.MapId!=R.Profile.MapId)
 {
  Runtime=FNXTRivalFieldRuntime();Runtime.MapId=R.Profile.MapId;Runtime.Anchor=Runtime.FollowerTile=R.Profile.Tile;Runtime.Heading=R.Direction;
  for(FIntPoint Step:{FIntPoint(0,1),FIntPoint(0,-1),FIntPoint(-1,0),FIntPoint(1,0)})
   if(CanFieldStep(R,R.Profile.Tile,R.Profile.Tile+Step)){Runtime.FollowerTile=R.Profile.Tile+Step;break;}
 }
 return Runtime;
}
void UNXTRivalSubsystem::BuildTrainingPath(const FNXTRivalRecord& R,FNXTRivalFieldRuntime& Runtime)
{
 Runtime.Path.Empty();Runtime.PathCursor=0;if(PathSearchesRemaining<=0)return;--PathSearchesRemaining;
 const auto Map=Data->Map(R.Profile.MapId);const auto* Goals=TrainingTiles.Find(R.Profile.MapId);if(!Map||!Goals||Goals->IsEmpty())return;
 const int32 W=Map->GetIntegerField(TEXT("width")),H=Map->GetIntegerField(TEXT("height"));
 // Every shipped map fits; custom maps must remain within this bounded search.
 if(W<=0||H<=0||int64(W)*H>16384||R.Profile.Tile.X<0||R.Profile.Tile.Y<0||R.Profile.Tile.X>=W||R.Profile.Tile.Y>=H)return;
 const int32 Start=R.Profile.Tile.Y*W+R.Profile.Tile.X;
 TArray<int32> Previous,Queue;Previous.Init(INDEX_NONE,W*H);Previous[Start]=Start;Queue.Add(Start);int32 Found=INDEX_NONE;
 TSet<FIntPoint> Targets;for(FIntPoint Goal:*Goals)Targets.Add(Goal);if(Targets.Contains(R.Profile.Tile))return;
 for(int32 At=0;At<Queue.Num()&&Found==INDEX_NONE;++At)
 {
  const int32 Current=Queue[At];const FIntPoint From(Current%W,Current/W);
  for(FIntPoint Step:{FIntPoint(0,1),FIntPoint(0,-1),FIntPoint(-1,0),FIntPoint(1,0)})
  {
   const FIntPoint To=From+Step;if(To.X<0||To.Y<0||To.X>=W||To.Y>=H)continue;const int32 Index=To.Y*W+To.X;
   if(Previous[Index]!=INDEX_NONE||!CanFieldStep(R,From,To))continue;Previous[Index]=Current;
   if(Targets.Contains(To)){Found=Index;break;}Queue.Add(Index);
  }
 }
 if(Found==INDEX_NONE)return;
 TArray<FIntPoint> Reverse;for(int32 At=Found;At!=Start;At=Previous[At]){if(At<0||!Previous.IsValidIndex(At)||Previous[At]==INDEX_NONE||Reverse.Num()>=16384)return;Reverse.Add(FIntPoint(At%W,At/W));}
 Runtime.Path.Reserve(Reverse.Num());for(int32 I=Reverse.Num()-1;I>=0;--I)Runtime.Path.Add(Reverse[I]);
}
bool UNXTRivalSubsystem::StepField(FNXTRivalRecord& R)
{
 auto& Runtime=RuntimeFor(R);if(Runtime.BusyUntil>NowSeconds())return false;
 TSet<FIntPoint> Occupied;if(const auto* Humans=HumanPositions.Find(R.Profile.MapId))Occupied=*Humans;
 if(const auto* Cohort=MaterializedCohorts.Find(R.Profile.MapId))for(int32 Id:*Cohort)if(Id!=R.Id&&Proxies.Contains(Id))if(const auto* Other=Find(Id))if(Other->Profile.MapId==R.Profile.MapId)Occupied.Add(Other->Profile.Tile);
 const FIntPoint From=R.Profile.Tile;const auto* Settings=GetDefault<UNXTSettings>();const int32 Radius=FMath::Max(FMath::Clamp(Settings->RivalSpacingTiles,2,64),FMath::Clamp(Settings->RivalRoamRadiusTiles,2,128));
 struct FStep{int32 Direction;FIntPoint Tile;};TArray<FStep> Options,Bounded;
 static const FIntPoint Steps[]={FIntPoint(0,1),FIntPoint(0,-1),FIntPoint(-1,0),FIntPoint(1,0)};
 for(int32 Direction=0;Direction<4;++Direction)
 {
  const FIntPoint To=From+Steps[Direction];if(Occupied.Contains(To)||!CanFieldStep(R,From,To))continue;Options.Add({Direction,To});
  if(NXTRivalFieldRules::Distance({To.X,To.Y},{Runtime.Anchor.X,Runtime.Anchor.Y})<=Radius)Bounded.Add({Direction,To});
 }
 if(Options.IsEmpty())return false;if(!Bounded.IsEmpty())Options=MoveTemp(Bounded);
 const auto* Terrain=TrainingTerrain.Find(R.Profile.MapId);const bool Training=Terrain&&Terrain->Contains(From);int32 Choice=INDEX_NONE;
 if(Terrain&&!Training&&NXTRivalRules::TrainingPersonality(R.Id)>=.35)
 {
  if(Runtime.PathCursor>=Runtime.Path.Num())BuildTrainingPath(R,Runtime);
  if(Runtime.Path.IsValidIndex(Runtime.PathCursor))
  {
   const FIntPoint Wanted=Runtime.Path[Runtime.PathCursor++];for(int32 I=0;I<Options.Num();++I)if(Options[I].Tile==Wanted){Choice=I;break;}
   if(Choice==INDEX_NONE){Runtime.Path.Empty();Runtime.PathCursor=0;}
  }
 }
 if(Choice==INDEX_NONE)
 {
  TArray<int32> Weights;int32 Total=0;
  for(const auto& Option:Options){const int32 D=NXTRivalFieldRules::Distance({Option.Tile.X,Option.Tile.Y},{Runtime.Anchor.X,Runtime.Anchor.Y});const int32 Weight=NXTRivalFieldRules::StepWeight(Training,Terrain&&Terrain->Contains(Option.Tile),Option.Direction==Runtime.Heading,D,Radius);Weights.Add(Weight);Total+=Weight;}
  int32 Roll=NextRandom(R.Seed)%uint32(Total);for(int32 I=0;I<Weights.Num();++I){if(Roll<Weights[I]){Choice=I;break;}Roll-=Weights[I];}
 }
 if(!Options.IsValidIndex(Choice))return false;Runtime.FollowerTile=From;Runtime.Heading=Options[Choice].Direction;R.Direction=Runtime.Heading;R.Profile.Tile=Options[Choice].Tile;MarkDirty();return true;
}
void UNXTRivalSubsystem::AddActivity(const FNXTRivalRecord& R,const FString& Summary,int32 BeforeRating)
{
 const int32 Limit=FMath::Clamp(GetDefault<UNXTSettings>()->RivalActivityFeedLimit,0,256);if(!bRunning||!Limit){Activity.Empty();return;}
 if(ActivitySequence==MAX_int64){Activity.Empty();ActivitySequence=0;}
 FNXTRivalActivityEntry Entry;Entry.Sequence=++ActivitySequence;Entry.UnixSeconds=FDateTime::UtcNow().ToUnixTimestamp();Entry.RivalId=R.Id;Entry.Name=R.Profile.DisplayName.Left(32);Entry.Summary=Summary.Left(384);Entry.Summary.ReplaceInline(TEXT("\r"),TEXT(" "));Entry.Summary.ReplaceInline(TEXT("\n"),TEXT(" "));Entry.RatingBefore=FMath::Clamp(BeforeRating,0,10000);Entry.RatingAfter=R.Rating;
 Activity.Add(MoveTemp(Entry));if(Activity.Num()>Limit)Activity.RemoveAt(0,Activity.Num()-Limit);
}
bool UNXTRivalSubsystem::BuildActivityPage(int32 RequestedPage,FNXTRivalActivityPage& Out) const
{
 Out=FNXTRivalActivityPage();if(!bRunning||RequestedPage<0||RequestedPage>10||!GetWorld()||GetWorld()->GetNetMode()==NM_Client)return false;
 const int32 Limit=FMath::Clamp(GetDefault<UNXTSettings>()->RivalActivityFeedLimit,0,256);Out.Total=FMath::Min(Activity.Num(),Limit);Out.LatestSequence=ActivitySequence;Out.Page=NXTRivalFieldRules::ActivityPage(RequestedPage,Out.Total);
 const int32 Begin=Out.Page*25;for(int32 I=Begin;I<FMath::Min(Begin+25,Out.Total);++I)Out.Entries.Add(Activity[Activity.Num()-1-I]);return true;
}
FNXTRivalRecord* UNXTRivalSubsystem::Find(int32 Id) {return Id>0 && Id<=ActiveCount && Records.IsValidIndex(Id-1) ? &Records[Id-1] : nullptr;}
const FNXTRivalRecord* UNXTRivalSubsystem::Find(int32 Id) const {return Id>0 && Id<=ActiveCount && Records.IsValidIndex(Id-1) ? &Records[Id-1] : nullptr;}
FString UNXTRivalSubsystem::TierForRating(int32 R)
{
 return UTF8_TO_TCHAR(NXTRivalRules::Tier(R));
}

FNXTRivalView UNXTRivalSubsystem::View(const FNXTRivalRecord& R) const
{
 FNXTRivalView V;V.Id=R.Id;V.Name=R.Profile.DisplayName;V.MapId=R.Profile.MapId;V.Tile=R.Profile.Tile;
 V.Rating=R.Rating;V.Wins=R.Wins;V.Losses=R.Losses;V.Owned=R.Profile.Party.Num()+R.Profile.Storage.Num();V.Tier=TierForRating(R.Rating);V.Direction=R.Direction;
 const auto* Runtime=FieldRuntime.Find(R.Id);const bool Display=Runtime&&Runtime->MapId==R.Profile.MapId&&Runtime->BusyUntil>NowSeconds();
 V.bWildBattle=WildBattles.Contains(R.Id)||Display;V.bBusy=Engaged.Contains(R.Id)||V.bWildBattle;V.FieldAction=V.bWildBattle?TEXT("wild_battle"):Engaged.Contains(R.Id)?TEXT("ranked_battle"):TEXT("");
 if(Runtime&&Runtime->MapId==R.Profile.MapId){V.FollowerTile=Runtime->FollowerTile;V.WildSpecies=V.bWildBattle?Runtime->WildSpecies:FString();}else V.FollowerTile=V.Tile;
 V.StepSeconds=FMath::Max(FMath::Clamp(GetDefault<UNXTSettings>()->StepSeconds,.08f,1.f),FMath::Clamp(GetDefault<UNXTSettings>()->RivalFieldStepSeconds,.08f,1.f))+(R.Id%5)*.012f;
 if(!R.Profile.Party.IsEmpty()){const auto& Lead=R.Profile.Party[0];V.FollowerSpecies=Lead.Species;V.FollowerVariety=Lead.Variety;V.FollowerLevel=Lead.Level;}return V;
}
TArray<FNXTRivalView> UNXTRivalSubsystem::SnapshotNearby(const FString& MapId,FIntPoint Tile) const
{
 TArray<FNXTRivalView> Result; const auto* Ids=ByMap.Find(MapId);if (!Ids || !bRunning) return Result;
 const float Radius=FMath::Clamp(GetDefault<UNXTSettings>()->RivalVisibleRadius,500.f,10000.f)/FMath::Clamp(GetDefault<UNXTSettings>()->TileSize,16.f,200.f);
 for (int32 Id : *Ids)
 {
  const auto* R=Find(Id);
  if (R && R->Profile.MapId==MapId && FVector2D(R->Profile.Tile-Tile).SizeSquared()<=Radius*Radius) Result.Add(View(*R));
 }
 Result.Sort([Tile](const FNXTRivalView& A,const FNXTRivalView& B){return FVector2D(A.Tile-Tile).SizeSquared()<FVector2D(B.Tile-Tile).SizeSquared();});
 if (Result.Num()>32) Result.SetNum(32); return Result;
}
TArray<FNXTRivalView> UNXTRivalSubsystem::SnapshotRanked(int32 Page,int32 PageSize) const
{
 TArray<FNXTRivalView> Result;if(!bRunning||Page<0)return Result;
 PageSize=FMath::Clamp(PageSize,1,25);if(Page>MaxPopulation/PageSize)return Result;
 TArray<int32> Ids;Ids.Reserve(ActiveCount);for(int32 I=0;I<ActiveCount;++I)Ids.Add(Records[I].Id);
 Ids.Sort([this](int32 A,int32 B){const auto& RA=Records[A-1];const auto& RB=Records[B-1];if(RA.Rating!=RB.Rating)return RA.Rating>RB.Rating;if(RA.Wins!=RB.Wins)return RA.Wins>RB.Wins;const int32 Name=RA.Profile.DisplayName.Compare(RB.Profile.DisplayName,ESearchCase::IgnoreCase);return Name!=0?Name<0:A<B;});
 const int32 Start=Page*PageSize;for(int32 I=Start;I<FMath::Min(Start+PageSize,Ids.Num());++I)Result.Add(View(Records[Ids[I]-1]));
 return Result;
}
TArray<FNXTRivalView> UNXTRivalSubsystem::SnapshotCompetition() const
{
 TArray<FNXTRivalView> Result;if(!bRunning)return Result;Result.Reserve(ActiveCount);
 for(int32 I=0;I<FMath::Min(ActiveCount,Records.Num());++I)Result.Add(View(Records[I]));
 return Result;
}
bool UNXTRivalSubsystem::GetCompetitionRival(int32 Id,FNXTRivalView& Out) const
{
 if(Id<1||!Records.IsValidIndex(Id-1))return false;
 Out=View(Records[Id-1]);Out.bBusy|=!bRunning||Id>ActiveCount;return true;
}
bool UNXTRivalSubsystem::TryBeginBattle(int32 Id,const FString& MapId,FIntPoint Tile,TArray<FNXTCreature>& Party,FString& Error,APlayerController* Challenger)
{
 (void)MapId;(void)Tile; // Ranked challenges in the source are available remotely.
 auto* R=Find(Id);
 if (!bRunning || !IsValid(Challenger) || !Challenger->HasAuthority() || Challenger->GetWorld()!=GetWorld() || !R)
 {Error=TEXT("That ranked rival is unavailable.");return false;}
 if (View(*R).bBusy) {Error=TEXT("That rival is already battling.");return false;}
 Engaged.Add(Id,NowSeconds()+FMath::Max(180.f,FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f)*20.f));EngagementOwners.Add(Id,Challenger);
 FNXTProfile Roster;Roster.Party=R->Profile.Party;Gameplay->HealParty(Roster);Party=MoveTemp(Roster.Party);return true;
}
void UNXTRivalSubsystem::RenewBattle(int32 Id,APlayerController* Challenger)
{
 if(bRunning&&IsValid(Challenger)&&Challenger->HasAuthority()&&Challenger->GetWorld()==GetWorld()&&EngagementOwners.FindRef(Id).Get()==Challenger&&Engaged.Contains(Id))
  Engaged[Id]=NowSeconds()+FMath::Max(180.f,FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f)*20.f);
}
void UNXTRivalSubsystem::CancelBattle(int32 Id,APlayerController* Challenger)
{
 if (Challenger && EngagementOwners.FindRef(Id).Get()==Challenger) {Engaged.Remove(Id);EngagementOwners.Remove(Id);}
}
void UNXTRivalSubsystem::FinishBattle(int32 Id,bool bPlayerWon,int32 PlayerRating,APlayerController* Challenger)
{
 auto* R=Find(Id);if (!bRunning || !R || !Challenger || EngagementOwners.FindRef(Id).Get()!=Challenger || !Engaged.Remove(Id)) return;
 EngagementOwners.Remove(Id);
 const int32 BeforeRating=R->Rating;
 R->Rating=NXTRivalRules::Elo(R->Rating,FMath::Clamp(PlayerRating,0,10000),!bPlayerWon,32);
 if (bPlayerWon) R->Losses=SaturatingIncrement(R->Losses);else R->Wins=SaturatingIncrement(R->Wins);
 Develop(*R,!bPlayerWon);R->NextRanked=NowSeconds()+120;R->NextAction=NowSeconds()+.5;AddActivity(*R,bPlayerWon?TEXT("Lost a ranked challenge against a player."):TEXT("Won a ranked challenge against a player."),BeforeRating);MarkDirty();
}
void UNXTRivalSubsystem::ClearHistories(FNXTRivalRecord& R)
{
 auto Clear=[](FNXTCreature& C){C.EvolutionHistory.Empty();C.DeferredEvolutions.Empty();C.PendingTradeEvolutions.Empty();};
 for(auto& C:R.Profile.Party)Clear(C);for(auto& C:R.Profile.Storage)Clear(C);
 // Rivals do not retain human quest/dialogue/replay history or ever-growing ledgers.
 R.Profile.Flags.Empty();R.Profile.FieldCounters.Empty();R.Profile.FieldObjects.Empty();
 R.Profile.Rivalries.Empty();R.Profile.bCompetitiveRegistered=false;R.Profile.CompetitiveUpdatedAt=0;
 R.Profile.ReturnMaps.Empty();R.Profile.ReturnInsideMaps.Empty();R.Profile.ReturnTiles.Empty();
}
void UNXTRivalSubsystem::Restock(FNXTRivalRecord& R)
{
 const TSharedPtr<FJsonObject>* Items=nullptr;if(!Data->Root->TryGetObjectField(TEXT("items"),Items))return;
 for(const auto& Supply:TArray<TPair<FString,int32>>{{TEXT("pokeball"),6},{TEXT("potion"),3}})
 {
  const TSharedPtr<FJsonObject>* Item=nullptr;if(!(*Items)->TryGetObjectField(Supply.Key,Item))continue;
  const int32 Price=(*Item)->GetIntegerField(TEXT("price"));const int32 Have=R.Profile.Bag.FindRef(Supply.Key);
  if(Price<=0||Have>=Supply.Value)continue;const int32 Buy=FMath::Min(Supply.Value-Have,R.Profile.Money/Price);
  if(Buy>0){R.Profile.Bag.FindOrAdd(Supply.Key)+=Buy;R.Profile.Money-=Buy*Price;}
 }
}
void UNXTRivalSubsystem::OptimizeParty(FNXTRivalRecord& R)
{
 TArray<FNXTCreature> Owned=MoveTemp(R.Profile.Party);Owned.Append(MoveTemp(R.Profile.Storage));
 Owned.Sort([this](const FNXTCreature& A,const FNXTCreature& B)
 {
  if(A.Level!=B.Level)return A.Level>B.Level;int32 SA=0,SB=0;
  for(int32 I=0;I<6;++I){SA+=Gameplay->CreatureStatValue(A,I);SB+=Gameplay->CreatureStatValue(B,I);}
  return SA!=SB?SA>SB:A.Id>B.Id;
 });
 R.Profile.Party.Empty();R.Profile.Storage.Empty();
 for(int32 I=0;I<Owned.Num();++I)(I<MaxParty?R.Profile.Party:R.Profile.Storage).Add(MoveTemp(Owned[I]));
}
void UNXTRivalSubsystem::ResolveGrowth(FNXTRivalRecord& R)
{
 // Use actual player learning/evolution validation. Temporary party swaps let a
 // stored owned creature develop without changing the stable ID of any creature.
 const TSharedPtr<FJsonObject>* Adventure=nullptr;const TSharedPtr<FJsonObject>* Evolutions=nullptr;
 if(Data->Root->TryGetObjectField(TEXT("adventureRom"),Adventure))(*Adventure)->TryGetObjectField(TEXT("evolutions"),Evolutions);
 auto DevelopOne=[&](int32 Index)
 {
  FNXTBattleView Idle;FString Message;auto& C=R.Profile.Party[Index];
  auto LearnPending=[&]()
  {
   for(int32 Guard=0;Guard<100&&!C.PendingMoves.IsEmpty();++Guard)
   {
    const FString Choice=Gameplay->IsMoveSupported(C.PendingMoves[0])?FString::FromInt(C.Moves.Num()<4?C.Moves.Num():int32(NextRandom(R.Seed)%4)):TEXT("skip");
    if(!Gameplay->HandleAction(R.Profile,Idle,TEXT("learn"),FString::Printf(TEXT("%d:%s"),Index,*Choice),Message))break;
   }
  };
  LearnPending();
  TSet<FString> Seen;
  for(int32 Guard=0;Guard<8;++Guard)
  {
   if(Seen.Contains(C.Species))break;Seen.Add(C.Species);const TArray<TSharedPtr<FJsonValue>>* Rules=nullptr;
   if(!Evolutions||!(*Evolutions)->TryGetArrayField(C.Species,Rules))break;bool Changed=false;
   for(const auto& Value:*Rules)
   {
    const auto Rule=Value->AsObject();FString Method,Target;double Level=101;
    if(Rule.IsValid()&&Rule->TryGetStringField(TEXT("method"),Method)&&Method==TEXT("level")&&Rule->TryGetNumberField(TEXT("level"),Level)&&Level<=C.Level&&Rule->TryGetStringField(TEXT("target"),Target))
    {const FString Before=C.Species;if(Gameplay->HandleAction(R.Profile,Idle,TEXT("evolve"),FString::Printf(TEXT("%d:%s"),Index,*Target),Message)){AddActivity(R,FString::Printf(TEXT("%s evolved into %s."),*RivalLabel(Data,TEXT("species"),Before),*RivalLabel(Data,TEXT("species"),C.Species)),R.Rating);LearnPending();Changed=true;break;}}
   }
   if(!Changed)break;
  }
 };
 for(int32 I=0;I<R.Profile.Party.Num();++I)DevelopOne(I);
 for(int32 I=0;I<R.Profile.Storage.Num();++I){Swap(R.Profile.Party[0],R.Profile.Storage[I]);DevelopOne(0);Swap(R.Profile.Party[0],R.Profile.Storage[I]);}
 ClearHistories(R);
}
void UNXTRivalSubsystem::Develop(FNXTRivalRecord& R,bool bWon)
{
 int32 Before=0;for(const auto& C:R.Profile.Party)Before+=C.Level;
 for(auto& C:R.Profile.Party)Gameplay->AwardAutonomousExperience(C,NXTRivalRules::RankedExperience(R.Id,bWon));
 int32 After=0;for(const auto& C:R.Profile.Party)After+=C.Level;if(After>Before)AddActivity(R,FString::Printf(TEXT("Party gained %d level%s through ranked training."),After-Before,After-Before==1?TEXT(""):TEXT("s")),R.Rating);
 ResolveGrowth(R);OptimizeParty(R);Gameplay->HealParty(R.Profile);MarkDirty();
}
void UNXTRivalSubsystem::RankedPass(double Now)
{
 std::vector<NXTRivalRules::RankedCandidate> CandidatesDue;CandidatesDue.reserve(ActiveCount);
 for(int32 I=0;I<ActiveCount;++I)
 {
  const auto& R=Records[I];CandidatesDue.push_back({std::size_t(R.Id),R.NextRanked,Engaged.Contains(R.Id)||WildBattles.Contains(R.Id)});
 }
 const int32 Budget=FMath::Clamp(GetDefault<UNXTSettings>()->RivalRankedBatch,1,100);
 const auto Due=NXTRivalRules::SelectRankedDue(CandidatesDue,Now,std::size_t(Budget));
 auto Strength=[this](const FNXTRivalRecord& R)
 {
  double Sum=0;for(const auto& C:R.Profile.Party){double Stats=0;for(int32 I=1;I<6;++I)Stats+=Gameplay->CreatureStatValue(C,I);Sum+=C.Level*12.+Stats/8.;}
  return Sum/FMath::Max(1,R.Profile.Party.Num())+R.Rating*.12;
 };
 for(std::size_t SelectedId:Due)
 {
  const int32 Id=int32(SelectedId);
  auto& A=Records[Id-1];if(A.NextRanked>Now||Engaged.Contains(Id)||WildBattles.Contains(Id))continue;
  TArray<int32> Candidates;
  for(int32 I=0;I<ActiveCount;++I)if(Records[I].Id!=Id&&FMath::Abs(Records[I].Rating-A.Rating)<=350)Candidates.Add(Records[I].Id);
  Candidates.Sort([&](int32 X,int32 Y){const int32 DX=FMath::Abs(Records[X-1].Rating-A.Rating),DY=FMath::Abs(Records[Y-1].Rating-A.Rating);return DX!=DY?DX<DY:X<Y;});
  if(Candidates.Num()>24)Candidates.SetNum(24);
  Candidates.RemoveAll([&](int32 Other){return Engaged.Contains(Other)||WildBattles.Contains(Other);});
  const auto* Recent=RecentOpponents.Find(Id);TArray<int32> Fresh;
  if(Recent)for(int32 Other:Candidates)if(!Recent->Contains(Other))Fresh.Add(Other);
  if(!Fresh.IsEmpty())Candidates=MoveTemp(Fresh);
  A.NextRanked=Now+NXTRivalRules::ActivitySeconds(Id);
  if(Candidates.IsEmpty()){MarkDirty();continue;}
  int32 Chosen=Candidates[0],Best=MAX_int32;
  for(int32 Other:Candidates){const int32 Score=FMath::Abs(Records[Other-1].Rating-A.Rating)+int32(NextRandom(A.Seed)%75);if(Score<Best||(Score==Best&&Other<Chosen)){Best=Score;Chosen=Other;}}
  auto& B=Records[Chosen-1];const int32 BeforeA=A.Rating,BeforeB=B.Rating;
  // This is the supplied game's authored autonomous ranked formula, not a claim
  // that a turn-by-turn battle was played. Wild/player battles use the battle engine.
  const bool AWon=double(NextRandom(A.Seed))/4294967296.0<NXTRivalRules::RankedWinChance(Strength(A),Strength(B));
  A.Rating=NXTRivalRules::Elo(BeforeA,BeforeB,AWon);B.Rating=NXTRivalRules::Elo(BeforeB,BeforeA,!AWon);
  if(AWon){A.Wins=SaturatingIncrement(A.Wins);B.Losses=SaturatingIncrement(B.Losses);}else{B.Wins=SaturatingIncrement(B.Wins);A.Losses=SaturatingIncrement(A.Losses);}
  Develop(A,AWon);Develop(B,!AWon);B.NextRanked=Now+NXTRivalRules::ActivitySeconds(B.Id)+(NextRandom(B.Seed)%30);
  AddActivity(A,FString::Printf(TEXT("%s a ranked match against %s."),AWon?TEXT("Won"):TEXT("Lost"),*B.Profile.DisplayName),BeforeA);
  AddActivity(B,FString::Printf(TEXT("%s a ranked match against %s."),AWon?TEXT("Lost"):TEXT("Won"),*A.Profile.DisplayName),BeforeB);
  auto Remember=[&](int32 X,int32 Y){auto& RecentList=RecentOpponents.FindOrAdd(X);RecentList.Add(Y);if(RecentList.Num()>8)RecentList.RemoveAt(0,RecentList.Num()-8);};
  Remember(A.Id,B.Id);Remember(B.Id,A.Id);MarkDirty();
 }
}
void UNXTRivalSubsystem::Advance(FNXTRivalRecord& R,double Now)
{
 if(const double* Until=Engaged.Find(R.Id))
 {if(Now>=*Until||!EngagementOwners.FindRef(R.Id).IsValid()){Engaged.Remove(R.Id);EngagementOwners.Remove(R.Id);}else return;}
 if(Now<R.NextAction)return;
 const auto* Settings=GetDefault<UNXTSettings>();const bool Visible=Proxies.Contains(R.Id);
 R.NextAction=Now+(Visible?FMath::Max(FMath::Clamp(Settings->StepSeconds,.08f,1.f),FMath::Clamp(Settings->RivalFieldStepSeconds,.08f,1.f))+(R.Id%5)*.012:FMath::Clamp(Settings->RivalBackgroundFieldIntervalSeconds,.5f,60.f));
 auto& Runtime=RuntimeFor(R);
 if(auto* Battle=WildBattles.Find(R.Id))
 {
  R.NextAction=Now+.01;
  FString Message;int32& Turns=WildTurns.FindOrAdd(R.Id);++Turns;
  const int32 Owned=R.Profile.Party.Num()+R.Profile.Storage.Num();
  const int32 Limit=int32(NXTRivalRules::MaxDetailedCreatures);
  const bool MayCapture=Owned<FMath::Clamp(Settings->RivalCollectionLimit,1,MaxOwned)&&GlobalOwned<Limit&&NXTRivalRules::CanReserveCapture(GlobalOwned,Owned);
  const bool Accepted=Turns<=64&&Gameplay->ChooseAutonomousAction(R.Profile,*Battle,MayCapture,NXTRivalRules::CapturePersonality(R.Id),Message);
  GlobalOwned+=R.Profile.Party.Num()+R.Profile.Storage.Num()-Owned;
  if(!Accepted||Turns>=64){Gameplay->EndSession(R.Profile.DisplayName);Battle->bActive=false;}
  if(!Battle->bActive)
  {
   const bool Caught=R.Profile.Party.Num()+R.Profile.Storage.Num()>WildOwnedBefore.FindRef(R.Id);
   bool Healthy=false;for(const auto& C:R.Profile.Party)Healthy|=C.HP>0;
   const bool Lost=Battle->WinnerSide==1||!Healthy;
   const auto Config=TravelSettings();
   if(Lost)
   {
    R.ConsecutiveWildLosses=SaturatingIncrement(R.ConsecutiveWildLosses);
    // A too-strong opponent requests the same early retreat as source travelPending.
    if(Battle->Opponent.Level>PartyLevel(R)+1)R.ConsecutiveWildLosses=FMath::Max(R.ConsecutiveWildLosses,Config.LossRetreats);
    Gameplay->HealParty(R.Profile);
   }
   else if(Caught||Battle->WinnerSide==0)
   {
    R.MapWildWins=SaturatingIncrement(R.MapWildWins);R.ConsecutiveWildLosses=0;
    if(!Caught)R.Profile.Money=int32(FMath::Min<int64>(2000000000ll,int64(R.Profile.Money)+25));
   }
   AddActivity(R,FString::Printf(TEXT("%s %s in %s."),Caught?TEXT("Captured"):Lost?TEXT("Lost a wild battle against"):TEXT("Trained against"),*RivalLabel(Data,TEXT("species"),Runtime.WildSpecies),*RivalLabel(Data,TEXT("maps"),R.Profile.MapId)),R.Rating);
   Gameplay->EndSession(R.Profile.DisplayName);WildBattles.Remove(R.Id);WildTurns.Remove(R.Id);WildOwnedBefore.Remove(R.Id);
   ResolveGrowth(R);OptimizeParty(R);Restock(R);
   Runtime.BusyUntil=Visible?Now+FMath::Clamp(Settings->RivalBattleDisplaySeconds,1.f,15.f):0.;
   R.NextField=Now+(Visible?FMath::Clamp(Settings->RivalVisibleBattleGap,1.f,60.f):FMath::Max(double(Settings->RivalBackgroundBattleGap),double(NXTRivalRules::ActivitySeconds(R.Id))));
  }
  ClearHistories(R);MarkDirty();return;
 }
 if(Runtime.BusyUntil>Now)return;
 const auto* Current=TrainingProfiles.Find(R.Profile.MapId);
 const bool CorrectRegion=R.Profile.Region==TEXT("Johto")?R.Profile.MapId.StartsWith(TEXT("johto_")):R.Profile.MapId.StartsWith(TEXT("kanto_"));
 const bool ValidPosition=Data->IsWalkable(R.Profile.MapId,R.Profile.Tile)&&(!FieldBlocked.Contains(R.Profile.MapId)||!FieldBlocked.FindChecked(R.Profile.MapId).Contains(R.Profile.Tile));
 const auto Reason=NXTRivalFieldRules::Reason(Current&&CorrectRegion&&ValidPosition,PartyLevel(R),Current?Current->Q90:0,R.ConsecutiveWildLosses,R.MapWildWins,Now,R.MapEnteredAt,R.NextTravel,TravelSettings());
 if(Reason!=NXTRivalFieldRules::TravelReason::None&&Relocate(R,Now,Reason))return;
 const bool Moved=Visible?StepField(R):false;
 const auto* Terrain=TrainingTerrain.Find(R.Profile.MapId);
 if(Now>=R.NextField&&WildBattles.Num()<FMath::Clamp(Settings->RivalConcurrentWildBattles,1,512)&&(!Visible||(Moved&&WildStartsRemaining>0&&Terrain&&Terrain->Contains(R.Profile.Tile))))
 {
  const bool Roll=!Visible||double(NextRandom(R.Seed))/4294967296.0<FMath::Clamp(Settings->RivalVisibleBattleChance,0.f,1.f);
  if(Roll)
  {
   if(!Visible)if(const auto* Tiles=TrainingTiles.Find(R.Profile.MapId);Tiles&&!Tiles->IsEmpty())
   {
    TSet<FIntPoint> Occupied;if(const auto* Humans=HumanPositions.Find(R.Profile.MapId))Occupied=*Humans;
    if(const auto* Cohort=MaterializedCohorts.Find(R.Profile.MapId))for(int32 Id:*Cohort)if(Id!=R.Id&&Proxies.Contains(Id))if(const auto* Other=Find(Id))Occupied.Add(Other->Profile.Tile);
    const int32 Start=NextRandom(R.Seed)%uint32(Tiles->Num());for(int32 Offset=0;Offset<Tiles->Num();++Offset){const auto Tile=(*Tiles)[(Start+Offset)%Tiles->Num()];if(!Occupied.Contains(Tile)){R.Profile.Tile=Tile;Runtime.Anchor=Runtime.FollowerTile=Tile;break;}}
   }
   Restock(R);FNXTBattleView Battle;
   if(Gameplay->BeginAutonomousWild(R.Profile,Battle))
   {
    Runtime.WildSpecies=Battle.Opponent.Species;Runtime.BusyUntil=0.;
    WildBattles.Add(R.Id,MoveTemp(Battle));WildTurns.Add(R.Id,0);WildOwnedBefore.Add(R.Id,R.Profile.Party.Num()+R.Profile.Storage.Num());
    if(Visible)--WildStartsRemaining;
   }
  }
  R.NextField=Now+FMath::Clamp(Settings->RivalVisibleBattleGap,1.f,60.f)+(R.Id%7)*.35;
 }
 ClearHistories(R);MarkDirty();
}

void UNXTRivalSubsystem::UpdateInterest()
{
 RefreshObservers();const auto* Settings=GetDefault<UNXTSettings>();
 const int32 Limit=FMath::Clamp(Settings->RivalVisibleLimit,1,512);
 const int32 PerMap=FMath::Min(FMath::Clamp(Settings->RivalVisiblePerMap,1,32),FMath::Clamp(Settings->RivalVisiblePerPlayer,1,32));
 const int32 Spacing=FMath::Clamp(Settings->RivalSpacingTiles,2,64);
 TArray<FString> Maps;HumanPositions.GenerateKeyArray(Maps);
 // Keep already admitted observed maps first when the global actor budget fills.
 // Within every map cohort membership is independent of player position.
 Maps.Sort([this](const FString& A,const FString& B)
 {
  auto Active=[this](const FString& Id){if(const auto* C=MaterializedCohorts.Find(Id))for(int32 Rival:*C)if(Proxies.Contains(Rival))return true;return false;};
  const bool HasA=Active(A),HasB=Active(B);return HasA!=HasB?HasA:A<B;
 });
 for(auto It=MaterializedLayouts.CreateIterator();It;++It)if(!HumanPositions.Contains(It.Key()))It.RemoveCurrent();
 TSet<int32> Wanted;
 for(const auto& MapId:Maps)
 {
  const auto* Residents=ByMap.Find(MapId);if(!Residents||Residents->IsEmpty()){MaterializedCohorts.Remove(MapId);MaterializedLayouts.Remove(MapId);continue;}
  std::vector<NXTRivalFieldRules::Resident> Population;
  for(int32 Id:*Residents)if(const auto* R=Find(Id);R&&R->Profile.MapId==MapId)Population.push_back({Id,{R->Profile.Tile.X,R->Profile.Tile.Y}});
  std::vector<int> Previous;if(const auto* C=MaterializedCohorts.Find(MapId))for(int32 Id:*C)Previous.push_back(Id);
  const auto Selection=NXTRivalFieldRules::Cohort(TCHAR_TO_UTF8(*MapId),Population,Previous,PerMap);
  TArray<int32> Cohort;for(int32 Id:Selection)Cohort.Add(Id);MaterializedCohorts.Add(MapId,Cohort);
  const auto* Layout=MaterializedLayouts.Find(MapId);const auto* Points=TrainingTiles.Find(MapId);
  if((!Layout||*Layout!=Cohort)&&Points&&!Points->IsEmpty())
  {
   std::vector<NXTRivalFieldRules::Point> Anchors,Ordered;
   if(const auto* Humans=HumanPositions.Find(MapId))for(FIntPoint P:*Humans)Anchors.push_back({P.X,P.Y});
   // Active actual battles/challenges cannot be teleported by a cohort refill.
   for(int32 Id:Cohort)if((Engaged.Contains(Id)||WildBattles.Contains(Id)))if(const auto* R=Find(Id))Anchors.push_back({R->Profile.Tile.X,R->Profile.Tile.Y});
   uint64 Salt=0;for(int32 Id:Cohort)Salt+=NXTRivalFieldRules::MapRank(TCHAR_TO_UTF8(*MapId),Id);
   const int32 Offset=Salt%uint64(Points->Num());for(int32 I=0;I<Points->Num();++I){const auto P=(*Points)[(I+Offset)%Points->Num()];Ordered.push_back({P.X,P.Y});}
   for(int32 Id:Cohort)if(auto* R=Find(Id))
   {
    auto& Runtime=RuntimeFor(*R);
    if(!Engaged.Contains(Id)&&!WildBattles.Contains(Id))
    {
     const auto Point=NXTRivalFieldRules::SpacedPoint(Ordered,Anchors,{R->Profile.Tile.X,R->Profile.Tile.Y},Id,Spacing);const FIntPoint Tile(Point.X,Point.Y);
     if(Tile!=R->Profile.Tile){R->Profile.Tile=Tile;R->Direction=0;Runtime.FollowerTile=Tile;MarkDirty();}
    }
    Runtime.Anchor=R->Profile.Tile;Runtime.Path.Empty();Runtime.PathCursor=0;Anchors.push_back({R->Profile.Tile.X,R->Profile.Tile.Y});
   }
   MaterializedLayouts.Add(MapId,Cohort);
  }
  for(int32 Id:Cohort)if(Wanted.Num()<Limit)Wanted.Add(Id);
 }
 for(auto It=Proxies.CreateIterator();It;++It)if(!Wanted.Contains(It.Key()))
 {
  if(IsValid(It.Value()))It.Value()->Destroy();if(auto* Runtime=FieldRuntime.Find(It.Key())){Runtime->Path.Empty();Runtime->PathCursor=0;}It.RemoveCurrent();
 }
 for(int32 Id:Wanted)
 {
  const auto* R=Find(Id);if(!R)continue;RuntimeFor(*R);auto* Actor=Proxies.FindRef(Id).Get();
  if(!IsValid(Actor)){FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;Actor=GetWorld()->SpawnActor<ANXTRivalActor>(ANXTRivalActor::StaticClass(),Data->TileToWorld(R->Profile.MapId,R->Profile.Tile),FRotator::ZeroRotator,Params);if(Actor){Proxies.Add(Id,Actor);if(auto* Active=Find(Id))Active->NextAction=FMath::Min(Active->NextAction,NowSeconds());}}
  if(Actor)Actor->SetView(View(*R),Data->TileToWorld(R->Profile.MapId,R->Profile.Tile));
 }
}

void UNXTRivalSubsystem::MarkDirty() {bDirty=true;++Revision;}
bool UNXTRivalSubsystem::CompletePendingWrite(bool bWait)
{
 if(!SaveFuture.IsValid())return true;
 if(!bWait&&!SaveFuture.IsReady())return false;
 const auto Result=SaveFuture.Get();SaveFuture=TFuture<FNXTRivalWriteResult>();
 if(!Result.bSuccess)
 {PersistenceError=Result.Error;UE_LOG(LogNXTRivals,Error,TEXT("%s"),*PersistenceError);bDirty=true;bSaveCycle=false;bSavingIndex=false;return true;}
 if(bSavingIndex)
 {
  bSavingIndex=false;bSaveCycle=false;PersistenceError.Empty();bDirty=(Revision!=SavingRevision);
 }
 else ++SaveShard;
 return true;
}
void UNXTRivalSubsystem::QueueNextShard()
{
 if(!bSaveCycle||SaveFuture.IsValid()||!bRunning)return;
 const int32 Shards=int32(NXTRivalRules::ShardCount(SaveRecordCount));
 if(SaveShard>=Shards)
 {
  bSavingIndex=true;const FString Path=SavePath;const int32 Count=SaveRecordCount;
  SaveFuture=Async(EAsyncExecution::ThreadPool,[Path,Count](){return WriteIndex(Path,Count);});return;
 }
 const int32 Start=SaveShard*int32(NXTRivalRules::RivalsPerShard);
 const int32 Count=FMath::Min(int32(NXTRivalRules::RivalsPerShard),SaveRecordCount-Start);
 // The game thread copies only this shard, never the whole 600,000-creature population.
 TArray<FNXTRivalRecord> Snapshot;Snapshot.Append(Records.GetData()+Start,Count);
 const FString Path=ShardPath(SavePath,SaveShard);const int32 First=Start+1;
 SaveFuture=Async(EAsyncExecution::ThreadPool,[Path,First,Snapshot=MoveTemp(Snapshot)](){return WriteRecordFile(Path,Snapshot,First);});
}
bool UNXTRivalSubsystem::RequestSave()
{
 if(!bRunning||!LeaseHandle)return false;
 CompletePendingWrite(false);if(bSaveCycle||SaveFuture.IsValid())return false;
 if(!bDirty)return true;SavingRevision=Revision;SaveRecordCount=Records.Num();SaveShard=0;bSaveCycle=true;bSavingIndex=false;
 QueueNextShard();return true;
}
bool UNXTRivalSubsystem::FlushForShutdown(FString& Error)
{
 Error.Reset();
 if(!bRunning){Error=PersistenceError;return Error.IsEmpty();}
 const bool WasRunning=bRunning;bRunning=false;
 if(!CompletePendingWrite(true)){Error=PersistenceError;bRunning=WasRunning;return false;}
 bSaveCycle=false;bSavingIndex=false;
 if(!LeaseHandle){Error=TEXT("Rival storage lease is unavailable; shutdown was cancelled.");bRunning=WasRunning;return false;}
 if(bDirty)
 {
  const auto Result=WriteSnapshot(SavePath,Records);
  if(!Result.bSuccess){PersistenceError=Error=Result.Error;bRunning=WasRunning;return false;}
 }
 bDirty=false;PersistenceError.Reset();return true;
}

void UNXTRivalSubsystem::Tick(float DeltaTime)
{
 if (!bRunning) return;
 CompletePendingWrite(false);QueueNextShard();
 SimulationAccumulator+=DeltaTime;InterestAccumulator+=DeltaTime;SaveAccumulator+=DeltaTime;RankedAccumulator+=DeltaTime;
 const auto* Settings=GetDefault<UNXTSettings>();
 const float Interval=FMath::Clamp(Settings->RivalSimulationInterval,.1f,5.f);
 if (SimulationAccumulator>=Interval && ActiveCount>0)
 {
  SimulationAccumulator=0;const double Now=NowSeconds();TSet<int32> Updated;
  RefreshObservers();PathSearchesRemaining=FMath::Clamp(Settings->RivalPathSearchesPerTick,1,32);WildStartsRemaining=FMath::Clamp(Settings->RivalWildStartsPerTick,1,64);
  for (const auto& Pair : Proxies) if (auto* R=Find(Pair.Key)) {Advance(*R,Now);Updated.Add(R->Id);}
  const int32 Budget=FMath::Clamp(Settings->RivalUpdatesPerTick,1,1000);
  BackgroundCursor.Visit(ActiveCount,Budget,[&](std::size_t Index){auto& R=Records[int32(Index)];if(!Updated.Contains(R.Id))Advance(R,Now);});
  TArray<int32> Battlers;WildBattles.GenerateKeyArray(Battlers);Battlers.Sort();
  BattleCursor.Visit(Battlers.Num(),FMath::Clamp(Settings->RivalBattleTurnBudget,1,512),[&](std::size_t Index){if(auto* R=Find(Battlers[int32(Index)]))Advance(*R,Now);});
  for (auto& Pair : Proxies) if (const auto* R=Find(Pair.Key);R && IsValid(Pair.Value)) Pair.Value->SetView(View(*R),Data->TileToWorld(R->Profile.MapId,R->Profile.Tile));
 }
 if(RankedAccumulator>=FMath::Clamp(Settings->RivalRankedInterval,1.f,60.f)){RankedAccumulator=0;RankedPass(NowSeconds());}
 if (InterestAccumulator>=1.f) {InterestAccumulator=0;UpdateInterest();}
 // The configured value is hard-capped at 60s so five-hour save gaps cannot accumulate.
 if (SaveAccumulator>=FMath::Clamp(Settings->RivalSaveSeconds,15.f,60.f)) {SaveAccumulator=0;RequestSave();}
}
