#include "NXTAdminSubsystem.h"
#include "NXTAdminSave.h"
#include "NXTAdminRules.h"
#include "NXTAccountStore.h"
#include "NXTAuthCrypto.h"
#include "NXTGameplay.h"
#include "NXTGameplayMath.h"
#include "NXTFieldGameplay.h"
#include "NXTWorldData.h"
#include "NXTSettings.h"
#include "NXTPlayerController.h"
#include "NXTSocialSubsystem.h"
#include "NXTRivalSubsystem.h"
#include "NXTGameMode.h"
#include "NXTExtensionSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/NetConnection.h"
#include "GameFramework/GameSession.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/DateTime.h"
#include "Misc/Paths.h"
#include "Misc/OutputDevice.h"
#include "PlatformFeatures.h"
#include "SaveGameSystem.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/GarbageCollection.h"
#include "UObject/UnrealType.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#include <TlHelp32.h>
#endif

namespace NXTAdmin
{
using FObject=TSharedPtr<FJsonObject>;
FString U(const std::string& S){return UTF8_TO_TCHAR(S.c_str());}
std::string S(const FString& V){return TCHAR_TO_UTF8(*V);}
void Wipe(FString& Value){if(!Value.IsEmpty())FMemory::Memzero(Value.GetCharArray().GetData(),Value.GetCharArray().Num()*sizeof(TCHAR));Value.Empty();}
FObject Object(const FObject& O,const FString& K){const FObject* R=nullptr;return O&&O->TryGetObjectField(K,R)?*R:nullptr;}
FString String(const FObject& O,const FString& K,const FString& D=FString()){FString R;return O&&O->TryGetStringField(K,R)?R:D;}
int32 Number(const FObject& O,const FString& K,int32 D=0){double R=0;return O&&O->TryGetNumberField(K,R)?int32(R):D;}
bool Boolean(const FObject& O,const FString& K,bool D=false){bool R=false;return O&&O->TryGetBoolField(K,R)?R:D;}
const TArray<TSharedPtr<FJsonValue>>& Array(const FObject& O,const FString& K){static const TArray<TSharedPtr<FJsonValue>> Empty;const TArray<TSharedPtr<FJsonValue>>* R=nullptr;return O&&O->TryGetArrayField(K,R)?*R:Empty;}
FString JSON(const FObject& O){if(!O)return TEXT("{}");FString Out;FJsonSerializer::Serialize(O.ToSharedRef(),TJsonWriterFactory<>::Create(&Out));return Out;}
bool Integer(const FString& Text,int64 Lo,int64 Hi,int64& Value,FString& Error)
{std::int64_t N=0;if(!NXTAdminRules::Number(S(Text),Lo,Hi,N)){Error=FString::Printf(TEXT("Enter an integer from %lld to %lld."),Lo,Hi);return false;}Value=N;return true;}
bool Count(const TArray<FString>& Args,int32 Min,int32 Max,FString& Error)
{if(Args.Num()<Min||Args.Num()>Max){Error=TEXT("Wrong number of arguments. Use help <command> for exact syntax.");return false;}return true;}
FString Join(const TArray<FString>& Args,int32 Start=0){FString Out;for(int32 I=Start;I<Args.Num();++I){if(!Out.IsEmpty())Out+=TEXT(" ");Out+=Args[I];}return Out;}
FString Exact(const FObject& Table,const FString& Input,FString& Error)
{
 if(!Table){Error=TEXT("The content catalog is unavailable.");return {};}
 if(Table->HasField(Input))return Input;
 FString Found;for(const auto& Pair:Table->Values){const FString Key(*Pair.Key);if(Key.Equals(Input,ESearchCase::IgnoreCase)||String(Pair.Value->AsObject(),TEXT("name")).Equals(Input,ESearchCase::IgnoreCase))
 {if(!Found.IsEmpty()){Error=TEXT("That name is ambiguous; use the exact catalog ID.");return {};}Found=Key;}}
 if(Found.IsEmpty())Error=TEXT("Unknown catalog identity. Use species/items/moves/maps to find its ID.");return Found;
}
void Page(const TArray<FString>& Rows,int32 At,TArray<FString>& Out)
{Out.Add(FString::Printf(TEXT("%d entries | page %d"),Rows.Num(),At));const int32 Start=(At-1)*50;for(int32 I=Start;I<FMath::Min(Start+50,Rows.Num());++I)Out.Add(Rows[I]);}
FString MonLine(const FNXTCreature& C){return FString::Printf(TEXT("%s | %s | %s | Lv.%d | HP %d/%d"),*C.Id,*C.Species,*C.Variety,C.Level,C.HP,C.MaxHP);}
FNXTCreature* Creature(FNXTProfile& P,const FString& Token,FString& Location,FString& Error)
{
 if(Token.StartsWith(TEXT("party:"))){int64 I=0;if(!Integer(Token.Mid(6),1,6,I,Error))return nullptr;if(!P.Party.IsValidIndex(int32(I)-1)){Error=TEXT("That party slot is empty.");return nullptr;}Location=FString::FromInt(int32(I)-1);return &P.Party[int32(I)-1];}
 for(int32 I=0;I<P.Party.Num();++I)if(P.Party[I].Id==Token){Location=FString::FromInt(I);return &P.Party[I];}
 for(int32 I=0;I<P.Storage.Num();++I)if(P.Storage[I].Id==Token){Location=TEXT("s")+FString::FromInt(I);return &P.Storage[I];}
 Error=TEXT("No owned Pokemon matches that stable ID or party slot.");return nullptr;
}
bool SupportedVariety(const FObject& Species,const FString& Key)
{return Key==TEXT("normal")||Object(Object(Species,TEXT("varieties")),Key).IsValid()||(Key==TEXT("shiny")&&!String(Species,TEXT("shiny")).IsEmpty());}
FString SettingsFingerprint(const UNXTSettings* Settings)
{
 FString Out=FString::Printf(TEXT("%d|%d|%d|%d|"),Settings->bAdminConsoleEnabled,Settings->bAllowDeveloperCommands,Settings->AdminConfirmationSeconds,Settings->bAllowRegistration);
 auto Disabled=Settings->DisabledAdminCommands;Disabled.Sort();return Out+FString::Join(Disabled,TEXT("|"));
}
bool ReloadCandidate(UNXTAdminSubsystem* Owner,UNXTSettings*& Candidate,FString& Error)
{
 const auto* Current=GetDefault<UNXTSettings>();Candidate=DuplicateObject<UNXTSettings>(Current,Owner);Candidate->ReloadConfig();
 const TSet<FName> Allowed={TEXT("bAdminConsoleEnabled"),TEXT("bAllowDeveloperCommands"),TEXT("AdminConfirmationSeconds"),TEXT("DisabledAdminCommands"),TEXT("bAllowRegistration")};
 for(TFieldIterator<FProperty> It(UNXTSettings::StaticClass());It;++It)if(It->HasAnyPropertyFlags(CPF_Config)&&!Allowed.Contains(It->GetFName())&&!It->Identical_InContainer(Current,Candidate))
 {Error=TEXT("Only administration policy and registration can reload. Restore other changed settings or restart the host.");return false;}
 if(Candidate->AdminConfirmationSeconds<15||Candidate->AdminConfirmationSeconds>300){Error=TEXT("Admin confirmation expiry must be 15..300 seconds.");return false;}
 for(const auto& Name:Candidate->DisabledAdminCommands){const auto* Spec=NXTAdminRules::Find(S(Name));if(!Spec){Error=TEXT("Disabled admin command is unknown: ")+Name;return false;}const FString Canonical=UTF8_TO_TCHAR(Spec->Name);if(Canonical==TEXT("help")||Canonical==TEXT("confirm")||Canonical==TEXT("cancel")||Canonical==TEXT("cancelshutdown")){Error=TEXT("Help and cancellation commands cannot be disabled.");return false;}}
 return true;
}
}
using namespace NXTAdmin;

void UNXTAdminSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{Super::Initialize(Collection);Started=FPlatformTime::Seconds();TickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&UNXTAdminSubsystem::Tick),.25f);}
void UNXTAdminSubsystem::Deinitialize()
{FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);auto Copy=TestBattles;for(const auto& Pair:Copy)EndTest(Pair.Key,FString());Pending.Empty();Super::Deinitialize();}
bool UNXTAdminSubsystem::AllowedHost(const ANXTPlayerController* Host) const
{
 if(!IsInGameThread()||!GetWorld())return false;const auto Mode=GetWorld()->GetNetMode();
 if(!Host)return Mode==NM_DedicatedServer;
 return Host->GetGameInstance()==GetGameInstance()&&Host->HasAuthority()&&Host->IsLocalController()&&Mode==NM_ListenServer;
}
ANXTPlayerController* UNXTAdminSubsystem::FindPlayer(const FString& SessionId) const
{if(!GetWorld()||SessionId.IsEmpty())return nullptr;for(FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)if(auto* PC=Cast<ANXTPlayerController>(It->Get());PC&&PC->HasAuthority()&&PC->GetAccountSessionId()==SessionId)return PC;return nullptr;}
FString UNXTAdminSubsystem::Fingerprint(const FNXTAdminPlan& Plan) const
{
 FString Text=Plan.Command+TEXT("\n")+FString::Join(Plan.Arguments,TEXT("\n"))+TEXT("\n")+FString::Join(Plan.Lines,TEXT("\n"));
 for(const auto& V:Plan.Targets){auto* PC=FindPlayer(V.SessionId);Text+=FString::Printf(TEXT("|%s|%lld|%llu|%s|%d"),*V.User,V.Generation,V.Revision,*V.SessionId,PC&&PC->IsGameplayBusy());}
 Text+=FString::Printf(TEXT("|schedule=%.6f|restart=%d"),ShutdownAt,bRestart);return NXTAuthCrypto::SHA256Hex(Text);
}
FString UNXTAdminSubsystem::ExecuteHostCommand(ANXTPlayerController* Host,const FString& CommandLine)
{
 if(!AllowedHost(Host))return TEXT("Administration is available only to the local authoritative host or dedicated-server console.");
 if(const auto* Hooks=GetWorld()->GetSubsystem<UNXTExtensionSubsystem>();Hooks&&(Hooks->IsDispatchingNotification()||Hooks->IsWorldShuttingDown()))return TEXT("Server extension notifications cannot issue administrative commands or restart gameplay during shutdown.");
 if(bExecuting)return TEXT("An administrative operation is already running.");
 TGuardValue<bool> Guard(bExecuting,true);if(CommandLine.Len()>1024)return TEXT("Command exceeds 1024 characters.");
 std::vector<std::string> Words;std::string ParseError;if(!NXTAdminRules::Parse(S(CommandLine),Words,ParseError))return U(ParseError);if(Words.empty())return TEXT("Enter help for native host commands.");
 const auto* Spec=NXTAdminRules::Find(Words[0]);if(!Spec)return TEXT("Unknown command. Enter help.");const FString Name=UTF8_TO_TCHAR(Spec->Name);
 TArray<FString> Args;for(size_t I=1;I<Words.size();++I)Args.Add(U(Words[I]));const auto* Settings=GetDefault<UNXTSettings>();
 if(!Settings->bAdminConsoleEnabled)return TEXT("Host administration is disabled in Project Settings.");
 const bool ControlCommand=Name==TEXT("help")||Name==TEXT("confirm")||Name==TEXT("cancel")||Name==TEXT("cancelshutdown");
 if(!ControlCommand)for(const auto& Disabled:Settings->DisabledAdminCommands)if(const auto* C=NXTAdminRules::Find(S(Disabled));C&&Name==UTF8_TO_TCHAR(C->Name))return TEXT("That command is disabled by the host policy.");
 if(Spec->Developer&&!Settings->bAllowDeveloperCommands)return TEXT("Developer commands are disabled in Project Settings.");
 const double Now=FPlatformTime::Seconds();TArray<FString> Expired;for(const auto& Pair:Pending)if(Pair.Value.Expires<=Now)Expired.Add(Pair.Key);for(const auto& Key:Expired)Pending.Remove(Key);
 const FString Actor=Host?Host->GetAccountSessionId():TEXT("dedicated-console");
 if(Name==TEXT("cancel")){if(Args.Num()>1)return TEXT("Use cancel [token].");if(Args.IsEmpty()){for(auto It=Pending.CreateIterator();It;++It)if(It.Value().Actor==Actor)It.RemoveCurrent();return TEXT("Your pending previews were cancelled.");}const auto* P=Pending.Find(Args[0]);if(!P||P->Actor!=Actor)return TEXT("No matching pending preview.");Pending.Remove(Args[0]);return TEXT("Preview cancelled.");}
 FNXTAdminPlan Plan;FString Error;
 if(Name==TEXT("confirm"))
 {
  if(Args.Num()!=1)return TEXT("Use confirm <token>.");const auto* Found=Pending.Find(Args[0]);if(!Found||Found->Actor!=Actor)return TEXT("Confirmation is missing, expired or belongs to another local session.");
  const auto Saved=*Found;Pending.Remove(Args[0]);const auto* Original=NXTAdminRules::Find(S(Saved.Command));if(!Original)return TEXT("Command is no longer available.");
  if(Original->Developer&&!Settings->bAllowDeveloperCommands)return TEXT("Developer commands are now disabled.");
  for(const auto& Disabled:Settings->DisabledAdminCommands)if(const auto* C=NXTAdminRules::Find(S(Disabled));C&&Saved.Command==UTF8_TO_TCHAR(C->Name))return TEXT("That command is now disabled.");
  if(!Prepare(Saved.Command,Saved.Arguments,Plan,Error))return Error;
  if(Fingerprint(Plan)!=Saved.Fingerprint)return TEXT("The target, session, configuration or scheduled action changed. Create a new preview.");
 }
 else
 {
  if(!Prepare(Name,Args,Plan,Error))return Error;
  if(Spec->Confirm){if(Pending.Num()>=16)return TEXT("Sixteen previews are already pending. Confirm or cancel one first.");const FString Token=FGuid::NewGuid().ToString(EGuidFormats::Digits);FNXTAdminPending P;P.Command=Name;P.Arguments=Args;P.Fingerprint=Fingerprint(Plan);P.Actor=Actor;P.Expires=Now+FMath::Clamp(Settings->AdminConfirmationSeconds,15,300);Pending.Add(Token,MoveTemp(P));return FString::Join(Plan.Lines,TEXT("\n"))+TEXT("\nPREVIEW ONLY. To apply this unchanged plan: confirm ")+Token;}
 }
 FString Result;if(!Apply(Plan,Result))return TEXT("FAILED: ")+Result;return Result;
}
void UNXTAdminSubsystem::ExecuteConsoleCommand(ANXTPlayerController* Host,const FString& CommandLine,FOutputDevice& Output)
{
 // FOutputDevice can be GLog. Passwords never enter it, even when the operator
 // executes a confirmed reset from the ordinary Unreal console.
 std::vector<std::string> Words;std::string Error;bool PasswordCommand=false;
 if(NXTAdminRules::Parse(S(CommandLine),Words,Error)&&!Words.empty())if(const auto* Spec=NXTAdminRules::Find(Words[0]))
 {FString Name=UTF8_TO_TCHAR(Spec->Name);if(Name==TEXT("confirm")&&Words.size()==2){if(const auto* P=Pending.Find(U(Words[1])))Name=P->Command;}PasswordCommand=Name==TEXT("resetpassword")||Name==TEXT("createaccount");}
 bool Interactive=false;
#if PLATFORM_WINDOWS
 const HANDLE Console=GetStdHandle(STD_OUTPUT_HANDLE);DWORD Mode=0;Interactive=Console!=INVALID_HANDLE_VALUE&&Console!=nullptr&&GetConsoleMode(Console,&Mode)!=0;
#endif
 if(PasswordCommand&&!Interactive){Output.Log(TEXT("Password creation/reset requires an interactive OS console or the native host admin panel. Redirected/log-only console output is refused before any change."));return;}
 FString Result=ExecuteHostCommand(Host,CommandLine);const int32 SecretAt=Result.Find(TEXT("\nNEW PASSWORD"));
 if(SecretAt==INDEX_NONE){Output.Log(*Result);return;}
 const FString Safe=Result.Left(SecretAt);Output.Log(*Safe);
#if PLATFORM_WINDOWS
 if(Interactive){const FString Secret=Result.Mid(SecretAt)+TEXT("\r\n");DWORD Written=0;if(!WriteConsoleW(Console,*Secret,Secret.Len(),&Written,nullptr)||Written!=DWORD(Secret.Len()))Output.Log(TEXT("Credential changed, but one-time terminal delivery failed. Use the native host panel to reset it; do not repeat unrelated commands."));}
#endif
 Wipe(Result);
}

bool UNXTAdminSubsystem::Prepare(const FString& Name,const TArray<FString>& Args,FNXTAdminPlan& Plan,FString& Error)
{
 Plan.Command=Name;Plan.Arguments=Args;auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();auto* Data=GetGameInstance()->GetSubsystem<UNXTWorldData>();auto* Game=GetGameInstance()->GetSubsystem<UNXTGameplay>();auto* Field=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>();
 if(!Store||!Data||!Data->Root||!Game||!Field){Error=TEXT("Native host services are not ready.");return false;}
 auto Target=[&](const FString& User,bool Online=false,bool Idle=false)->FNXTAdminAccountView*
 {FNXTAdminAccountView V;if(!Store->AdminReadAccount(User,V,Error))return nullptr;auto* PC=FindPlayer(V.SessionId);if(Online&&(!PC||!PC->HasLiveAccount()||!V.bOnline)){Error=TEXT("That account must be online.");return nullptr;}if(Idle&&PC&&PC->IsGameplayBusy()){Error=TEXT("That player is in a battle, trade or test; finish or cancel it first.");return nullptr;}Plan.Targets.Add(MoveTemp(V));return &Plan.Targets.Last();};
 auto Change=[&](const FNXTAdminAccountView& V)->FNXTAdminAccountChange&
 {FNXTAdminAccountChange C;C.User=V.User;C.ExpectedGeneration=V.Generation;C.ExpectedRevision=V.Revision;C.Profile=V.Profile;C.Moderation=V.Moderation;C.Command=Name;C.Detail=Join(Args,1).Left(1024);Plan.Changes.Add(MoveTemp(C));return Plan.Changes.Last();};
 auto AllOnline=[&](){TArray<ANXTPlayerController*> PCs;for(FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)if(auto* PC=Cast<ANXTPlayerController>(It->Get());PC&&PC->HasLiveAccount())PCs.Add(PC);PCs.Sort([](const auto& A,const auto& B){return A.GetServerProfile().DisplayName<B.GetServerProfile().DisplayName;});return PCs;};
 if(Name==TEXT("help"))
 {
  if(!Count(Args,0,1,Error))return false;const auto* Settings=GetDefault<UNXTSettings>();const auto* Specific=Args.IsEmpty()?nullptr:NXTAdminRules::Find(S(Args[0]));
  Plan.Lines.Add(TEXT("LOCAL HOST CONSOLE | exact account usernames | quote names with spaces | destructive commands preview first"));
  for(const auto& C:NXTAdminRules::Commands){if(C.Developer&&!Settings->bAllowDeveloperCommands)continue;const FString Key=UTF8_TO_TCHAR(C.Name);if(!Args.IsEmpty()&&(!Specific||Specific!=&C)&&!FString(UTF8_TO_TCHAR(C.Category)).Equals(Args[0],ESearchCase::IgnoreCase))continue;
   Plan.Lines.Add(Key+TEXT(" ")+UTF8_TO_TCHAR(C.Usage)+TEXT(" — ")+UTF8_TO_TCHAR(C.Summary)+(C.Confirm?TEXT(" [confirmation]"):TEXT("")));}
  return true;
 }
 if(Name==TEXT("givepokemon")||Name==TEXT("clonepokemon")||Name==TEXT("testbattle"))
 {
  if(!Count(Args,2,Name==TEXT("clonepokemon")?2:4,Error))return false;auto* V=Target(Args[0],Name==TEXT("testbattle"),true);if(!V)return false;FNXTCreature Mon;
  if(Name==TEXT("clonepokemon")){auto P=V->Profile;FString Location;auto* Original=Creature(P,Args[1],Location,Error);if(!Original)return false;Mon=*Original;Mon.Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);}
  else{const FString Key=Exact(Object(Data->Root,TEXT("species")),Args[1],Error);if(Key.IsEmpty())return false;int64 Level=5;if(Args.Num()>2&&!Integer(Args[2],1,100,Level,Error))return false;const FString Variety=Args.Num()>3?Args[3].ToLower():TEXT("normal");Mon=Game->CreateCreature(Key,int32(Level),Variety,Name==TEXT("testbattle")?TEXT("Console test"):V->Profile.DisplayName);if(Mon.Id.IsEmpty()){Error=TEXT("Species, level or requested variety is unavailable.");return false;}}
  if(Name==TEXT("testbattle")){bool Healthy=false;for(const auto& C:V->Profile.Party)Healthy|=C.HP>0;if(!Healthy){Error=TEXT("Heal the player's party before starting a cloned test duel.");return false;}auto& C=Change(*V);C.Profile.Party={Mon};Plan.Lines.Add(TEXT("Start a cloned test duel for ")+V->User+TEXT(" against ")+Mon.Species+TEXT(". No rewards, captures or adventure changes."));return true;}
  auto& C=Change(*V);if(C.Profile.Party.Num()+C.Profile.Storage.Num()>=FMath::Clamp(GetDefault<UNXTSettings>()->StorageCapacity,6,1000)){Error=TEXT("The collection is full.");return false;}if(C.Profile.Party.Num()<6)C.Profile.Party.Add(Mon);else C.Profile.Storage.Add(Mon);Field->Observe(C.Profile,Mon.Species,true,Mon.Variety);Field->RefreshProfile(C.Profile);Plan.Lines.Add(TEXT("Grant unique Pokemon to ")+V->User+TEXT(": ")+MonLine(Mon));return true;
 }
 const TSet<FString> CreatureEdits={TEXT("removepokemon"),TEXT("setlevel"),TEXT("setexp"),TEXT("learn"),TEXT("forget"),TEXT("setnature"),TEXT("setivs"),TEXT("setvariety"),TEXT("setshiny"),TEXT("sethp"),TEXT("setstatus"),TEXT("addmove"),TEXT("clearmoves"),TEXT("evolve")};
 if(CreatureEdits.Contains(Name))
 {
  const int32 Min=Name==TEXT("removepokemon")||Name==TEXT("clearmoves")||Name==TEXT("evolve")?2:Name==TEXT("learn")||Name==TEXT("addmove")?4:Name==TEXT("setivs")?8:3;
  if(!Count(Args,Min,Name==TEXT("evolve")?3:Min,Error))return false;auto* V=Target(Args[0],false,true);if(!V)return false;auto& ChangeRow=Change(*V);auto& P=ChangeRow.Profile;FString Location;auto* C=Creature(P,Args[1],Location,Error);if(!C)return false;const FString Id=C->Id;const auto Species=Object(Object(Data->Root,TEXT("species")),C->Species);int64 Value=0;
  if(Name==TEXT("removepokemon")){P.Party.RemoveAll([&](const auto& M){return M.Id==Id;});P.Storage.RemoveAll([&](const auto& M){return M.Id==Id;});bool Healthy=false;for(const auto& M:P.Party)Healthy|=M.HP>0;if(P.Party.IsEmpty()||!Healthy){Error=TEXT("Keep at least one healthy party Pokemon.");return false;}}
  else if(Name==TEXT("setlevel")||Name==TEXT("setexp")){const int32 Growth=Number(Species,TEXT("growth"));if(!Integer(Args[2],Name==TEXT("setlevel")?1:0,Name==TEXT("setlevel")?100:NXTMath::GrowthExperience(100,Growth),Value,Error))return false;const int32 Total=Name==TEXT("setlevel")?NXTMath::GrowthExperience(int32(Value),Growth):int32(Value);if(!Game->AdminSetExperience(*C,Total,Error))return false;}
  else if(Name==TEXT("setnature")){static const TCHAR* Natures[]={TEXT("Hardy"),TEXT("Lonely"),TEXT("Brave"),TEXT("Adamant"),TEXT("Naughty"),TEXT("Bold"),TEXT("Docile"),TEXT("Relaxed"),TEXT("Impish"),TEXT("Lax"),TEXT("Timid"),TEXT("Hasty"),TEXT("Serious"),TEXT("Jolly"),TEXT("Naive"),TEXT("Modest"),TEXT("Mild"),TEXT("Quiet"),TEXT("Bashful"),TEXT("Rash"),TEXT("Calm"),TEXT("Gentle"),TEXT("Sassy"),TEXT("Careful"),TEXT("Quirky")};int32 Nature=-1;for(int32 I=0;I<25;++I)if(Args[2].Equals(Natures[I],ESearchCase::IgnoreCase))Nature=I;if(Nature<0){if(!Integer(Args[2],0,24,Value,Error))return false;Nature=int32(Value);}C->Nature=Nature;Game->AdminRecalculateCreature(*C);}
  else if(Name==TEXT("setivs")){C->IVs.SetNum(6);for(int32 I=0;I<6;++I){if(!Integer(Args[I+2],0,31,Value,Error))return false;const int32 NativeIndex=I<3?I:I==3?4:I==4?5:3;C->IVs[NativeIndex]=int32(Value);}Game->AdminRecalculateCreature(*C);}
  else if(Name==TEXT("setvariety")||Name==TEXT("setshiny")){FString Variety=Args[2].ToLower();if(Name==TEXT("setshiny")){bool Shiny=false;if(!NXTAdminRules::Boolean(S(Variety),Shiny)){Error=TEXT("Use true or false.");return false;}Variety=Shiny?TEXT("shiny"):TEXT("normal");}if(!SupportedVariety(Species,Variety)){Error=TEXT("No verified artwork is available for that species and variety.");return false;}C->Variety=Variety;Field->Observe(P,C->Species,true,C->Variety);}
  else if(Name==TEXT("sethp")){if(!Integer(Args[2],0,C->MaxHP,Value,Error))return false;C->HP=int32(Value);}
  else if(Name==TEXT("setstatus")){const FString Status=Args[2].ToLower();const TSet<FString> Supported={TEXT("none"),TEXT("burn"),TEXT("poison"),TEXT("toxic"),TEXT("paralysis"),TEXT("sleep")};if(!Supported.Contains(Status)){Error=TEXT("Unsupported status.");return false;}C->Status=Status==TEXT("none")?FString():Status;C->SleepTurns=Status==TEXT("sleep")?3:0;}
  else if(Name==TEXT("forget")){if(!Integer(Args[2],1,4,Value,Error))return false;const int32 Slot=int32(Value)-1;if(!C->Moves.IsValidIndex(Slot)){Error=TEXT("That move slot is empty.");return false;}C->Moves.RemoveAt(Slot);C->PP.RemoveAt(Slot);C->PPUps.RemoveAt(Slot);}
  else if(Name==TEXT("clearmoves")){C->Moves.Empty();C->PP.Empty();C->PPUps.Empty();}
  else if(Name==TEXT("learn")||Name==TEXT("addmove"))
  {
   const FString Key=Exact(Object(Data->Root,TEXT("moves")),Args[2],Error);if(Key.IsEmpty()||!Integer(Args[3],1,4,Value,Error))return false;const int32 MoveId=FCString::Atoi(*Key),Slot=int32(Value)-1;
   if(Name==TEXT("learn")){bool Handled=false;FNXTBattleView Battle;const bool bPendingMove=!C->PendingMoves.IsEmpty()&&C->PendingMoves[0]==MoveId;const FString Arg=bPendingMove?Location+TEXT(":")+FString::FromInt(Slot):Location+TEXT(":")+Key+TEXT(":")+FString::FromInt(Slot);if(!Game->HandleItemAction(P,Battle,bPendingMove?TEXT("learn"):TEXT("remember"),Arg,Error,Handled)||!Handled)return false;}
   else{if(Slot>C->Moves.Num()){Error=TEXT("Choose an existing slot or the next empty slot.");return false;}for(int32 I=0;I<C->Moves.Num();++I)if(I!=Slot&&C->Moves[I]==MoveId){Error=TEXT("Duplicate known moves are not allowed.");return false;}if(Slot==C->Moves.Num()){C->Moves.Add(MoveId);C->PP.Add(0);C->PPUps.Add(0);}else C->Moves[Slot]=MoveId;C->PPUps[Slot]=0;C->PP[Slot]=Game->PPMax(*C,Slot);for(int32 I=C->PendingMoves.Num()-1;I>=0;--I)if(C->PendingMoves[I]==MoveId){C->PendingMoves.RemoveAt(I);C->PendingMoveSources.RemoveAt(I);C->PendingMoveLevels.RemoveAt(I);}}
  }
  else
  {
   // Let the normal authored evolution handler decide eligibility and consume
   // its required item. For an omitted target, exactly one candidate may succeed.
   TArray<FString> Candidates;if(Args.Num()>2){const FString Key=Exact(Object(Data->Root,TEXT("species")),Args[2],Error);if(Key.IsEmpty())return false;Candidates.Add(Key);}else{auto Rows=Array(Object(Object(Data->Root,TEXT("adventureRom")),TEXT("evolutions")),C->Species);Rows.Append(Array(Object(Object(Data->Root,TEXT("itemMechanics")),TEXT("evolutions")),C->Species));for(const auto& R:Rows){const auto O=R->AsObject();const FString To=String(O,TEXT("target"));if(!To.IsEmpty())Candidates.AddUnique(To);}}
   int32 Matches=0;FNXTProfile Chosen;FString Last;for(const auto& Key:Candidates){auto Candidate=P;FNXTBattleView Battle;bool Handled=false;FString Message;if(Game->HandleItemAction(Candidate,Battle,TEXT("evolve"),Location+TEXT(":")+Key,Message,Handled)&&Handled){++Matches;Chosen=MoveTemp(Candidate);}else Last=Message;}
   if(Matches!=1){Error=Matches>1?TEXT("Several authored evolutions are eligible; supply an explicit target."):Last.IsEmpty()?TEXT("No eligible authored evolution. Meet its condition and resume any paused choice."):Last;return false;}P=MoveTemp(Chosen);
  }
  if(!Field->ValidateLiveSurf(P,Error))return false;Field->RefreshProfile(P);Plan.Lines.Add(Name+TEXT(" for ")+V->User+TEXT(" | Pokemon ")+Id);return true;
 }
 if(Name==TEXT("heal")||Name==TEXT("healall")||Name==TEXT("save")||Name==TEXT("saveall"))
 {
  if(!Count(Args,Name==TEXT("heal")?1:0,Name==TEXT("heal")||Name==TEXT("save")?1:0,Error))return false;
  if(!Args.IsEmpty()){auto* V=Target(Args[0],false,Name==TEXT("heal"));if(!V)return false;auto& C=Change(*V);if(Name==TEXT("heal"))Game->HealParty(C.Profile);}
  else for(auto* PC:AllOnline()){if(Name==TEXT("healall")&&PC->IsGameplayBusy()){Plan.Lines.Add(TEXT("Skipped busy player: ")+PC->GetServerProfile().DisplayName);continue;}auto* V=Target(PC->GetServerProfile().DisplayName);if(!V)return false;auto& C=Change(*V);if(Name==TEXT("healall"))Game->HealParty(C.Profile);}
  Plan.Lines.Insert(FString::Printf(TEXT("%s: %d accounts in one bounded administrative transaction."),*Name,Plan.Changes.Num()),0);return true;
 }
 if(Name==TEXT("giveitem")||Name==TEXT("removeitem")||Name==TEXT("setitem")||Name==TEXT("clearinventory")||Name==TEXT("givemoney")||Name==TEXT("removemoney")||Name==TEXT("setmoney"))
 {
  const bool Item=Name.Contains(TEXT("item"));if(!Count(Args,Name==TEXT("clearinventory")?1:Item?3:2,Name==TEXT("clearinventory")?1:Item?3:2,Error))return false;auto* V=Target(Args[0],false,true);if(!V)return false;auto& C=Change(*V);int64 Amount=0;
  if(Name==TEXT("clearinventory")){C.Profile.Bag.Empty();C.Profile.MailArchive.Empty();}
  else if(Item){const auto Key=Exact(Object(Data->Root,TEXT("items")),Args[1],Error);if(Key.IsEmpty()||!Integer(Args[2],Name==TEXT("setitem")?0:1,999,Amount,Error))return false;const int32 Old=C.Profile.Bag.FindRef(Key);const int64 New=Name==TEXT("giveitem")?Old+Amount:Name==TEXT("removeitem")?Old-Amount:Amount;if(New<0||New>999){Error=TEXT("This would underflow the item stack or exceed 999.");return false;}if(New)C.Profile.Bag.Add(Key,int32(New));else C.Profile.Bag.Remove(Key);}
  else{if(!Integer(Args[1],Name==TEXT("setmoney")?0:1,999999999,Amount,Error))return false;const int64 New=Name==TEXT("givemoney")?C.Profile.Money+Amount:Name==TEXT("removemoney")?C.Profile.Money-Amount:Amount;if(New<0||New>999999999){Error=TEXT("This would underflow the balance or exceed the native currency limit.");return false;}C.Profile.Money=int32(New);}
  Field->RefreshProfile(C.Profile);Plan.Lines.Add(Name+TEXT(" for ")+V->User+TEXT(" | ")+Join(Args,1));return true;
 }
 if(Name==TEXT("economy"))
 {
  if(!Count(Args,0,0,Error))return false;int32 Offset=0,Total=0;int64 Money=0;do{TArray<FNXTAdminAccountView> PageRows;if(!Store->AdminListAccounts(Offset,32,PageRows,Total,Error))return false;if(PageRows.IsEmpty()&&Offset<Total){Error=TEXT("Account enumeration stopped before its reported total.");return false;}for(const auto& V:PageRows)Money+=V.Profile.Money;Offset+=PageRows.Num();}while(Offset<Total);Plan.Lines.Add(FString::Printf(TEXT("%d accounts | total currency %lld | host-authoritative current/saved snapshots"),Total,Money));return true;
 }
 if(Name==TEXT("teleport")||Name==TEXT("goto")||Name==TEXT("unstuck"))
 {
  if(!Count(Args,Name==TEXT("unstuck")?1:2,Name==TEXT("unstuck")?1:Name==TEXT("goto")?2:4,Error))return false;if(Name==TEXT("teleport")&&Args.Num()==3){Error=TEXT("Provide both X and Y, or neither.");return false;}
  auto* V=Target(Args[0],false,true);if(!V)return false;auto& C=Change(*V);const FString TargetUser=V->User;FString Map;FIntPoint Position;
  if(Name==TEXT("goto")){auto* To=Target(Args[1]);if(!To)return false;if(To->User==TargetUser){Error=TEXT("Select two different players.");return false;}Map=To->Profile.MapId;Position=To->Profile.Tile;}
  else{Map=Name==TEXT("unstuck")?String(Object(Data->Root,TEXT("homes")),C.Profile.Region):Exact(Object(Data->Root,TEXT("maps")),Args[1],Error);if(Map.IsEmpty())return false;Position=Data->SpawnTile(Map);if(Args.Num()==4){int64 X=0,Y=0;auto M=Data->Map(Map);if(!Integer(Args[2],0,Number(M,TEXT("width"))-1,X,Error)||!Integer(Args[3],0,Number(M,TEXT("height"))-1,Y,Error))return false;Position=FIntPoint(int32(X),int32(Y));}}
  const auto M=Data->Map(Map);if(!M||!Boolean(M,TEXT("playable"),true)){Error=TEXT("The destination map is not playable.");return false;}
  auto Safe=[&](FIntPoint P){auto Probe=C.Profile;Probe.MapId=Map;Probe.Tile=P;Probe.bSurf=false;for(const auto& W:Array(M,TEXT("warps"))){auto O=W->AsObject();if(Number(O,TEXT("x"),-1)==P.X&&Number(O,TEXT("y"),-1)==P.Y)return false;}return Field->CanMove(Probe,P,P,true);};
  if(Name==TEXT("goto")){bool Found=false;for(const auto& D:{FIntPoint(0,1),FIntPoint(1,0),FIntPoint(0,-1),FIntPoint(-1,0),FIntPoint(0,0)})if(Safe(Position+D)){Position+=D;Found=true;break;}if(!Found){Error=TEXT("No safe land tile is available beside that player.");return false;}}
  else if(!Safe(Position)){Error=TEXT("The requested tile is blocked, water, a warp or a personal obstacle.");return false;}
  if(!Field->AdminRelocate(C.Profile,Map,Position,Error))return false;C.Profile.bBicycle=false;Field->RefreshProfile(C.Profile);Plan.Lines.Add(TEXT("Move ")+TargetUser+TEXT(" to ")+Map+FString::Printf(TEXT(" (%d,%d)"),Position.X,Position.Y));return true;
 }
 if(Name==TEXT("warn")||Name==TEXT("kick")||Name==TEXT("ban")||Name==TEXT("unban")||Name==TEXT("lockaccount")||Name==TEXT("unlockaccount")||Name==TEXT("resetpassword")||Name==TEXT("freeze")||Name==TEXT("unfreeze")||Name==TEXT("blocktrade")||Name==TEXT("tradecancel"))
 {
  const int32 Min=Name==TEXT("ban")?3:Name==TEXT("warn")||Name==TEXT("lockaccount")||Name==TEXT("blocktrade")?2:1;const int32 Max=Name==TEXT("ban")||Name==TEXT("warn")||Name==TEXT("lockaccount")||Name==TEXT("kick")?20:Min;
  if(!Count(Args,Min,Max,Error))return false;auto* V=Target(Args[0],Name==TEXT("kick")||Name==TEXT("tradecancel"),Name==TEXT("freeze"));if(!V)return false;
  const FString Reason=Name==TEXT("warn")||Name==TEXT("kick")||Name==TEXT("ban")||Name==TEXT("lockaccount")?Join(Args,Name==TEXT("ban")?2:1):FString();if(Reason.Len()>240){Error=TEXT("Reason must be at most 240 characters.");return false;}
  if(Name!=TEXT("kick")&&Name!=TEXT("tradecancel")&&Name!=TEXT("resetpassword"))
  {auto& C=Change(*V);C.Detail=Reason.IsEmpty()?Join(Args,1):Reason;
   if(Name==TEXT("ban")){std::int64_t Seconds=0;if(!NXTAdminRules::Duration(S(Args[1]),Seconds)){Error=TEXT("Use permanent or a duration such as 10m, 2h, 7d (maximum365days).");return false;}C.Moderation.bBanned=true;C.Moderation.BanUntil=Seconds?FDateTime::UtcNow().ToUnixTimestamp()+Seconds:0;C.Moderation.BanReason=Reason;}
   else if(Name==TEXT("unban")){C.Moderation.bBanned=false;C.Moderation.BanUntil=0;C.Moderation.BanReason.Empty();}
   else if(Name==TEXT("lockaccount")){C.Moderation.bLocked=true;C.Moderation.LockReason=Reason;}
   else if(Name==TEXT("unlockaccount")){C.Moderation.bLocked=false;C.Moderation.LockReason.Empty();}
   else if(Name==TEXT("freeze")||Name==TEXT("unfreeze"))C.Moderation.bFrozen=Name==TEXT("freeze");
   else if(Name==TEXT("blocktrade")){bool Block=false;if(!NXTAdminRules::Boolean(S(Args[1]),Block)){Error=TEXT("Use true or false.");return false;}C.Moderation.bTradeBlocked=Block;}
  }
  Plan.Lines.Add(Name+TEXT(" for ")+V->User+(Reason.IsEmpty()?FString():TEXT(" | ")+Reason));return true;
 }
 if(Name==TEXT("reloadconfig")){if(!Count(Args,0,0,Error))return false;UNXTSettings* Candidate=nullptr;if(!ReloadCandidate(this,Candidate,Error))return false;Plan.Lines.Add(TEXT("Reload administration policy and registration only: ")+SettingsFingerprint(Candidate));return true;}
 if(Name==TEXT("shutdown")||Name==TEXT("restart")||Name==TEXT("cancelshutdown"))
 {if(!Count(Args,0,Name==TEXT("cancelshutdown")?0:1,Error))return false;int64 Seconds=0;if(!Args.IsEmpty()&&!Integer(Args[0],0,3600,Seconds,Error))return false;if(Name==TEXT("cancelshutdown")){if(ShutdownAt<0){Error=TEXT("No shutdown or restart is scheduled.");return false;}Plan.Lines.Add(TEXT("Cancel the pending shutdown/restart."));}else{if(ShutdownAt>=0){Error=TEXT("Cancel the existing schedule before replacing it.");return false;}Plan.Lines.Add(Name+TEXT(" after ")+FString::Printf(TEXT("%lld seconds; saves must finish before exit."),Seconds));if(Name==TEXT("restart"))Plan.Lines.Add(TEXT("Restart exits75; launch with Tools/RunHost.ps1 to relaunch automatically."));}return true;}
 if(Name==TEXT("createaccount"))
 {if(!Count(Args,3,3,Error))return false;FString User;if(!UNXTAccountStore::CanonicalizeUsername(Args[0],User)){Error=TEXT("Invalid account name.");return false;}const FString Region=Args[1].Equals(TEXT("Johto"),ESearchCase::IgnoreCase)?TEXT("Johto"):Args[1].Equals(TEXT("Kanto"),ESearchCase::IgnoreCase)?TEXT("Kanto"):FString();if(Region.IsEmpty()){Error=TEXT("Choose Kanto or Johto.");return false;}const FString Starter=Exact(Object(Data->Root,TEXT("species")),Args[2],Error);if(Starter.IsEmpty())return false;const TSet<FString> Allowed=Region==TEXT("Kanto")?TSet<FString>{TEXT("fr_1"),TEXT("fr_4"),TEXT("fr_7")}:TSet<FString>{TEXT("fr_152"),TEXT("fr_155"),TEXT("fr_158")};const bool Selectable=Allowed.Contains(Starter);if(!Selectable){Error=TEXT("Choose a published selectable starter.");return false;}FNXTAdminAccountChange C;C.User=User;C.Profile.DisplayName=User;Game->NewProfile(C.Profile,Region,Starter);C.Command=Name;Plan.Changes.Add(MoveTemp(C));Plan.Lines.Add(TEXT("Create ordinary test account ")+User+TEXT(" in ")+Region+TEXT(". Generated password is shown once after commit."));return true;}
 if(Name==TEXT("win")||Name==TEXT("lose")||Name==TEXT("endbattle"))
 {if(!Count(Args,1,1,Error))return false;auto* V=Target(Args[0],true);if(!V)return false;if(!TestBattles.Contains(V->SessionId)){Error=TEXT("This command controls only a console-created cloned test duel.");return false;}const auto& T=TestBattles[V->SessionId];Plan.Lines.Add(Name+TEXT(" console test ")+T.Key+TEXT(" | no real progression changes."));return true;}
 if(Name==TEXT("gc")||Name==TEXT("memory")||Name==TEXT("threads")||Name==TEXT("logs"))
 {if(!Count(Args,0,Name==TEXT("logs")?1:0,Error))return false;if(Name==TEXT("logs")){int64 Limit=20;if(!Args.IsEmpty()&&!Integer(Args[0],1,100,Limit,Error))return false;if(!LoadAudit(Error))return false;for(int32 I=Audit->Events.Num()-1;I>=FMath::Max(0,Audit->Events.Num()-int32(Limit));--I){const auto& E=Audit->Events[I];Plan.Lines.Add(FString::Printf(TEXT("%lld | %s | %s | %s | %s"),E.UnixSeconds,*E.Command,*E.Target,*E.Outcome,*E.Detail));}return true;}Plan.Lines.Add(Name);return true;}
 if(Name==TEXT("serverinfo")||Name==TEXT("version")||Name==TEXT("online")||Name==TEXT("uptime")||Name==TEXT("time"))
 {
  if(!Count(Args,0,0,Error))return false;const auto PCs=AllOnline();if(Name==TEXT("online"))Plan.Lines.Add(FString::Printf(TEXT("Online %d/%d"),PCs.Num(),FMath::Clamp(GetDefault<UNXTSettings>()->PlayerCap,1,100)));
  else if(Name==TEXT("uptime"))Plan.Lines.Add(FString::Printf(TEXT("Host uptime %.0f seconds"),FPlatformTime::Seconds()-Started));
  else if(Name==TEXT("time")){auto Time=FDateTime::Now();Plan.Lines.Add(Time.ToString()+TEXT(" | encounters: ")+(Time.GetHour()>=4&&Time.GetHour()<10?TEXT("morning"):Time.GetHour()>=10&&Time.GetHour()<18?TEXT("day"):TEXT("night")));}
  else{Plan.Lines.Add(TEXT("Pokemon NXT native | standalone ")+String(Data->Root,TEXT("version"))+TEXT(" | content ")+String(Data->Root,TEXT("pack")));if(Name==TEXT("serverinfo")){int32 Busy=0;for(auto* PC:PCs)Busy+=PC->IsGameplayBusy();Plan.Lines.Add(FString::Printf(TEXT("%d online | %d busy | %d maps | host-only SaveGame | uptime %.0fs"),PCs.Num(),Busy,Data->GetMapIds().Num(),FPlatformTime::Seconds()-Started));auto* Social=GetWorld()->GetSubsystem<UNXTSocialSubsystem>();Plan.Lines.Add(FString::Printf(TEXT("%d adventure/bot battles | %d duels | %d trades | %d invitations | last world frame %.2f ms"),Game->GetActiveBattleCount(),Game->GetActiveDuelCount(),Social?Social->GetActiveTradeCount():0,Social?Social->GetPendingInviteCount():0,GetWorld()->GetDeltaSeconds()*1000.f));}}
  return true;
 }
 if(Name==TEXT("who")||Name==TEXT("connections"))
 {if(!Count(Args,0,Name==TEXT("who")?1:0,Error))return false;int64 At=1;if(!Args.IsEmpty()&&!Integer(Args[0],1,10000,At,Error))return false;TArray<FString> Rows;for(auto* PC:AllOnline()){const auto& P=PC->GetServerProfile();FString Row=P.DisplayName+TEXT(" | ")+P.MapId+FString::Printf(TEXT(" (%d,%d)"),P.Tile.X,P.Tile.Y);if(Name==TEXT("connections")){auto* Conn=PC->GetNetConnection();Row+=TEXT(" | session ")+PC->GetAccountSessionId()+TEXT(" | peer ")+(Conn?Conn->LowLevelGetRemoteAddress(false):TEXT("local"));}Rows.Add(Row);}Page(Rows,int32(At),Plan.Lines);return true;}
 if(Name==TEXT("species")||Name==TEXT("items")||Name==TEXT("moves")||Name==TEXT("maps")||Name==TEXT("iteminfo"))
 {
  if(!Count(Args,Name==TEXT("iteminfo")?1:0,Name==TEXT("iteminfo")?1:2,Error))return false;const auto Table=Object(Data->Root,Name==TEXT("iteminfo")?TEXT("items"):Name);if(!Table){Error=TEXT("Missing catalog.");return false;}
  if(Name==TEXT("iteminfo")){auto Key=Exact(Table,Args[0],Error);if(Key.IsEmpty())return false;Plan.Lines.Add(JSON(Object(Table,Key)).Left(16384));return true;}
  int64 At=1;if(Args.Num()>1&&!Integer(Args[1],1,10000,At,Error))return false;TArray<FString> Keys;for(const auto& Pair:Table->Values)Keys.Add(FString(*Pair.Key));Keys.Sort();TArray<FString> Rows;
  for(const auto& Key:Keys){auto O=Object(Table,Key);const FString Label=String(O,TEXT("name"),Key);if(!Args.IsEmpty()&&!Key.Contains(Args[0])&&!Label.Contains(Args[0]))continue;if(Name==TEXT("maps")&&!Boolean(O,TEXT("playable"),true))continue;FString Row=Key+TEXT(": ")+Label;
   if(Name==TEXT("species")){Row+=TEXT(" | varieties:");for(const auto& V:{TEXT("normal"),TEXT("ancient"),TEXT("metallic"),TEXT("shiny"),TEXT("mystic"),TEXT("shadow")})if(SupportedVariety(O,V))Row+=FString(TEXT(" "))+V;}
   if(Name==TEXT("maps")){const auto Spawn=Data->SpawnTile(Key);Row+=TEXT(" | ")+String(O,TEXT("region"))+FString::Printf(TEXT(" | spawn %d,%d"),Spawn.X,Spawn.Y);}Rows.Add(Row);}
  Page(Rows,int32(At),Plan.Lines);return true;
 }
 if(Name==TEXT("playerinfo")||Name==TEXT("where")||Name==TEXT("team")||Name==TEXT("collection")||Name==TEXT("pokemoninfo")||Name==TEXT("bag")||Name==TEXT("money")||Name==TEXT("ipinfo")||Name==TEXT("history")||Name==TEXT("warnings")||Name==TEXT("tradehistory"))
 {
  const bool Paged=Name==TEXT("collection")||Name==TEXT("history")||Name==TEXT("warnings")||Name==TEXT("tradehistory");if(!Count(Args,Name==TEXT("pokemoninfo")?2:1,Paged||Name==TEXT("pokemoninfo")?2:1,Error))return false;
  auto* V=Target(Args[0],Name==TEXT("ipinfo"));if(!V)return false;const auto& P=V->Profile;auto* PC=FindPlayer(V->SessionId);
  if(Name==TEXT("playerinfo")){Plan.Lines.Add(V->User+(PC?TEXT(" | online"):TEXT(" | offline"))+FString::Printf(TEXT(" | generation %lld | revision %llu | party %d | storage %d | money %d"),V->Generation,V->Revision,P.Party.Num(),P.Storage.Num(),P.Money));Plan.Lines.Add(FString::Printf(TEXT("Banned %d | locked %d | frozen %d | trade blocked %d"),V->Moderation.bBanned&&(!V->Moderation.BanUntil||V->Moderation.BanUntil>FDateTime::UtcNow().ToUnixTimestamp()),V->Moderation.bLocked,V->Moderation.bFrozen,V->Moderation.bTradeBlocked));}
  else if(Name==TEXT("where"))Plan.Lines.Add(P.DisplayName+TEXT(" | ")+P.MapId+FString::Printf(TEXT(" (%d,%d)"),P.Tile.X,P.Tile.Y));
  else if(Name==TEXT("money"))Plan.Lines.Add(FString::Printf(TEXT("%s: %d"),*V->User,P.Money));
  else if(Name==TEXT("bag")){TArray<FString> Keys;P.Bag.GetKeys(Keys);Keys.Sort();for(const auto& K:Keys)Plan.Lines.Add(K+TEXT(": ")+FString::FromInt(P.Bag[K]));}
  else if(Name==TEXT("team")){for(int32 I=0;I<P.Party.Num();++I)Plan.Lines.Add(TEXT("party:")+FString::FromInt(I+1)+TEXT(" | ")+MonLine(P.Party[I]));}
  else if(Name==TEXT("collection")){int64 At=1;if(Args.Num()>1&&!Integer(Args[1],1,10000,At,Error))return false;TArray<FString> Rows;for(const auto& C:P.Party)Rows.Add(TEXT("Party | ")+MonLine(C));for(const auto& C:P.Storage)Rows.Add(TEXT("PC | ")+MonLine(C));Page(Rows,int32(At),Plan.Lines);}
  else if(Name==TEXT("pokemoninfo")){FString Location;auto Copy=P;auto* C=Creature(Copy,Args[1],Location,Error);if(!C)return false;Plan.Lines.Add(MonLine(*C)+FString::Printf(TEXT(" | EXP %d | nature %d | original trainer %s"),C->Experience,C->Nature,*C->OriginalTrainer));for(int32 I=0;I<C->Moves.Num();++I)Plan.Lines.Add(FString::Printf(TEXT("Slot %d: %d PP %d"),I+1,C->Moves[I],C->PP.IsValidIndex(I)?C->PP[I]:0));FString IVs=TEXT("IVs HP/ATK/DEF/SPA/SPD/SPE:");for(int32 I:{0,1,2,4,5,3})IVs+=TEXT(" ")+FString::FromInt(C->IVs.IsValidIndex(I)?C->IVs[I]:0);Plan.Lines.Add(IVs);}
  else if(Name==TEXT("ipinfo")){auto* Conn=PC->GetNetConnection();Plan.Lines.Add(Conn?Conn->LowLevelGetRemoteAddress(false):TEXT("Local listen host; no remote peer."));}
  else{int64 Limit=20;if(Args.Num()>1&&!Integer(Args[1],1,100,Limit,Error))return false;const auto& Events=Name==TEXT("warnings")?V->Warnings:Name==TEXT("tradehistory")?V->TradeEvents:V->AdminEvents;for(int32 I=Events.Num()-1;I>=FMath::Max(0,Events.Num()-int32(Limit));--I){const auto& E=Events[I];Plan.Lines.Add(FString::Printf(TEXT("%lld | %s | %s"),E.UnixSeconds,*E.Command,*E.Detail));}if(Events.IsEmpty())Plan.Lines.Add(TEXT("No retained records. Histories are bounded to the most recent 100 account events."));}
  return true;
 }
 Error=TEXT("No native handler exists for this command.");return false;
}

bool UNXTAdminSubsystem::LoadAudit(FString& Error)
{
 if(bAuditLoaded)return Audit!=nullptr;
 auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();if(!Store||Store->GetHostFingerprint(Error).IsEmpty())return false;
 auto* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();if(!System){Error=TEXT("Native SaveGame storage is unavailable.");return false;}
 const auto State=NXTAccountWritePolicy::ClassifyExistence(System->DoesSaveGameExistWithResult(TEXT("NXT_AdminConsole_v1"),0));
 if(State==NXTAccountWritePolicy::ESlotState::Unavailable){Error=TEXT("Administrative ledger status cannot be checked.");return false;}
 if(State==NXTAccountWritePolicy::ESlotState::Present)
 {
  const FString Path=FPaths::ProjectSavedDir()/TEXT("SaveGames/NXT_AdminConsole_v1.sav");const int64 Bytes=IFileManager::Get().FileSize(*Path);
  if(Bytes<0||Bytes>2*1024*1024){Error=TEXT("Administrative ledger is unreadable or exceeds 2 MiB. Preserve it for recovery.");return false;}
  Audit=Cast<UNXTAdminSave>(UGameplayStatics::LoadGameFromSlot(TEXT("NXT_AdminConsole_v1"),0));
  if(!Audit||Audit->Schema!=1||Audit->Events.Num()>512){Audit=nullptr;Error=TEXT("Administrative ledger failed validation. It was not reset.");return false;}
  for(const auto& E:Audit->Events)if(E.UnixSeconds<0||E.Command.Len()>32||E.Target.Len()>32||E.Outcome.Len()>32||E.Detail.Len()>1024){Audit=nullptr;Error=TEXT("Administrative ledger contains invalid records.");return false;}
 }
 else Audit=Cast<UNXTAdminSave>(UGameplayStatics::CreateSaveGameObject(UNXTAdminSave::StaticClass()));
 bAuditLoaded=Audit!=nullptr;return bAuditLoaded;
}
bool UNXTAdminSubsystem::WriteAudit(const FString& Command,const FString& Target,const FString& Outcome,const FString& Detail,FString& Error)
{
 if(!LoadAudit(Error))return false;auto* Candidate=DuplicateObject<UNXTAdminSave>(Audit,this);FNXTConsoleAuditEvent E;E.UnixSeconds=FDateTime::UtcNow().ToUnixTimestamp();E.Command=Command.Left(32);E.Target=Target.Left(32);E.Outcome=Outcome.Left(32);E.Detail=Detail.Left(1024);
 Candidate->Events.Add(E);if(Candidate->Events.Num()>512)Candidate->Events.RemoveAt(0,Candidate->Events.Num()-512);
 TArray<uint8> Bytes;if(!UGameplayStatics::SaveGameToMemory(Candidate,Bytes)||Bytes.Num()>2*1024*1024){Error=TEXT("Administrative audit could not serialize within its limit.");return false;}
 auto* System=IPlatformFeaturesModule::Get().GetSaveGameSystem();if(!System){Error=TEXT("Administrative audit storage is unavailable.");return false;}
 const bool Written=System->SaveGame(false,TEXT("NXT_AdminConsole_v1"),0,Bytes);TArray<uint8> Readback;
 if(!System->LoadGame(false,TEXT("NXT_AdminConsole_v1"),0,Readback)||Readback!=Bytes){Error=Written?TEXT("Administrative audit write could not be verified. No new operation was authorized."):TEXT("Administrative audit write failed. No new operation was authorized.");return false;}
 Audit=Candidate;return true;
}
void UNXTAdminSubsystem::PublishChanges(const FNXTAdminPlan& Plan)
{
 for(const auto& Target:Plan.Targets)if(auto* PC=FindPlayer(Target.SessionId))
 {
  const auto* Change=Plan.Changes.FindByPredicate([&](const auto& C){return C.User==Target.User;});
  if(!Plan.Changes.IsEmpty()&&!Change)continue;
  FNXTProfile Current;auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();
  const bool Loaded=Store->GetProfile(Target.SessionId,Current);if(!Loaded&&Change)Current=Change->Profile;
  if(Loaded||Change)PC->ApplyCommittedProfile(Current);
  if(Change&&(Plan.Command==TEXT("teleport")||Plan.Command==TEXT("goto")||Plan.Command==TEXT("unstuck")))GetGameInstance()->GetSubsystem<UNXTGameplay>()->MarkTravelCooldown(Current);
  if(Plan.Command==TEXT("warn"))PC->ClientNotice(TEXT("Administrator warning: ")+Join(Plan.Arguments,1));
 if(Plan.Command==TEXT("blocktrade")){if(auto* Social=GetWorld()->GetSubsystem<UNXTSocialSubsystem>())Social->CancelTrade(PC,TEXT("An administrator updated your trading restrictions."));}
 if(Plan.Command==TEXT("freeze")){if(auto* Social=GetWorld()->GetSubsystem<UNXTSocialSubsystem>())Social->Cancel(PC,TEXT("An administrator updated your account restrictions."));}
  if(Plan.Command==TEXT("freeze")||Plan.Command==TEXT("unfreeze")||Plan.Command==TEXT("blocktrade"))PC->ClientNotice(TEXT("The host updated your account's gameplay/trading restrictions."));
  if(Plan.Command==TEXT("ban")||Plan.Command==TEXT("lockaccount")||Plan.Command==TEXT("resetpassword"))PC->DisconnectForAdministration(TEXT("The local host updated your account access. Reconnect only when permitted."));
 }
}
bool UNXTAdminSubsystem::Apply(FNXTAdminPlan& Plan,FString& Result)
{
 const FString& Name=Plan.Command;auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();auto* Game=GetGameInstance()->GetSubsystem<UNXTGameplay>();const FString Target=Plan.Targets.IsEmpty()?FString():Plan.Targets[0].User;
 const TSet<FString> ReadOnly={TEXT("help"),TEXT("serverinfo"),TEXT("who"),TEXT("online"),TEXT("version"),TEXT("uptime"),TEXT("time"),TEXT("playerinfo"),TEXT("where"),TEXT("team"),TEXT("collection"),TEXT("pokemoninfo"),TEXT("bag"),TEXT("money"),TEXT("species"),TEXT("items"),TEXT("moves"),TEXT("maps"),TEXT("iteminfo"),TEXT("economy"),TEXT("tradehistory"),TEXT("warnings"),TEXT("history"),TEXT("connections"),TEXT("ipinfo"),TEXT("logs")};
 if(ReadOnly.Contains(Name)){Result=FString::Join(Plan.Lines,TEXT("\n"));return true;}
 // A bounded pre-operation record must be durable before side effects. Account
 // changes additionally include their success audit inside the account journal.
 if(!WriteAudit(Name,Target,TEXT("validated"),Join(Plan.Arguments),Result))return false;
 FString Extra,Error;
 if(Name==TEXT("resetpassword"))
 {const auto& V=Plan.Targets[0];FString Password;if(!Store->AdminResetPassword(V.User,V.Generation,V.Revision,Password,Error)){Result=Error;return false;}Extra=TEXT("\nNEW PASSWORD for ")+V.User+TEXT(" (shown once; do not share this output): ")+Password;Wipe(Password);PublishChanges(Plan);}
 else if(Name==TEXT("createaccount"))
 {const auto& C=Plan.Changes[0];FString Password;if(!Store->AdminCreateAccount(C.User,C.Profile,Password,Error)){Result=Error;return false;}Extra=TEXT("\nNEW PASSWORD for ")+C.User+TEXT(" (shown once; do not share this output): ")+Password;Wipe(Password);}
 else if(Name==TEXT("testbattle"))
 {
  const auto& V=Plan.Targets[0];auto* PC=FindPlayer(V.SessionId);if(!PC||PC->IsGameplayBusy()){Result=TEXT("The selected live session is no longer idle.");return false;}
  FNXTProfile Enemy=Plan.Changes[0].Profile;Enemy.DisplayName=TEXT("Console test ")+FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8);Enemy.Bag.Empty();const FString Key=TEXT("nxt-admin-")+FGuid::NewGuid().ToString(EGuidFormats::Digits);
  if(!Game->CreateDuel(V.Profile,Enemy,Key,Error)){Result=Error;return false;}FNXTAdminTestBattle T;T.Player=PC;T.Key=Key;T.Deadline=FPlatformTime::Seconds()+FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f);TestBattles.Add(V.SessionId,T);PC->SetSocialLock(true);
  FNXTProfile A,B;FNXTBattleView VA,VB;bool Resolved=false;if(!Game->SubmitDuelAction(Key,-1,TEXT("view"),TEXT(""),A,B,VA,VB,Resolved,Error)){EndTest(V.SessionId,FString());Result=Error;return false;}PC->SetDuelView(A,VA);
 }
 else if(Name==TEXT("win")||Name==TEXT("lose")||Name==TEXT("endbattle"))EndTest(Plan.Targets[0].SessionId,Name==TEXT("win")?TEXT("won"):Name==TEXT("lose")?TEXT("lost"):FString());
 else if(Name==TEXT("kick")){auto* PC=FindPlayer(Plan.Targets[0].SessionId);if(!PC){Result=TEXT("The previewed session ended. No replacement session was disconnected.");return false;}PC->DisconnectForAdministration(Join(Plan.Arguments,1).IsEmpty()?TEXT("Disconnected by the local administrator."):Join(Plan.Arguments,1));}
 else if(Name==TEXT("tradecancel")){if(auto* PC=FindPlayer(Plan.Targets[0].SessionId)){auto* Social=GetWorld()->GetSubsystem<UNXTSocialSubsystem>();if(Social)Social->CancelTrade(PC,TEXT("The local administrator cancelled this invitation/trade."));}}
 else if(Name==TEXT("reloadconfig"))
 {UNXTSettings* Candidate=nullptr;if(!ReloadCandidate(this,Candidate,Error)){Result=Error;return false;}auto* Current=GetMutableDefault<UNXTSettings>();Current->bAdminConsoleEnabled=Candidate->bAdminConsoleEnabled;Current->bAllowDeveloperCommands=Candidate->bAllowDeveloperCommands;Current->AdminConfirmationSeconds=Candidate->AdminConfirmationSeconds;Current->DisabledAdminCommands=Candidate->DisabledAdminCommands;Current->bAllowRegistration=Candidate->bAllowRegistration;Pending.Empty();}
 else if(Name==TEXT("shutdown")||Name==TEXT("restart")){ShutdownAt=FPlatformTime::Seconds()+(Plan.Arguments.IsEmpty()?0:FCString::Atoi(*Plan.Arguments[0]));bRestart=Name==TEXT("restart");}
 else if(Name==TEXT("cancelshutdown")){ShutdownAt=-1;bRestart=false;}
 else if(Name==TEXT("gc")){CollectGarbage(RF_NoFlags);Plan.Lines={TEXT("Unreal garbage collection requested. This does not promise an operating-system memory reduction.")};}
 else if(Name==TEXT("memory")){const auto M=FPlatformMemory::GetStats();Plan.Lines={FString::Printf(TEXT("Physical used %llu bytes | peak %llu | virtual used %llu | available physical %llu"),uint64(M.UsedPhysical),uint64(M.PeakUsedPhysical),uint64(M.UsedVirtual),uint64(M.AvailablePhysical))};}
 else if(Name==TEXT("threads"))
 {
  Plan.Lines.Empty();
#if PLATFORM_WINDOWS
  HANDLE Snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(Snapshot==INVALID_HANDLE_VALUE){Result=TEXT("Windows thread enumeration failed.");return false;}THREADENTRY32 Entry{};Entry.dwSize=sizeof(Entry);if(Thread32First(Snapshot,&Entry))do{if(Entry.th32OwnerProcessID==GetCurrentProcessId())Plan.Lines.Add(FString::Printf(TEXT("Thread %lu | base priority %ld"),Entry.th32ThreadID,Entry.tpBasePri));Entry.dwSize=sizeof(Entry);}while(Thread32Next(Snapshot,&Entry));CloseHandle(Snapshot);
#else
  Result=TEXT("Thread enumeration is implemented for the target Windows host only.");return false;
#endif
 }
 else if(!Plan.Changes.IsEmpty())
 {if(!Store->AdminCommitAccounts(Plan.Changes,Error)){Result=Error;return false;}PublishChanges(Plan);if(!Error.IsEmpty())Extra+=TEXT("\nCommitted; account recovery remains pending: ")+Error;}
 Result=TEXT("OK: ")+FString::Join(Plan.Lines,TEXT("\n"))+Extra;
 FString AuditError;if(!WriteAudit(Name,Target,TEXT("committed"),Join(Plan.Arguments),AuditError))Result+=TEXT("\nOperation committed, but the local console ledger could not update. Do not repeat the operation. ")+AuditError;
 return true;
}

bool UNXTAdminSubsystem::IsTestBattle(const ANXTPlayerController* Player) const
{return Player&&TestBattles.Contains(Player->GetAccountSessionId());}
void UNXTAdminSubsystem::EndTest(const FString& SessionId,const FString& Result)
{
 const auto* Found=TestBattles.Find(SessionId);if(!Found)return;const auto T=*Found;TestBattles.Remove(SessionId);auto* Game=GetGameInstance()->GetSubsystem<UNXTGameplay>();
 if(auto* PC=T.Player.Get();PC&&PC->HasAuthority())
 {
  if(!Result.IsEmpty())
  {FNXTProfile A,B;FNXTBattleView VA,VB;bool Resolved=false;FString Error;const int32 ConcedingSide=Result==TEXT("won")?1:0;if(Game->SubmitDuelAction(T.Key,ConcedingSide,TEXT("run"),TEXT(""),A,B,VA,VB,Resolved,Error))PC->SetDuelView(A,VA);}
  PC->SetSocialLock(false);PC->RestoreAfterDuel(Result);PC->ClientNotice(TEXT("Console test duel ended. Your real progression is unchanged."));
 }
 Game->CancelDuel(T.Key);
}
void UNXTAdminSubsystem::CancelTestBattle(ANXTPlayerController* Player)
{if(Player)EndTest(Player->GetAccountSessionId(),FString());}
bool UNXTAdminSubsystem::HandleTestAction(ANXTPlayerController* Player,const FString& Action,const FString& Argument)
{
 if(!Player||!Player->HasAuthority())return false;auto* T=TestBattles.Find(Player->GetAccountSessionId());if(!T)return false;
 auto* Game=GetGameInstance()->GetSubsystem<UNXTGameplay>();FNXTProfile A,B;FNXTBattleView VA,VB;bool Resolved=false;FString Error;
 if(!Game->SubmitDuelAction(T->Key,0,Action,Argument,A,B,VA,VB,Resolved,Error)){Player->ClientNotice(Error);return true;}
 if(!Resolved&&VA.bWaiting&&!VB.bWaiting){const FString Slot=VB.UsableMoves.IsEmpty()?TEXT("struggle"):FString::FromInt(VB.UsableMoves[0]);if(!Game->SubmitDuelAction(T->Key,1,TEXT("move"),Slot,A,B,VA,VB,Resolved,Error)){Player->ClientNotice(Error);return true;}}
 Player->SetDuelView(A,VA);if(Resolved){const FString Session=Player->GetAccountSessionId(),Key=T->Key;TestBattles.Remove(Session);Game->CancelDuel(Key);Player->SetSocialLock(false);Player->RestoreAfterDuel(VA.Result);Player->ClientNotice(TEXT("Console test duel completed. No rewards or real party changes were applied."));}
 else T->Deadline=FPlatformTime::Seconds()+FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f);return true;
}
bool UNXTAdminSubsystem::Tick(float)
{
 if(!GetWorld()||GetWorld()->GetNetMode()==NM_Client)return true;const double Now=FPlatformTime::Seconds();TArray<FString> Ended;for(const auto& Pair:TestBattles)if(!Pair.Value.Player.IsValid()||!Pair.Value.Player->HasLiveAccount()||Now>=Pair.Value.Deadline)Ended.Add(Pair.Key);for(const auto& Key:Ended)EndTest(Key,FString());
 if(ShutdownAt>=0&&Now>=ShutdownAt)
 {
  ShutdownAt=-1;auto* Store=GetGameInstance()->GetSubsystem<UNXTAccountStore>();auto* Rivals=GetWorld()->GetSubsystem<UNXTRivalSubsystem>();
  TArray<TWeakObjectPtr<ANXTPlayerController>> Players;for(FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)if(auto* PC=Cast<ANXTPlayerController>(It->Get()))Players.Add(PC);
  auto BlockShutdown=[&](const FString& Reason)
  {
   const FString Message=TEXT("Host saves failed, so shutdown was cancelled. Sessions and the world remain active. ")+Reason;
   FString AuditError;WriteAudit(bRestart?TEXT("restart"):TEXT("shutdown"),TEXT(""),TEXT("blocked"),Message,AuditError);
   for(const auto& Weak:Players)if(auto* PC=Weak.Get())PC->ClientNotice(Message);
  };
  // Capture authoritative adventure profiles while sessions remain intact.
  // Failed saves must never destroy the world that owns unsaved rival state.
  for(const auto& Weak:Players)if(auto* PC=Weak.Get()){FString Error;if(!PC->PrepareAccountCheckpoint(Error)){BlockShutdown(TEXT("Account checkpoint failed: ")+Error);return true;}}
  Store->FlushPendingSaves();
  if(Store->HasPendingTradeRecovery()||!Store->GetLastPersistenceError().IsEmpty()){BlockShutdown(TEXT("Final account save could not be confirmed. ")+Store->GetLastPersistenceError());return true;}
  FString RivalError;if(Rivals&&!Rivals->FlushForShutdown(RivalError)){BlockShutdown(TEXT("Final rival save could not be confirmed. ")+RivalError);return true;}
  // Both checkpoints are durable. Only ephemeral session cleanup follows;
  // it deliberately skips redundant profile writes before normal teardown.
  if(auto* Hooks=GetWorld()->GetSubsystem<UNXTExtensionSubsystem>())Hooks->BeginShutdownNotifications();
  for(const auto& Weak:Players)if(auto* PC=Weak.Get())PC->CloseAccountAfterCheckpoint();
  FPlatformMisc::RequestExitWithStatus(false,bRestart?75:0,TEXT("PokemonNXTAdmin"));
 }
 return true;
}
