#include "NXTSocialSubsystem.h"
#include "NXTPlayerController.h"
#include "NXTGameplay.h"
#include "NXTFieldGameplay.h"
#include "NXTAccountStore.h"
#include "NXTAuthCrypto.h"
#include "NXTSettings.h"
#include "NXTWorldData.h"
#include "NXTGameMode.h"
#include "NXTExtensionSubsystem.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
namespace
{
 FString Encode(const TSharedRef<FJsonObject>& O){FString S;FJsonSerializer::Serialize(O,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&S));return S;}
 bool Number(const FString& S,int32 Max,int32& Out){if(S.IsEmpty()||S.Len()>9)return false;for(TCHAR C:S)if(C<'0'||C>'9')return false;Out=FCString::Atoi(*S);return Out>=0&&Out<=Max;}
 TSharedRef<FJsonObject> Msg(const FString& Type){auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("type"),Type);return O;}
 void PublishDuelResult(UWorld* World,ANXTPlayerController* A,ANXTPlayerController* B,const FNXTBattleView& Result)
 {
  if(!World||!IsValid(A)||!IsValid(B))return;
  if(auto* Hooks=World->GetSubsystem<UNXTExtensionSubsystem>())
  {
   FNXTExtensionEvent Event;Event.Type=ENXTExtensionEventType::BattleEnd;Event.PlayerName=A->GetServerProfile().DisplayName;Event.OtherPlayerName=B->GetServerProfile().DisplayName;
   Event.MapId=A->GetServerProfile().MapId;Event.Tile=A->GetServerProfile().Tile;Event.BattleKind=TEXT("pvp");Event.Outcome=Result.Result;Event.bWon=Result.WinnerSide==0;
   // PvP uses disposable teams and has no persistent reward or profile mutation.
   Event.bPersistenceConfirmed=false;Hooks->Publish(Event);
  }
 }
}
bool UNXTSocialSubsystem::Valid(ANXTPlayerController* PC)const{return IsValid(PC)&&PC->HasAuthority()&&PC->HasLiveAccount();}
bool UNXTSocialSubsystem::Near(ANXTPlayerController* A,ANXTPlayerController* B)const
{
 if(!Valid(A)||!Valid(B)||A==B)return false;const auto& P=A->GetServerProfile();const auto& Q=B->GetServerProfile();return P.MapId==Q.MapId&&FMath::Abs(P.Tile.X-Q.Tile.X)+FMath::Abs(P.Tile.Y-Q.Tile.Y)<=FMath::Clamp(GetDefault<UNXTSettings>()->InteractionDistance,1,32);
}
bool UNXTSocialSubsystem::IsTickable()const{return !IsTemplate()&&GetWorld()&&GetWorld()->GetNetMode()!=NM_Client&&GetWorld()->GetAuthGameMode<ANXTWorldGameMode>();}
TStatId UNXTSocialSubsystem::GetStatId()const{RETURN_QUICK_DECLARE_CYCLE_STAT(UNXTSocialSubsystem,STATGROUP_Tickables);}
void UNXTSocialSubsystem::RegisterPlayer(ANXTPlayerController* PC)
{
 if(!Valid(PC))return;Players.AddUnique(PC);for(const auto& S:GeneralChat)PC->ClientSocialState(S);for(const auto& S:TradeChat)PC->ClientSocialState(S);
}
void UNXTSocialSubsystem::RemovePlayer(ANXTPlayerController* PC)
{
 if(!PC)return;Cancel(PC,TEXT("The other trainer disconnected."));Players.Remove(PC);ChatTimes.Remove(PC->GetAccountSessionId());InviteTimes.Remove(PC->GetAccountSessionId());
}
void UNXTSocialSubsystem::SendChat(ANXTPlayerController* PC,const FString& Channel,const FString& Message)
{
 if(!Valid(PC)||(Channel!=TEXT("general")&&Channel!=TEXT("trade")))return;
 FString S=Message.TrimStartAndEnd();if(S.IsEmpty()||S.Len()>240)return;for(TCHAR C:S)if(C<32||C==127)return;
 double Now=FPlatformTime::Seconds();auto& Times=ChatTimes.FindOrAdd(PC->GetAccountSessionId());const double Window=FMath::Clamp(GetDefault<UNXTSettings>()->ChatWindowSeconds,1.f,60.f);Times.RemoveAll([Now,Window](double T){return Now-T>=Window;});if(Times.Num()>=FMath::Clamp(GetDefault<UNXTSettings>()->ChatMessagesPerWindow,1,20)){PC->ClientNotice(TEXT("Chat limit reached. Please wait a moment."));return;}Times.Add(Now);
 auto O=Msg(TEXT("chat"));O->SetStringField(TEXT("channel"),Channel);O->SetStringField(TEXT("name"),PC->GetServerProfile().DisplayName);O->SetStringField(TEXT("message"),S);const FString Payload=Encode(O);
 auto& History=Channel==TEXT("general")?GeneralChat:TradeChat;History.Add(Payload);if(History.Num()>30)History.RemoveAt(0,History.Num()-30);
 for(auto Weak:Players)if(Valid(Weak.Get()))Weak->ClientSocialState(Payload);
}
void UNXTSocialSubsystem::RequestRoster(ANXTPlayerController* PC)
{
 if(!Valid(PC))return;auto O=Msg(TEXT("roster"));TArray<TSharedPtr<FJsonValue>> Rows;
 for(auto Weak:Players)if(auto* Other=Weak.Get();Near(PC,Other)){auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("name"),Other->GetServerProfile().DisplayName);Row->SetBoolField(TEXT("busy"),Other->IsGameplayBusy());Rows.Add(MakeShared<FJsonValueObject>(Row));if(Rows.Num()>=100)break;}
 O->SetArrayField(TEXT("players"),Rows);PC->ClientSocialState(Encode(O));
}
void UNXTSocialSubsystem::Invite(ANXTPlayerController* PC,const FString& Kind,const FString& Name)
{
 if(!Valid(PC)||PC->IsGameplayBusy()||PC->IsGameplayFrozen()||Name.Len()>32||(Kind!=TEXT("trade")&&Kind!=TEXT("challenge")))return;const double Now=FPlatformTime::Seconds();
 if(Now<InviteTimes.FindRef(PC->GetAccountSessionId()))return;InviteTimes.Add(PC->GetAccountSessionId(),Now+2);
 ANXTPlayerController* Target=nullptr;for(auto Weak:Players)if(Weak.IsValid()&&Weak->GetServerProfile().DisplayName==Name){Target=Weak.Get();break;}
 if(!Near(PC,Target)||Target->IsGameplayBusy()){PC->ClientNotice(TEXT("Choose an available trainer nearby."));return;}
 if(Target->IsGameplayFrozen()||(Kind==TEXT("trade")&&(PC->IsTradingRestricted()||Target->IsTradingRestricted()))){PC->ClientNotice(TEXT("This interaction is restricted by the host."));return;}
 for(const auto& Pair:Invitations)if(Pair.Value.From==PC||Pair.Value.To==PC||Pair.Value.From==Target||Pair.Value.To==Target){PC->ClientNotice(TEXT("An invitation is already pending."));return;}
 FNXTInvitation V;V.Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);V.From=PC;V.To=Target;V.Kind=Kind;V.Deadline=Now+FMath::Clamp(GetDefault<UNXTSettings>()->InviteTimeoutSeconds,10.f,120.f);Invitations.Add(V.Id,V);
 auto O=Msg(TEXT("invite"));O->SetStringField(TEXT("id"),V.Id);O->SetStringField(TEXT("kind"),Kind);O->SetStringField(TEXT("name"),PC->GetServerProfile().DisplayName);Target->ClientSocialState(Encode(O));PC->ClientNotice(TEXT("Invitation sent."));
}
void UNXTSocialSubsystem::Reply(ANXTPlayerController* PC,const FString& Id,bool Accept)
{
 auto* Pending=Invitations.Find(Id);if(!Valid(PC)||!Pending||Pending->To!=PC)return;FNXTInvitation V=*Pending;Invitations.Remove(Id);auto* Other=V.From.Get();
 auto Clear=Msg(TEXT("invite_closed"));PC->ClientSocialState(Encode(Clear));
 if(!Accept){if(Valid(Other))Other->ClientNotice(TEXT("Invitation declined."));return;}
 if(V.Deadline<FPlatformTime::Seconds()||!Near(PC,Other)||PC->IsGameplayBusy()||Other->IsGameplayBusy()){PC->ClientNotice(TEXT("The invitation is no longer available."));return;}
 if(PC->IsGameplayFrozen()||Other->IsGameplayFrozen()||(V.Kind==TEXT("trade")&&(PC->IsTradingRestricted()||Other->IsTradingRestricted()))){PC->ClientNotice(TEXT("This interaction is restricted by the host."));return;}
 if(V.Kind==TEXT("trade")){FNXTExchange T;T.Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);T.A=Other;T.B=PC;T.Deadline=FPlatformTime::Seconds()+FMath::Clamp(GetDefault<UNXTSettings>()->TradeTimeoutSeconds,30.f,600.f);PC->SetSocialLock(true);Other->SetSocialLock(true);Exchanges.Add(T.Id,T);SendTrade(Exchanges[T.Id]);}
 else
 {
  FNXTDuelSession D;D.Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);D.A=Other;D.B=PC;D.Deadline=FPlatformTime::Seconds()+FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f);FString Error;
  auto* G=GetWorld()->GetGameInstance()->GetSubsystem<UNXTGameplay>();if(!G->CreateDuel(Other->GetServerProfile(),PC->GetServerProfile(),D.Id,Error)){PC->ClientNotice(Error);Other->ClientNotice(Error);return;}
  PC->SetSocialLock(true);Other->SetSocialLock(true);Duels.Add(D.Id,D);
  FNXTProfile PA,PB;FNXTBattleView VA,VB;bool Resolved=false;G->SubmitDuelAction(D.Id,-1,TEXT("view"),TEXT(""),PA,PB,VA,VB,Resolved,Error);Duels[D.Id].Turn=VA.Turn;Other->SetDuelView(PA,VA);PC->SetDuelView(PB,VB);
 }
}
FString UNXTSocialSubsystem::Digest(const FNXTExchange& T)const
{
 FString S=T.Id+TEXT("|")+FString::FromInt(T.Revision);for(int32 Side=0;Side<2;++Side){S+=TEXT("|")+FString::FromInt(T.Offers[Side].Money);TArray<FString> IDs=T.Offers[Side].Creatures;IDs.Sort();for(auto Id:IDs)S+=TEXT("|")+Id;TArray<FString> Keys;T.Offers[Side].Items.GetKeys(Keys);Keys.Sort();for(auto K:Keys)S+=TEXT("|")+K+TEXT(":")+FString::FromInt(T.Offers[Side].Items[K]);}return NXTAuthCrypto::SHA256Hex(S);
}
void UNXTSocialSubsystem::SendTrade(FNXTExchange& T)
{
 if(!Valid(T.A.Get())||!Valid(T.B.Get()))return;
 ANXTPlayerController* PCs[2]={T.A.Get(),T.B.Get()};for(int32 Side=0;Side<2;++Side)if(Valid(PCs[Side]))
 {
  auto O=Msg(TEXT("trade"));O->SetStringField(TEXT("id"),T.Id);O->SetStringField(TEXT("digest"),Digest(T));O->SetNumberField(TEXT("revision"),T.Revision);O->SetStringField(TEXT("other"),Valid(PCs[1-Side])?PCs[1-Side]->GetServerProfile().DisplayName:TEXT("Disconnected"));O->SetBoolField(TEXT("youReady"),T.Ready[Side]);O->SetBoolField(TEXT("otherReady"),T.Ready[1-Side]);O->SetBoolField(TEXT("youConfirmed"),T.Confirmed[Side]);
  TArray<TSharedPtr<FJsonValue>> Offers;
  for(int32 Owner=0;Owner<2;++Owner){auto F=MakeShared<FJsonObject>();F->SetNumberField(TEXT("money"),T.Offers[Owner].Money);F->SetBoolField(TEXT("you"),Owner==Side);TArray<TSharedPtr<FJsonValue>> Mons;const auto& Profile=PCs[Owner]->GetServerProfile();for(auto Id:T.Offers[Owner].Creatures){const FNXTCreature* C=Profile.Party.FindByPredicate([&](const auto& M){return M.Id==Id;});if(!C)C=Profile.Storage.FindByPredicate([&](const auto& M){return M.Id==Id;});if(C){auto M=MakeShared<FJsonObject>();M->SetStringField(TEXT("id"),Id);M->SetStringField(TEXT("species"),C->Species);M->SetStringField(TEXT("variety"),C->Variety);M->SetNumberField(TEXT("level"),C->Level);Mons.Add(MakeShared<FJsonValueObject>(M));}}F->SetArrayField(TEXT("pokemon"),Mons);auto Items=MakeShared<FJsonObject>();for(auto Pair:T.Offers[Owner].Items)Items->SetNumberField(Pair.Key,Pair.Value);F->SetObjectField(TEXT("items"),Items);Offers.Add(MakeShared<FJsonValueObject>(F));}
  O->SetArrayField(TEXT("offers"),Offers);PCs[Side]->ClientSocialState(Encode(O));
 }
}
bool UNXTSocialSubsystem::CheckOffer(const FNXTProfile& P,const FNXTTradeOffer& O,FString& Error)const
{
 Error=TEXT("The offer is no longer valid.");if(O.Creatures.Num()>6||O.Items.Num()>428||O.Money<0||O.Money>P.Money)return false;TSet<FString> IDs;
 for(auto Id:O.Creatures){if(IDs.Contains(Id))return false;IDs.Add(Id);if(!P.Party.ContainsByPredicate([&](const auto& M){return M.Id==Id;})&&!P.Storage.ContainsByPredicate([&](const auto& M){return M.Id==Id;}))return false;}
 auto* Data=GetWorld()->GetGameInstance()->GetSubsystem<UNXTWorldData>();auto Items=Data->Root->GetObjectField(TEXT("items"));for(auto Pair:O.Items){const TSharedPtr<FJsonObject>* I=nullptr;bool Tradable=true,Key=false;if(Pair.Value<1||Pair.Value>999||Pair.Value>P.Bag.FindRef(Pair.Key)||!Items->TryGetObjectField(Pair.Key,I))return false;(*I)->TryGetBoolField(TEXT("tradable"),Tradable);(*I)->TryGetBoolField(TEXT("keyItem"),Key);if(!Tradable||Key)return false;}
 return true;
}
bool UNXTSocialSubsystem::BuildExchange(FNXTExchange& T,FNXTProfile& A,FNXTProfile& B,FString& Error)
{
 if(!Valid(T.A.Get())||!Valid(T.B.Get())||T.A->IsTradingRestricted()||T.B->IsTradingRestricted()){Error=TEXT("Trading is restricted for one of these accounts.");return false;}
 if(!Near(T.A.Get(),T.B.Get())){Error=TEXT("Both trainers must remain nearby.");return false;}A=T.A->GetServerProfile();B=T.B->GetServerProfile();if(!CheckOffer(A,T.Offers[0],Error)||!CheckOffer(B,T.Offers[1],Error))return false;
 FNXTProfile* Profiles[2]={&A,&B};TArray<FNXTCreature> Out[2];TArray<FString> OutMail[2];int32 Vacancies[2]={0,0};
 // Remove outgoing mail from both detached snapshots before receiving any notes.
 for(int32 S=0;S<2;++S)for(auto Pair:T.Offers[S].Items){int32 Remaining=Pair.Value;auto& Archive=Profiles[S]->MailArchive;for(int32 I=0;I<Archive.Num()&&Remaining>0;){if(Archive[I].StartsWith(Pair.Key+TEXT("|"))){OutMail[S].Add(Archive[I]);Archive.RemoveAt(I);--Remaining;}else ++I;}}
 for(int32 S=0;S<2;++S){auto& P=*Profiles[S];const auto& IDs=T.Offers[S].Creatures;for(const auto& C:P.Party)if(IDs.Contains(C.Id)){Out[S].Add(C);++Vacancies[S];}for(const auto& C:P.Storage)if(IDs.Contains(C.Id))Out[S].Add(C);P.Party.RemoveAll([&](const auto& C){return IDs.Contains(C.Id);});P.Storage.RemoveAll([&](const auto& C){return IDs.Contains(C.Id);});}
 auto* Gameplay=GetWorld()->GetGameInstance()->GetSubsystem<UNXTGameplay>();for(int32 S=0;S<2;++S)
 {
  auto& P=*Profiles[S];for(auto C:Out[1-S]){Gameplay->MarkTraded(C);if(Vacancies[S]>0){P.Party.Add(C);--Vacancies[S];}else P.Storage.Add(C);}
  if(P.Party.IsEmpty()||!P.Party.ContainsByPredicate([](const auto& C){return C.HP>0;})||P.Storage.Num()>FMath::Clamp(GetDefault<UNXTSettings>()->StorageCapacity,6,1000)){Error=TEXT("Both trainers must retain a healthy party and enough storage space.");return false;}
  int64 Money=int64(P.Money)-T.Offers[S].Money+T.Offers[1-S].Money;if(Money<0||Money>999999999){Error=TEXT("The exchange exceeds a money limit.");return false;}P.Money=int32(Money);
  for(auto Pair:T.Offers[S].Items)P.Bag.FindOrAdd(Pair.Key)-=Pair.Value;for(auto Pair:T.Offers[1-S].Items){int32& Count=P.Bag.FindOrAdd(Pair.Key);if(Count+Pair.Value>999){Error=TEXT("The exchange exceeds an item stack limit.");return false;}Count+=Pair.Value;}
  if(P.MailArchive.Num()+OutMail[1-S].Num()>1024){Error=TEXT("The receiving mail box is full.");return false;}P.MailArchive.Append(OutMail[1-S]);
  auto* Field=GetWorld()->GetGameInstance()->GetSubsystem<UNXTFieldGameplay>();if(!Field->ValidateLiveSurf(P,Error))return false;Field->RefreshProfile(P);
 }
 TSet<FString> IDs;for(auto* P:Profiles){for(const auto& C:P->Party){if(IDs.Contains(C.Id)){Error=TEXT("Duplicate creature ownership detected.");return false;}IDs.Add(C.Id);}for(const auto& C:P->Storage){if(IDs.Contains(C.Id)){Error=TEXT("Duplicate creature ownership detected.");return false;}IDs.Add(C.Id);}}
 return true;
}
void UNXTSocialSubsystem::TradeAction(ANXTPlayerController* PC,const FString& Id,int32 Revision,const FString& Action,const FString& Arg,const FString& ReceivedDigest)
{
 if(!Valid(PC)||Id.Len()>64||Arg.Len()>192||Action.Len()>20||ReceivedDigest.Len()>64)return;auto* T=Exchanges.Find(Id);if(!T||(T->A!=PC&&T->B!=PC))return;if(Action==TEXT("cancel")){Cancel(PC,TEXT("Exchange cancelled. Nothing was transferred."));return;}
 if(!Valid(T->A.Get())||!Valid(T->B.Get())||T->A->IsTradingRestricted()||T->B->IsTradingRestricted()){Cancel(PC,TEXT("Trading was restricted by the host. Nothing was transferred."));return;}
 if(T->Revision!=Revision){PC->ClientNotice(TEXT("The offer changed. Review it again."));SendTrade(*T);return;}int32 Side=T->A==PC?0:1;FString Error;
 if(Action==TEXT("lock")){if(!CheckOffer(PC->GetServerProfile(),T->Offers[Side],Error)){PC->ClientNotice(Error);return;}T->Ready[Side]=true;}
 else if(Action==TEXT("confirm"))
 {
  if(!T->Ready[0]||!T->Ready[1]||Digest(*T)!=ReceivedDigest){PC->ClientNotice(TEXT("Both trainers must lock and confirm the same offer."));return;}T->Confirmed[Side]=true;
  if(T->Confirmed[0]&&T->Confirmed[1]){FNXTProfile A,B;if(!BuildExchange(*T,A,B,Error)){T->Confirmed[0]=T->Confirmed[1]=false;PC->ClientNotice(Error);SendTrade(*T);return;}
   auto* Store=GetWorld()->GetGameInstance()->GetSubsystem<UNXTAccountStore>();if(!Store->CommitProfilesAtomically(T->A->GetAccountSessionId(),A,T->B->GetAccountSessionId(),B,Error)){T->Confirmed[0]=T->Confirmed[1]=false;PC->ClientNotice(Error);SendTrade(*T);return;}
   auto* PA=T->A.Get();auto* PB=T->B.Get();const FString TradeId=T->Id;PA->ApplyCommittedProfile(A);PB->ApplyCommittedProfile(B);PA->SetSocialLock(false);PB->SetSocialLock(false);Exchanges.Remove(TradeId);auto O=Msg(TEXT("trade_closed"));O->SetStringField(TEXT("message"),Error.IsEmpty()?TEXT("Exchange completed and saved for both trainers."):Error);PA->ClientSocialState(Encode(O));PB->ClientSocialState(Encode(O));
   if(auto* Hooks=GetWorld()->GetSubsystem<UNXTExtensionSubsystem>()){FNXTExtensionEvent Event;Event.Type=ENXTExtensionEventType::TradeComplete;Event.PlayerName=A.DisplayName;Event.OtherPlayerName=B.DisplayName;Event.MapId=A.MapId;Event.Tile=A.Tile;Event.bPersistenceConfirmed=true;Hooks->Publish(Event);}return;}
 }
 else
 {
  FNXTTradeOffer Candidate=T->Offers[Side];TArray<FString> Args;Arg.ParseIntoArray(Args,TEXT(":"),false);int32 Count=0;
  if(Action==TEXT("pokemon")){if(Candidate.Creatures.Contains(Arg))Candidate.Creatures.Remove(Arg);else Candidate.Creatures.Add(Arg);}
  else if(Action==TEXT("money")){if(!Number(Arg,999999999,Count))return;Candidate.Money=Count;}
  else if(Action==TEXT("item")){if(Args.Num()!=2||!Number(Args[1],999,Count))return;if(Count)Candidate.Items.Add(Args[0],Count);else Candidate.Items.Remove(Args[0]);}
  else return;
  if(!CheckOffer(PC->GetServerProfile(),Candidate,Error)){PC->ClientNotice(Error);return;}T->Offers[Side]=MoveTemp(Candidate);++T->Revision;T->Ready[0]=T->Ready[1]=T->Confirmed[0]=T->Confirmed[1]=false;
 }
 T->Deadline=FPlatformTime::Seconds()+FMath::Clamp(GetDefault<UNXTSettings>()->TradeTimeoutSeconds,30.f,600.f);SendTrade(*T);
}
bool UNXTSocialSubsystem::DuelAction(ANXTPlayerController* PC,const FString& Action,const FString& Arg)
{
 for(auto& Pair:Duels){auto& D=Pair.Value;if(D.A!=PC&&D.B!=PC)continue;int32 Side=D.A==PC?0:1;FNXTProfile A,B;FNXTBattleView VA,VB;bool Resolved=false;FString Error;
  auto* G=GetWorld()->GetGameInstance()->GetSubsystem<UNXTGameplay>();if(!G->SubmitDuelAction(D.Id,Side,Action,Arg,A,B,VA,VB,Resolved,Error)){PC->ClientNotice(Error);return true;}
  if(Valid(D.A.Get()))D.A->SetDuelView(A,VA);if(Valid(D.B.Get()))D.B->SetDuelView(B,VB);
  if(VA.Turn!=D.Turn){D.Turn=VA.Turn;D.Deadline=FPlatformTime::Seconds()+FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f);}
  if(Resolved){auto* PA=D.A.Get();auto* PB=D.B.Get();const FString Key=D.Id;G->CancelDuel(Key);Duels.Remove(Key);if(Valid(PA)){PA->SetSocialLock(false);PA->RestoreAfterDuel(VA.Result);}if(Valid(PB)){PB->SetSocialLock(false);PB->RestoreAfterDuel(VB.Result);}PublishDuelResult(GetWorld(),PA,PB,VA);}return true;}
 return false;
}
void UNXTSocialSubsystem::ResendDuelView(ANXTPlayerController* PC)
{
 if(!Valid(PC))return;
 for(const auto& Pair:Duels)
 {
  const auto& D=Pair.Value;if(D.A!=PC&&D.B!=PC)continue;
  FNXTProfile A,B;FNXTBattleView VA,VB;bool Resolved=false;FString Error;
  if(GetWorld()->GetGameInstance()->GetSubsystem<UNXTGameplay>()->SubmitDuelAction(D.Id,-1,TEXT("view"),TEXT(""),A,B,VA,VB,Resolved,Error))
  {if(D.A==PC)PC->SetDuelView(A,VA);else PC->SetDuelView(B,VB);}
  return;
 }
}
void UNXTSocialSubsystem::CancelTrade(ANXTPlayerController* PC,const FString& Reason)
{
 if(!PC)return;
 TArray<FString> Keys;for(const auto& Pair:Invitations)if(Pair.Value.Kind==TEXT("trade")&&(Pair.Value.From==PC||Pair.Value.To==PC))Keys.Add(Pair.Key);
 for(const auto& Key:Keys){const auto V=Invitations[Key];if(Valid(V.To.Get()))V.To->ClientSocialState(Encode(Msg(TEXT("invite_closed"))));Invitations.Remove(Key);}Keys.Reset();
 for(const auto& Pair:Exchanges)if(Pair.Value.A==PC||Pair.Value.B==PC)Keys.Add(Pair.Key);
 for(const auto& Key:Keys){const auto T=Exchanges[Key];for(auto W:{T.A,T.B})if(Valid(W.Get())){W->SetSocialLock(false);auto O=Msg(TEXT("trade_closed"));O->SetStringField(TEXT("message"),Reason);W->ClientSocialState(Encode(O));}Exchanges.Remove(Key);}
}
void UNXTSocialSubsystem::Cancel(ANXTPlayerController* PC,const FString& Reason)
{
 TArray<FString> Keys;for(const auto& Pair:Invitations)if(Pair.Value.From==PC||Pair.Value.To==PC)Keys.Add(Pair.Key);for(auto K:Keys){auto V=Invitations[K];auto O=Msg(TEXT("invite_closed"));if(Valid(V.To.Get()))V.To->ClientSocialState(Encode(O));Invitations.Remove(K);}Keys.Reset();
 for(const auto& Pair:Exchanges)if(Pair.Value.A==PC||Pair.Value.B==PC)Keys.Add(Pair.Key);for(auto K:Keys){auto T=Exchanges[K];for(auto W:{T.A,T.B})if(Valid(W.Get())){W->SetSocialLock(false);auto O=Msg(TEXT("trade_closed"));O->SetStringField(TEXT("message"),Reason);W->ClientSocialState(Encode(O));}Exchanges.Remove(K);}Keys.Reset();
 for(const auto& Pair:Duels)if(Pair.Value.A==PC||Pair.Value.B==PC)Keys.Add(Pair.Key);for(auto K:Keys){auto D=Duels[K];GetWorld()->GetGameInstance()->GetSubsystem<UNXTGameplay>()->CancelDuel(K);for(auto W:{D.A,D.B})if(Valid(W.Get())){W->SetSocialLock(false);W->RestoreAfterDuel();W->ClientNotice(Reason);}Duels.Remove(K);}
}
void UNXTSocialSubsystem::Tick(float)
{
 const double Now=FPlatformTime::Seconds();if(Now<NextSweep)return;NextSweep=Now+1;Players.RemoveAll([](auto P){return !P.IsValid();});
 TArray<TWeakObjectPtr<ANXTPlayerController>> Expired;for(const auto& Pair:Invitations)if(Pair.Value.Deadline<Now)Expired.Add(Pair.Value.To);for(const auto& Pair:Exchanges)if(Pair.Value.Deadline<Now)Expired.Add(Pair.Value.A);for(auto P:Expired)if(P.IsValid())Cancel(P.Get(),TEXT("The invitation, trade or duel timed out."));
 TArray<FString> TimedDuels;for(const auto& Pair:Duels)if(Pair.Value.Deadline<Now)TimedDuels.Add(Pair.Key);
 for(const auto& Key:TimedDuels)
 {
  auto* D=Duels.Find(Key);if(!D)continue;auto* PA=D->A.Get();auto* PB=D->B.Get();if(!Valid(PA)||!Valid(PB)){if(PA)Cancel(PA,TEXT("The other trainer disconnected."));else if(PB)Cancel(PB,TEXT("The other trainer disconnected."));continue;}
  FNXTProfile A,B;FNXTBattleView VA,VB;bool Resolved=false;FString Error;auto* G=GetWorld()->GetGameInstance()->GetSubsystem<UNXTGameplay>();
  if(!G->TimeoutDuel(Key,A,B,VA,VB,Resolved,Error)){Cancel(PA,Error);continue;}PA->SetDuelView(A,VA);PB->SetDuelView(B,VB);
  if(Resolved){G->CancelDuel(Key);Duels.Remove(Key);PA->SetSocialLock(false);PB->SetSocialLock(false);PA->RestoreAfterDuel(VA.Result);PB->RestoreAfterDuel(VB.Result);PublishDuelResult(GetWorld(),PA,PB,VA);}else D->Deadline=Now+FMath::Clamp(GetDefault<UNXTSettings>()->BattleTurnSeconds,15.f,600.f);
 }

}
void UNXTSocialSubsystem::Deinitialize(){auto Copy=Players;for(auto P:Copy)if(P.IsValid())Cancel(P.Get(),TEXT("The host is closing."));Players.Reset();Super::Deinitialize();}
