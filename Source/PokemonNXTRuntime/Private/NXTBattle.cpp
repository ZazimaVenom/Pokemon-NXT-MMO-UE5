#include "NXTGameplay.h"
#include "NXTWorldData.h"
#include "NXTFieldGameplay.h"
#include "NXTSettings.h"
#include "NXTGameplayMath.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Misc/DateTime.h"
#include "HAL/PlatformTime.h"
#include <algorithm>

namespace NXTB
{
using J=TSharedPtr<FJsonObject>;
std::string S(const FString& V){return TCHAR_TO_UTF8(*V);}
FString U(const std::string& V){return UTF8_TO_TCHAR(V.c_str());}
J O(const J& V,const FString& K){const J* P=nullptr;return V&&V->TryGetObjectField(K,P)?*P:nullptr;}
FString T(const J& V,const FString& K,const FString& D=FString()){FString X;return V&&V->TryGetStringField(K,X)?X:D;}
int32 N(const J& V,const FString& K,int32 D=0){double X;return V&&V->TryGetNumberField(K,X)?static_cast<int32>(X):D;}
const TArray<TSharedPtr<FJsonValue>>& A(const J& V,const FString& K){static const TArray<TSharedPtr<FJsonValue>> Empty;const TArray<TSharedPtr<FJsonValue>>* P=nullptr;return V&&V->TryGetArrayField(K,P)?*P:Empty;}
bool Index(const FString& V,int32& I,int32 Max){if(V.IsEmpty()||V.Len()>8)return false;for(TCHAR C:V)if(C<'0'||C>'9')return false;I=FCString::Atoi(*V);return I<=Max;}
void Rule(const J& V,NXTNative::Rule& R,const std::string& Prefix="")
{
 if(!V)return;
 for(const auto& E:V->Values)
 {
  const auto K=Prefix+S(FString(*E.Key));const auto P=E.Value;
  if(P->Type==EJson::Number)R.numbers[K]=P->AsNumber();
  else if(P->Type==EJson::Boolean)R.numbers[K]=P->AsBool()?1.:0.;
  else if(P->Type==EJson::String)R.text[K]=S(P->AsString());
  else if(P->Type==EJson::Array){const auto& Values=P->AsArray();if(Values.Num()==2&&Values[0]->Type==EJson::Number&&Values[1]->Type==EJson::Number)R.ratios[K]={{static_cast<int>(Values[0]->AsNumber()),static_cast<int>(Values[1]->AsNumber())}};else for(const auto& Q:Values)if(Q->Type==EJson::String)R.lists[K].push_back(S(Q->AsString()));}
  else if(P->Type==EJson::Object)Rule(P->AsObject(),R,K+":");
 }
}
int32 Tile(const J& M,FIntPoint P,const FString& Key){int32 W=N(M,TEXT("width")),H=N(M,TEXT("height"));const auto& V=A(M,Key);int32 I=P.Y*W+P.X;return P.X>=0&&P.Y>=0&&P.X<W&&P.Y<H&&V.IsValidIndex(I)?static_cast<int32>(V[I]->AsNumber()):-1;}
FString Terrain(const FNXTProfile& P,const J& M,bool Safari)
{
 if(Safari)return TEXT("safari");int32 Type=N(M,TEXT("mapType"));if(Type==5)return TEXT("underwater");
 switch(Tile(M,P.Tile,TEXT("behavior"))){case 2:case 0xD1:return TEXT("grass");case 8:case 0x2B:return TEXT("cave");case 0x0C:return TEXT("mountain");case 0x10:return TEXT("pond");case 0x11:case 0x12:case 0x13:case 0x15:case 0x16:case 0x17:case 0x1A:case 0x1B:return TEXT("water");case 0x19:case 0x22:return TEXT("underwater");case 0x21:return TEXT("sand");default:break;}
 if(P.bSurf)return TEXT("water");const FString Name=T(M,TEXT("name")).ToLower();
 if(Type==4)return TEXT("cave");for(const TCHAR* Part:{TEXT("cave"),TEXT("tunnel"),TEXT("cavern"),TEXT("mt. moon"),TEXT("victory road"),TEXT("ice path"),TEXT("whirl islands"),TEXT("slowpoke well")})if(Name.Contains(Part))return TEXT("cave");
 for(const TCHAR* Part:{TEXT("mountain"),TEXT("mt. silver"),TEXT("mt. ember")})if(Name.Contains(Part))return TEXT("mountain");
 for(const TCHAR* Part:{TEXT("beach"),TEXT("desert"),TEXT("sand")})if(Name.Contains(Part))return TEXT("sand");
 if(Type==8||Type==9||Type==14)return TEXT("building");for(const TCHAR* Part:{TEXT("center"),TEXT("mart"),TEXT("gym"),TEXT("house"),TEXT("lab"),TEXT("tower"),TEXT("gate"),TEXT("building"),TEXT("department store"),TEXT("game corner"),TEXT("dojo"),TEXT("museum"),TEXT("school")})if(Name.Contains(Part))return TEXT("building");return TEXT("plain");
}
NXTNative::Action AI(NXTNative::Battle& E)
{
 NXTNative::Action Choice;
 if(E.safari){const int32 Factor=E.safariRock?FMath::Min(20,E.safariEscape*2):E.safariBait?FMath::Max(1,E.safariEscape/4):E.safariEscape;Choice.kind=E.rng.range(100)<Factor*5?"safari_flee":"safari_watch";}
 else{const auto Legal=E.Usable(1);Choice.slot=Legal.empty()?-1:Legal[E.rng.range(static_cast<int>(Legal.size()))];}
 return Choice;
}
}

bool UNXTGameplay::EnsureNativeData()
{
 if(bNativeDataReady)return true;if(!IsAuthority()||!Data()||!Data()->Root)return false;
 const auto Root=Data()->Root,SpeciesData=NXTB::O(Root,TEXT("species")),MoveData=NXTB::O(Root,TEXT("moves")),Items=NXTB::O(Root,TEXT("items"));if(!SpeciesData||!MoveData||!Items)return false;
 NativeDatabase={};NativeItemOrder.Empty();NativeHeldKeys.clear();NativeHeldIdentities.clear();
 for(const auto& E:SpeciesData->Values)
 {
  const auto V=E.Value->AsObject();NXTNative::Species Sp;Sp.name=NXTB::S(NXTB::T(V,TEXT("name")));const auto& Bases=NXTB::A(V,TEXT("baseStats"));if(Bases.Num()!=6)return false;for(int I=0;I<6;++I)Sp.base[I]=static_cast<int>(Bases[I]->AsNumber());Sp.types.clear();for(const auto& X:NXTB::A(V,TEXT("types")))Sp.types.push_back(static_cast<int>(X->AsNumber()));const auto& Ab=NXTB::A(V,TEXT("abilities"));for(int I=0;I<2;++I)Sp.abilities[I]=Ab.IsValidIndex(I)?static_cast<int>(Ab[I]->AsNumber()):0;
  Sp.catchRate=NXTB::N(V,TEXT("catchRate"),45);Sp.baseExperience=NXTB::N(V,TEXT("baseExperience"),50);Sp.growth=NXTB::N(V,TEXT("growth"));Sp.genderRatio=NXTB::N(V,TEXT("genderRatio"),255);Sp.friendship=NXTB::N(V,TEXT("baseFriendship"),70);Sp.weight=NXTB::N(V,TEXT("weightHectograms"),1000);Sp.safariFleeRate=NXTB::N(V,TEXT("safariFleeRate"));Sp.nationalDex=NXTB::N(V,TEXT("nationalDex"),NXTB::N(V,TEXT("dexNumber"),-1));NativeDatabase.species.emplace(NXTB::S(FString(*E.Key)),MoveTemp(Sp));
 }
 for(const auto& E:MoveData->Values)
 {
  const auto V=E.Value->AsObject();NXTNative::Move M;M.id=NXTB::N(V,TEXT("id"),FCString::Atoi(*E.Key));M.name=NXTB::S(NXTB::T(V,TEXT("name")));M.effect=NXTB::N(V,TEXT("effect"));M.power=NXTB::N(V,TEXT("power"));M.type=NXTB::N(V,TEXT("type"));M.accuracy=NXTB::N(V,TEXT("accuracy"),100);M.pp=NXTB::N(V,TEXT("pp"),1);M.chance=NXTB::N(V,TEXT("chance"));M.target=NXTB::N(V,TEXT("target"));M.priority=NXTB::N(V,TEXT("priority"));M.flags=NXTB::N(V,TEXT("flags"));M.category=NXTB::N(V,TEXT("category"));const auto Provenance=NXTB::O(V,TEXT("battleProvenance"));M.source=NXTB::S(NXTB::T(Provenance,TEXT("source")));M.sourceId=NXTB::N(Provenance,TEXT("sourceMoveId"),M.id);NativeDatabase.moves.emplace(M.id,MoveTemp(M));
 }
 for(const auto& E:Items->Values)
 {
  const auto V=E.Value->AsObject(),Mechanics=NXTB::O(V,TEXT("mechanics"));NativeItemOrder.Add(FString(*E.Key));NXTNative::Item I;I.key=NXTB::S(FString(*E.Key));I.name=NXTB::S(NXTB::T(V,TEXT("name")));NXTB::Rule(Mechanics,I.rule);double Capture;if(V->TryGetNumberField(TEXT("capture"),Capture)){I.rule.numbers["capture"]=Capture;I.rule.numbers["aiCapture"]=1;}if(V->HasField(TEXT("heal")))I.rule.numbers["aiHeal"]=1;
  FNXTCreature Holder;Holder.HeldItem=FString(*E.Key);Holder.HeldSource=NXTB::T(V,TEXT("source"),TEXT("johto"));Holder.HeldItemId=NXTB::N(V,TEXT("sourceId"));if(Holder.HeldItemId>0){const auto Identity=std::make_pair(NXTB::S(Holder.HeldSource),Holder.HeldItemId);NativeHeldKeys[Identity]=I.key;NativeHeldIdentities[I.key]=Identity;}NXTB::Rule(HeldRule(Holder),I.held);I.legacy=static_cast<int>(I.held.number("legacyCode"));if(Holder.HeldSource==TEXT("kanto")&&Holder.HeldItemId>=121&&Holder.HeldItemId<=132)I.held.numbers["mail"]=1.;NativeDatabase.items.emplace(I.key,MoveTemp(I));
 }
 bNativeDataReady=NativeDatabase.species.size()>0&&NativeDatabase.moves.count(165)>0;return bNativeDataReady;
}
std::pair<std::string,int> UNXTGameplay::HeldIdentity(const FNXTCreature& C) const
{
 const auto Known=NativeHeldIdentities.find(NXTB::S(C.HeldItem));
 const auto Source=!C.HeldSource.IsEmpty()?NXTB::S(C.HeldSource):Known!=NativeHeldIdentities.end()?Known->second.first:NXTB::S(NXTB::T(Species(C.Species),TEXT("source"),TEXT("kanto")));
 const int32 Id=C.HeldItemId>0?C.HeldItemId:Known!=NativeHeldIdentities.end()?Known->second.second:0;
 return {Source,Id};
}
NXTNative::Creature UNXTGameplay::ToNative(const FNXTCreature& C)
{
 NXTNative::Creature N;N.uid=NXTB::S(C.Id);N.species=NXTB::S(C.Species);N.variety=NXTB::S(C.Variety);N.status=NXTB::S(C.Status);N.captureBall=NXTB::S(C.CaptureBall);N.level=C.Level;N.hp=C.HP;N.sleep=C.SleepTurns;N.friendship=C.Friendship;N.nature=C.Nature;N.personality=static_cast<uint32>(C.Personality);N.abilitySlot=C.AbilitySlot;
 for(int I=0;I<6;++I){N.iv[I]=C.IVs.IsValidIndex(I)?C.IVs[I]:0;N.ev[I]=C.EVs.IsValidIndex(I)?C.EVs[I]:0;}for(int I=0;I<C.Moves.Num();++I)N.moves.push_back({C.Moves[I],C.PP.IsValidIndex(I)?C.PP[I]:0,C.PPUps.IsValidIndex(I)?C.PPUps[I]:0});
 const auto Identity=HeldIdentity(C);
 if(Identity.second>0)
 {
  const auto Key=NativeHeldKeys.find(Identity);
  if(Key!=NativeHeldKeys.end())N.held=Key->second;
  else
  {
   N.held="@"+Identity.first+":"+std::to_string(Identity.second);
   if(!NativeDatabase.items.count(N.held))
   {
    NXTNative::Item Item;Item.key=N.held;Item.name="Held item";NXTB::Rule(HeldRule(C),Item.held);
    if(Identity.first=="kanto"&&Identity.second>=121&&Identity.second<=132)Item.held.numbers["mail"]=1.;
    Item.legacy=static_cast<int>(Item.held.number("legacyCode"));NativeDatabase.items.emplace(Item.key,MoveTemp(Item));
   }
  }
 }
 return N;
}
void UNXTGameplay::FromNative(const NXTNative::Creature& N,FNXTCreature& C) const
{
 C.Id=NXTB::U(N.uid);C.Species=NXTB::U(N.species);C.Variety=NXTB::U(N.variety);C.Status=NXTB::U(N.status);C.CaptureBall=NXTB::U(N.captureBall);C.Level=N.level;C.HP=N.hp;C.SleepTurns=N.sleep;C.Friendship=N.friendship;C.Nature=N.nature;C.Personality=N.personality;C.AbilitySlot=N.abilitySlot;C.IVs.SetNum(6);C.EVs.SetNum(6);for(int I=0;I<6;++I){C.IVs[I]=N.iv[I];C.EVs[I]=N.ev[I];}C.MaxHP=CreatureStat(C,0);C.Moves.Empty();C.PP.Empty();C.PPUps.Empty();for(const auto& M:N.moves){C.Moves.Add(M.id);C.PP.Add(M.pp);C.PPUps.Add(M.ups);}
 const auto Previous=HeldIdentity(C);
 auto Identity=std::make_pair(std::string(),0);const auto Known=NativeHeldIdentities.find(N.held);
 if(Known!=NativeHeldIdentities.end())Identity=Known->second;
 else if(!N.held.empty()&&N.held.front()=='@')
 {
  FString Source,Id;if(NXTB::U(N.held).Mid(1).Split(TEXT(":"),&Source,&Id))Identity={NXTB::S(Source),FCString::Atoi(*Id)};
 }
 C.HeldItem.Empty();C.HeldSource=NXTB::U(Identity.first);C.HeldItemId=Identity.second;
 if(Identity.second>0){const auto Key=NativeHeldKeys.find(Identity);if(Key!=NativeHeldKeys.end())C.HeldItem=NXTB::U(Key->second);}
 // Canonicalizing an old raw source/id is not an item transfer; retain its mail.
 if(Previous!=Identity||Identity.second<=0)C.HeldMail.Empty();
}
void UNXTGameplay::NativeView(const NXTNative::Battle& E,int32 Side,FNXTBattleView& V) const
{
 V.bActive=!E.ended;V.bWild=E.kind=="wild";V.bSafari=E.safari;V.Kind=NXTB::U(E.kind);V.Turn=E.turn;V.WinnerSide=E.winner<0?-1:E.winner==Side?0:1;V.Result=!E.ended?TEXT(""):E.caught?TEXT("caught"):E.winner==Side?TEXT("won"):E.winner>=0?TEXT("lost"):TEXT("escaped");V.Weather=NXTB::U(E.Weather());V.ActivePartyIndex=E.active[Side];V.bWaiting=E.choices[Side].has_value();const auto& Active=E.Mon(Side);const auto& Foe=E.Mon(1-Side);const auto Types=E.Types(Active);const int FoeAbility=E.Ability(Foe);const bool Trapped=(Active.vol.str("trappedBy")==Foe.uid)||Active.vol.get("ingrain")||FoeAbility==23||(FoeAbility==42&&std::find(Types.begin(),Types.end(),8)!=Types.end())||(FoeAbility==71&&std::find(Types.begin(),Types.end(),2)==Types.end()&&E.Ability(Active)!=26);const auto Held=NativeDatabase.items.find(Active.held);V.bCanRun=E.kind!="trainer"&&(E.safari||!Trapped||E.Ability(Active)==50||(Held!=NativeDatabase.items.end()&&Held->second.held.number("alwaysRun")));const auto Orb=E.items[Side].find("teraorb");V.bCanTera=!E.ended&&!E.safari&&E.kind!="duel"&&!E.teraUsed[Side]&&Orb!=E.items[Side].end()&&Orb->second>0;V.UsableMoves.Empty();if(!E.safari)for(int I:E.Usable(Side))V.UsableMoves.Add(I);V.OpponentRemaining=0;for(const auto& C:E.rosters[1-Side])V.OpponentRemaining+=C.hp>0;const auto Balls=E.items[Side].find("fr_safariball");V.SafariBalls=Balls==E.items[Side].end()?0:Balls->second;
 auto Effective=[&](const NXTNative::Creature& C,FNXTCreature& Out){Out=FNXTCreature();FromNative(C,Out);if(!C.vol.species.empty())Out.Species=NXTB::U(C.vol.species);Out.Moves.Empty();Out.PP.Empty();Out.PPUps.Empty();for(auto M:E.Moves(C)){Out.Moves.Add(M.id);Out.PP.Add(M.pp);Out.PPUps.Add(M.ups);}Out.MaxHP=E.MaxHP(C);};Effective(E.Mon(Side),V.ActiveCreature);Effective(E.Mon(1-Side),V.Opponent);V.Party.Empty();for(const auto& C:E.rosters[Side]){FNXTCreature Member;Effective(C,Member);V.Party.Add(MoveTemp(Member));}
 V.BattleId=NXTB::U(E.battleId);V.AudioRevision=E.audioRevision;V.AudioEvents.Empty();
 for(const auto& A:E.audioEvents){FNXTBattleAudioEvent Q;Q.Sequence=A.sequence;Q.Side=A.side<0?-1:A.side==Side?0:1;Q.Cue=NXTB::U(A.cue);Q.Source=NXTB::U(E.audioSource);auto Text=[&](const char* K){auto I=A.text.find(K);return I==A.text.end()?FString():NXTB::U(I->second);};auto Number=[&](const char* K,double D=-1.){auto I=A.numbers.find(K);return I==A.numbers.end()?D:I->second;};Q.Species=Text("species");Q.CreatureId=Text("uid");Q.Variety=Text("variety");Q.Kind=Text("kind");Q.Item=Text("item");Q.Status=Text("status");Q.Stat=Text("stat");Q.Reason=Text("reason");Q.Result=A.cue=="battle_end"?V.Result:Text("result");Q.MoveId=Number("move");Q.MoveType=Number("moveType");Q.Amount=Number("amount");Q.Damage=Number("damage");Q.Shakes=Number("shakes");Q.Level=Number("level");Q.Gained=Number("gained");Q.Effectiveness=Number("effectiveness");Q.bCritical=Number("critical",0)>0;Q.bShiny=Number("shiny",0)>0;V.AudioEvents.Add(MoveTemp(Q));}
 V.Messages.Empty();const int Start=FMath::Max(0,static_cast<int>(E.logs.size())-12);for(int I=Start;I<static_cast<int>(E.logs.size());++I)V.Messages.Add(NXTB::U(E.logs[I]).Left(512));
}
bool UNXTGameplay::IsMoveSupported(int32 Id) const {const auto M=Move(Id);return M&&NXTNative::Battle::SupportsEffect(NXTB::N(M,TEXT("effect"),-1));}
bool UNXTGameplay::StartBattle(FNXTProfile& P,FNXTBattleView& V,TArray<FNXTCreature> Team,const FString& TrainerId,const FString& Badge,int32 Reward)
{
 if(!IsAuthority()||!EnsureNativeData()||V.bActive||Battles.Contains(P.DisplayName)||Battles.Num()>=6000||Team.IsEmpty()||Team.Num()>6||P.Party.IsEmpty()||P.Party.Num()>6)return false;
 std::array<std::vector<NXTNative::Creature>,2> Teams;for(const auto& C:P.Party)Teams[0].push_back(ToNative(C));for(const auto& C:Team)Teams[1].push_back(ToNative(C));auto* Field=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>();FNXTServerBattle State;State.TrainerId=TrainerId;State.Badge=Badge;State.Reward=FMath::Clamp(Reward,0,999999);
 State.Engine.Start(NativeDatabase,Teams,TrainerId.StartsWith(TEXT("rival:"))?"duel":TrainerId.IsEmpty()?"wild":"trainer",NXTB::S(NXTB::Terrain(P,Data()->Map(P.MapId),TrainerId.IsEmpty()&&Field&&Field->IsSafariMap(P.MapId))),static_cast<uint32>(FMath::Rand()));if(State.Engine.ended)return false;State.Engine.battleId=NXTB::S(FGuid::NewGuid().ToString(EGuidFormats::Digits));State.Engine.audioSource=P.MapId.StartsWith(TEXT("johto_"))?"johto":"kanto";
 if(State.Engine.kind!="duel")for(const auto& E:P.Bag)if(E.Value>0&&NativeDatabase.items.count(NXTB::S(E.Key)))State.Engine.items[0].emplace(NXTB::S(E.Key),E.Value);for(const auto& C:P.Party)State.Engine.caughtSpecies[0].insert(NXTB::S(C.Species));for(const auto& C:P.Storage)State.Engine.caughtSpecies[0].insert(NXTB::S(C.Species));for(const auto& Flag:P.Flags)if(Flag.StartsWith(TEXT("caught:")))State.Engine.caughtSpecies[0].insert(NXTB::S(Flag.Mid(7)));
 if(Field&&State.Engine.kind!="duel")for(const auto& C:Team)Field->Observe(P,C.Species,false,C.Variety);NativeView(State.Engine,0,V);Battles.Add(P.DisplayName,MoveTemp(State));return true;
}
bool UNXTGameplay::NativeAction(NXTNative::Battle& E,int32 Side,const FString& Action,const FString& Arg,NXTNative::Action& Out,FString& Error) const
{
 if(Side<0||Side>1||Action.Len()>32||Arg.Len()>192){Error=TEXT("Invalid battle request.");return false;}int32 I=0;
 if(Action==TEXT("move")||Action==TEXT("tera_move")){Out.kind="attack";Out.tera=Action==TEXT("tera_move");TArray<FString> Parts;Arg.ParseIntoArray(Parts,TEXT(":"),false);if(Parts.IsEmpty()||Parts.Num()>2){Error=TEXT("Choose a move slot.");return false;}if(Parts[0]==TEXT("struggle"))Out.slot=-1;else if(NXTB::Index(Parts[0],I,3))Out.slot=I;else{Error=TEXT("Choose a move slot.");return false;}if(Parts.Num()==2){if(!NXTB::Index(Parts[1],I,5)||I>=static_cast<int>(E.rosters[Side].size())||I==E.active[Side]||E.rosters[Side][I].hp<=0){Error=TEXT("Choose a healthy Baton Pass recipient.");return false;}Out.uid=E.rosters[Side][I].uid;}}
 else if(Action==TEXT("switch")){Out.kind="switch";if(!NXTB::Index(Arg,I,5)){Error=TEXT("Choose a party member.");return false;}Out.index=I;}
 else if(Action==TEXT("capture")){Out.kind="capture";Out.item=NXTB::S(Arg);}
 else if(Action==TEXT("use_item")){TArray<FString> A;Arg.ParseIntoArray(A,TEXT(":"),false);if(A.Num()<1||A.Num()>3){Error=TEXT("Choose an item and party target.");return false;}Out.kind="item";Out.item=NXTB::S(A[0]);Out.index=E.active[Side];if(A.Num()>1&&!A[1].IsEmpty()){if(!NXTB::Index(A[1],I,5)){Error=TEXT("Choose a valid party target.");return false;}Out.index=I;}if(A.Num()>2&&!A[2].IsEmpty()){if(!NXTB::Index(A[2],I,3)){Error=TEXT("Choose a valid move slot.");return false;}Out.slot=I;}}
 else if(Action==TEXT("run")||Action==TEXT("forfeit")||Action==TEXT("bait")||Action==TEXT("rock")){if(!Arg.IsEmpty()){Error=TEXT("This battle action has no argument.");return false;}Out.kind=NXTB::S(Action);}
 else{Error=TEXT("Unknown battle action.");return false;}return true;
}
void UNXTGameplay::SyncNative(FNXTProfile& P,FNXTBattleView& V,FNXTServerBattle& State)
{
 auto& E=State.Engine;if(E.ended&&!State.bAutonomous&&(EncounterTimes.Contains(P.DisplayName)||EncounterTimes.Num()<6000))EncounterTimes.Add(P.DisplayName,FPlatformTime::Seconds());if(E.kind=="duel"){NativeView(E,0,V);return;}for(const auto& N:E.rosters[0])for(auto& C:P.Party)if(C.Id==NXTB::U(N.uid)){FromNative(N,C);break;}
 for(const auto& I:E.items[0])if(NativeDatabase.items.count(I.first)&&I.first[0]!='@')P.Bag.Add(NXTB::U(I.first),FMath::Clamp(I.second,0,999));
 const bool RewardExperience=State.TrainerId.IsEmpty()||State.TrainerId.StartsWith(TEXT("rival:"))||State.bSeekerRematch||!P.Flags.Contains(TEXT("trainer:")+State.TrainerId);
 TArray<FString> Growth;for(const auto& Award:E.experience){if(!RewardExperience)continue;TArray<FString> Participants;for(const auto& Id:Award.participants)Participants.Add(NXTB::U(Id));if(State.bAutonomous){TArray<int32> Fighters;for(int I=0;I<P.Party.Num();++I)if(P.Party[I].HP>0&&Participants.Contains(P.Party[I].Id))Fighters.Add(I);if(!Fighters.IsEmpty()){const int32 Total=FMath::Max(1,NXTB::N(Species(NXTB::U(Award.species)),TEXT("baseExperience"))*Award.level*2/14);const int32 Amount=FMath::Max(1,Total/Fighters.Num());for(int I:Fighters)AwardExperience(P.Party[I],NXTB::U(Award.species),Amount);}}else AwardBattleExperience(P,NXTB::U(Award.species),Award.level,E.kind=="trainer",Participants,Growth,&E);}E.experience.clear();
 // The engine owns volatile state; progression changes permanent stats without erasing it.
 for(auto& N:E.rosters[0])for(const auto& C:P.Party)if(C.Id==NXTB::U(N.uid)){auto Vol=MoveTemp(N.vol);N=ToNative(C);N.vol=MoveTemp(Vol);break;}
 auto* Field=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>();if(Field)Field->Observe(P,NXTB::U(E.Mon(1).species),false,NXTB::U(E.Mon(1).variety));
 if(E.caught){FNXTCreature C;FromNative(*E.caught,C);C.OriginalTrainer=P.DisplayName;C.Experience=NXTMath::GrowthExperience(C.Level,NXTB::N(Species(C.Species),TEXT("growth")));C.Condition.Init(0,6);if(P.Party.Num()<6)P.Party.Add(C);else P.Storage.Add(C);if(Field)Field->Observe(P,C.Species,true,C.Variety);}
 if(E.safari)P.SafariBalls=FMath::Max(0,P.Bag.FindRef(TEXT("fr_safariball")));

 if(E.ended)
 {
  if(E.winner==0)
  {
   const bool Rival=State.TrainerId.StartsWith(TEXT("rival:"));bool First=State.TrainerId.IsEmpty()||Rival||!P.Flags.Contains(TEXT("trainer:")+State.TrainerId);
   if(!State.TrainerId.IsEmpty()&&!Rival){P.Flags.AddUnique(TEXT("trainer:")+State.TrainerId);if(!State.Badge.IsEmpty())P.Badges.AddUnique(State.Badge);P.FieldCounters.Add(TEXT("lastwin:")+State.TrainerId,static_cast<int32>(FMath::Clamp<int64>(FDateTime::UtcNow().ToUnixTimestamp()-1577836800LL,0,1000000000)));int32& Wins=P.FieldCounters.FindOrAdd(TEXT("wins:")+State.TrainerId);Wins=FMath::Min(1000000000,Wins+1);}
   const int64 Prize=((First||State.bSeekerRematch)?static_cast<int64>(State.Reward)*E.prizeMultipliers[0]:0)+(State.TrainerId.IsEmpty()&&!State.EncounterId.StartsWith(TEXT("story:"))&&!E.caught?25:0)+static_cast<int64>(E.payday)*E.prizeMultipliers[0];P.Money=static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(P.Money)+Prize,0,999999999));if(Field){if(!State.EncounterId.IsEmpty())Field->OnBattleWon(P,State.EncounterId,E.caught.has_value());else Field->RefreshProfile(P);}
  }
  else if(E.winner==1)
  {
   HealParty(P);if(Field){if(State.bAutonomous)Field->RefreshProfile(P);else Field->RecoverAfterDefeat(P);}Growth.Add(State.bAutonomous?TEXT("Your party recovered after the battle."):TEXT("Your party was restored at your last Pokemon Center or home hub."));
  }
  if(E.safari&&P.SafariBalls<=0&&Field)Field->FinishSafari(P);
  // Source World replaces the roster with the committed party before its final
  // owner view, including newly captured partners and post-defeat healing.
  auto Previous=MoveTemp(E.rosters[0]);E.rosters[0].clear();
  for(const auto& C:P.Party){auto N=ToNative(C);for(auto& Old:Previous)if(Old.uid==N.uid){N.vol=MoveTemp(Old.vol);break;}E.rosters[0].push_back(MoveTemp(N));}
  // Rewards follow combat. Keep the existing result cue last, retaining IDs.
  std::stable_partition(E.audioEvents.begin(),E.audioEvents.end(),[](const NXTNative::AudioEvent& A){return A.cue!="battle_end";});
 }
 NativeView(E,0,V);for(const auto& M:Growth)BattleMessage(V,M);
}
bool UNXTGameplay::HandleBattleAction(FNXTProfile& P,FNXTBattleView& V,const FString& Action,const FString& Arg,FString& Message,bool& Handled)
{
 static const TSet<FString> Actions={TEXT("move"),TEXT("tera_move"),TEXT("switch"),TEXT("capture"),TEXT("use_item"),TEXT("run"),TEXT("forfeit"),TEXT("bait"),TEXT("rock")};Handled=V.bActive&&Actions.Contains(Action);if(!Handled)return false;
 if(!IsAuthority()||!EnsureNativeData()){Message=TEXT("The battle host is unavailable.");return false;}auto* State=Battles.Find(P.DisplayName);if(!State){Message=TEXT("Your battle session has ended.");return false;}
 if(Action==TEXT("capture")&&P.Party.Num()>=6&&P.Storage.Num()>=(State->bAutonomous?114:FMath::Clamp(GetDefault<UNXTSettings>()->StorageCapacity,6,1000))){Message=TEXT("Pokemon storage is full. No ball was consumed.");return false;}
 auto& E=State->Engine;NXTNative::Action Choice;if(!NativeAction(E,0,Action,Arg,Choice,Message))return false;std::string Error;if(!E.Choose(0,Choice,Error)){Message=NXTB::U(Error);return false;}const auto Enemy=NXTB::AI(E);if(!E.Choose(1,Enemy,Error)){E.choices[0].reset();Message=NXTB::U(Error);return false;}if(!E.Resolve(Error)){E.choices={};Message=NXTB::U(Error);return false;}
 SyncNative(P,V,*State);Message=V.Messages.IsEmpty()?TEXT("Turn resolved."):V.Messages.Last();if(E.ended)Battles.Remove(P.DisplayName);return true;
}
bool UNXTGameplay::HandleBattleTimeout(FNXTProfile& P,FNXTBattleView& B,FString& Message)
{
 if(!IsAuthority()||!B.bActive)return false;auto* State=Battles.Find(P.DisplayName);if(!State||State->Engine.ended)return false;auto& E=State->Engine;
 // Match the original timeout path: it injects actions, bypassing voluntary-run
 // trapping validation, and uses the first legal enemy move only for trainers.
 for(int Side=0;Side<2;++Side)if(!E.choices[Side]){NXTNative::Action Choice;if(E.kind=="trainer"&&Side==1){const auto Legal=E.Usable(Side);Choice.slot=Legal.empty()?-1:Legal[0];}else Choice.kind=E.kind=="trainer"?"forfeit":"run";E.choices[Side]=Choice;}
 std::string Error;if(!E.Resolve(Error)){Message=NXTB::U(Error);return false;}SyncNative(P,B,*State);Message=B.Messages.IsEmpty()?TEXT("The turn timer expired."):B.Messages.Last();if(E.ended)Battles.Remove(P.DisplayName);return true;
}
bool UNXTGameplay::ApplyBattleItem(FNXTProfile& P,FNXTBattleView& B,const FString& Key,int32 PartyIndex,int32 MoveSlot,FString& Message){bool Handled=false;FString Arg=Key+TEXT(":")+FString::FromInt(PartyIndex);if(MoveSlot>=0)Arg+=TEXT(":")+FString::FromInt(MoveSlot);return HandleBattleAction(P,B,TEXT("use_item"),Arg,Message,Handled);}
bool UNXTGameplay::ResolveTurn(FNXTProfile& P,FNXTBattleView& B,int32 Slot,bool Spent){if(Spent)return false;bool Handled=false;FString Message;return HandleBattleAction(P,B,TEXT("move"),Slot<0?TEXT("struggle"):FString::FromInt(Slot),Message,Handled);}
bool UNXTGameplay::CheckBattleEnd(FNXTProfile& P,FNXTBattleView& B){auto* State=Battles.Find(P.DisplayName);if(!State)return !B.bActive;if(!State->Engine.ended)return false;SyncNative(P,B,*State);Battles.Remove(P.DisplayName);return true;}

bool UNXTGameplay::BeginEncounter(FNXTProfile& P,FNXTBattleView& B,const FString& Id,int32 Level,const FString& EncounterId,bool Safari)
{
 if(!IsAuthority()||EncounterId.Len()>192)return false;FNXTCreature C=CreateCreature(Id,Level,EncounterId.StartsWith(TEXT("story:"))?TEXT("normal"):RollVariety(Id));if(C.Id.IsEmpty())return false;
 if(EncounterId.StartsWith(TEXT("story:")))for(const auto& V:NXTB::A(NXTB::O(Data()->Root,TEXT("adventure")),TEXT("storyEvents"))){const auto Event=V->AsObject();if(NXTB::T(Event,TEXT("id"))==EncounterId.Mid(6)){const auto& Moves=NXTB::A(Event,TEXT("moves"));if(!Moves.IsEmpty()){C.Moves.Empty();C.PP.Empty();C.PPUps.Empty();for(const auto& M:Moves){const int32 Mid=M->AsNumber();if(C.Moves.Num()<4&&Move(Mid)){C.Moves.Add(Mid);C.PP.Add(NXTB::N(Move(Mid),TEXT("pp")));C.PPUps.Add(0);}}}break;}}
 if(!StartBattle(P,B,{C}))return false;auto& State=Battles.FindChecked(P.DisplayName);State.EncounterId=EncounterId;if(Safari&&!State.Engine.safari){auto Items=State.Engine.items;auto Caught=State.Engine.caughtSpecies;auto Teams=State.Engine.rosters;auto EncounterBattleId=State.Engine.battleId;auto Source=State.Engine.audioSource;State.Engine.Start(NativeDatabase,Teams,"wild","safari",static_cast<uint32>(FMath::Rand()));State.Engine.battleId=EncounterBattleId;State.Engine.audioSource=Source;State.Engine.items=MoveTemp(Items);State.Engine.caughtSpecies=MoveTemp(Caught);NativeView(State.Engine,0,B);}return true;
}
bool UNXTGameplay::BeginAutonomousWild(FNXTProfile& P,FNXTBattleView& B){if(!IsAuthority())return false;OnStep(P,B,P.bSurf,true);if(auto* State=Battles.Find(P.DisplayName)){State->bAutonomous=true;return true;}return false;}
bool UNXTGameplay::ChooseAutonomousAction(FNXTProfile& P,FNXTBattleView& B,bool MayCapture,double CapturePersonality,FString& Message)
{
 if(!IsAuthority())return false;auto* State=Battles.Find(P.DisplayName);if(!State||!B.bActive)return false;auto& E=State->Engine;FString Action=TEXT("move"),Arg;const auto& C=E.Mon(0);const auto& Enemy=E.Mon(1);FString Ball,Medicine;
 for(const auto& Key:NativeItemOrder){const auto K=NXTB::S(Key);auto Owned=E.items[0].find(K);if(Owned==E.items[0].end()||Owned->second<=0)continue;const auto& Item=NativeDatabase.items.at(K);if(Ball.IsEmpty()&&Item.rule.number("aiCapture"))Ball=Key;if(Medicine.IsEmpty()&&Item.rule.number("aiHeal"))Medicine=Key;}
 if(MayCapture&&!Ball.IsEmpty()&&E.kind=="wild"&&static_cast<double>(Enemy.hp)/FMath::Max(1,E.MaxHP(Enemy))<=.48&&E.rng.real()<.30+FMath::Clamp(CapturePersonality,0.,1.)*.55){Action=TEXT("capture");Arg=Ball;}
 const double Health=static_cast<double>(C.hp)/FMath::Max(1,E.MaxHP(C));
 if(Action==TEXT("move")&&!Medicine.IsEmpty()&&Health<.25){std::string Error;if(E.ApplyItem(0,NXTB::S(Medicine),E.active[0],-1,Error,true)){Action=TEXT("use_item");Arg=Medicine+TEXT(":")+FString::FromInt(E.active[0]);}}
 if(Action==TEXT("move")&&Health<.14&&!E.Trapped(0)){int Best=-1,BestLevel=-1,BestStats=-1;for(int I=0;I<static_cast<int>(E.rosters[0].size());++I){const auto& Other=E.rosters[0][I];if(I==E.active[0]||Other.hp<=0)continue;int Sum=0;for(int Value:E.Stats(Other))Sum+=Value;if(Other.level>BestLevel||(Other.level==BestLevel&&Sum>BestStats)){Best=I;BestLevel=Other.level;BestStats=Sum;}}if(Best>=0){Action=TEXT("switch");Arg=FString::FromInt(Best);}}
 if(Action==TEXT("move"))
 {
  const auto Legal=E.Usable(0);int Best=Legal.empty()?-1:Legal[0];double Score=-1;const auto AttackTypes=E.Types(C),DefendTypes=E.Types(Enemy);const auto& Moves=E.Moves(C);
  for(int Slot:Legal){if(Slot<0||Slot>=static_cast<int>(Moves.size()))continue;auto It=NativeDatabase.moves.find(Moves[Slot].id);if(It==NativeDatabase.moves.end())continue;const auto& M=It->second;double Match=M.power?1.:.2;if(M.power){std::set<int> Seen;for(int Type:DefendTypes)if(Seen.insert(Type).second)Match*=NXTMath::TypeMultiplier(M.type,Type);}const double STAB=std::find(AttackTypes.begin(),AttackTypes.end(),M.type)!=AttackTypes.end()?1.35:1.;double Value=FMath::Max(1,M.power)*FMath::Max(.05,Match)*STAB+E.rng.real()*12.;if(Value>Score||(Value==Score&&Slot>Best)){Score=Value;Best=Slot;}}
  Arg=Best<0?TEXT("struggle"):FString::FromInt(Best);
 }
 bool Handled=false;return HandleBattleAction(P,B,Action,Arg,Message,Handled);
}

bool UNXTGameplay::CreateDuel(const FNXTProfile& A,const FNXTProfile& B,const FString& Key,FString& Error)
{
 if(!IsAuthority()||!EnsureNativeData()||Key.IsEmpty()||Key.Len()>128||Duels.Contains(Key)||Duels.Num()>=500||A.DisplayName==B.DisplayName||A.Party.IsEmpty()||B.Party.IsEmpty()||A.Party.Num()>6||B.Party.Num()>6){Error=TEXT("The duel could not start.");return false;}
 // Duels clone only the owner-view data they publish, not storage, mail,
 // world flags or field history. Adventure profiles remain with their controllers.
 auto DuelProfile=[](const FNXTProfile& P){FNXTProfile V;V.DisplayName=P.DisplayName;V.Appearance=P.Appearance;V.MapId=P.MapId;V.Tile=P.Tile;V.Region=P.Region;V.Money=P.Money;V.CompetitiveRating=P.CompetitiveRating;V.CompetitiveWins=P.CompetitiveWins;V.CompetitiveLosses=P.CompetitiveLosses;V.bSurf=P.bSurf;V.bBicycle=P.bBicycle;V.Party=P.Party;V.Badges=P.Badges;V.Bag=P.Bag;return V;};
 FNXTDuelState State;State.Profiles[0]=DuelProfile(A);State.Profiles[1]=DuelProfile(B);std::array<std::vector<NXTNative::Creature>,2> Teams;for(const auto& C:A.Party)Teams[0].push_back(ToNative(C));for(const auto& C:B.Party)Teams[1].push_back(ToNative(C));State.Engine.Start(NativeDatabase,Teams,"duel",NXTB::S(NXTB::Terrain(A,Data()->Map(A.MapId),false)),static_cast<uint32>(FMath::Rand()));if(State.Engine.ended){Error=TEXT("Both duel teams need a healthy Pokemon.");return false;}State.Engine.battleId=NXTB::S(Key);State.Engine.audioSource=A.MapId.StartsWith(TEXT("johto_"))?"johto":"kanto";Duels.Add(Key,MoveTemp(State));return true;
}
bool UNXTGameplay::SubmitDuelAction(const FString& Key,int32 Side,const FString& Action,const FString& Arg,FNXTProfile& OutA,FNXTProfile& OutB,FNXTBattleView& ViewA,FNXTBattleView& ViewB,bool& Resolved,FString& Error)
{
 Resolved=false;if(!IsAuthority()){Error=TEXT("Duels are host-authoritative.");return false;}auto* State=Duels.Find(Key);if(!State){Error=TEXT("The duel ended.");return false;}auto& E=State->Engine;const bool WasEnded=E.ended;
 if(!(Side==-1&&Action==TEXT("view")&&Arg.IsEmpty()))
 {
  NXTNative::Action Choice;if(!NativeAction(E,Side,Action,Arg,Choice,Error))return false;std::string NativeError;if(!E.Choose(Side,Choice,NativeError)){Error=NXTB::U(NativeError);return false;}
  // Source duels resolve a concession immediately, without awaiting the other player.
  if((Action==TEXT("run")||Action==TEXT("forfeit"))&&!E.choices[1-Side]){NXTNative::Action Other;auto Legal=E.Usable(1-Side);Other.slot=Legal.empty()?-1:Legal[0];E.Choose(1-Side,Other,NativeError);}
  if(E.choices[0]&&E.choices[1]){if(!E.Resolve(NativeError)){Error=NXTB::U(NativeError);return false;}Resolved=E.ended;for(int S=0;S<2;++S)for(const auto& N:E.rosters[S])for(auto& C:State->Profiles[S].Party)if(C.Id==NXTB::U(N.uid)){FromNative(N,C);break;}}
 }
 if(E.ended&&!WasEnded)for(const auto& P:State->Profiles)if(EncounterTimes.Contains(P.DisplayName)||EncounterTimes.Num()<6000)EncounterTimes.Add(P.DisplayName,FPlatformTime::Seconds());
 Resolved=E.ended;OutA=State->Profiles[0];OutB=State->Profiles[1];NativeView(E,0,ViewA);NativeView(E,1,ViewB);return true;
}
bool UNXTGameplay::TimeoutDuel(const FString& Key,FNXTProfile& OutA,FNXTProfile& OutB,FNXTBattleView& ViewA,FNXTBattleView& ViewB,bool& Resolved,FString& Error)
{
 Resolved=false;if(!IsAuthority()){Error=TEXT("Duels are host-authoritative.");return false;}auto* State=Duels.Find(Key);if(!State){Error=TEXT("The duel ended.");return false;}auto& E=State->Engine;const bool WasEnded=E.ended;
 if(!E.ended){for(int Side=0;Side<2;++Side)if(!E.choices[Side]){NXTNative::Action Choice;Choice.kind="run";E.choices[Side]=Choice;}std::string NativeError;if(!E.Resolve(NativeError)){Error=NXTB::U(NativeError);return false;}for(int Side=0;Side<2;++Side)for(const auto& N:E.rosters[Side])for(auto& C:State->Profiles[Side].Party)if(C.Id==NXTB::U(N.uid)){FromNative(N,C);break;}}
 if(E.ended&&!WasEnded)for(const auto& P:State->Profiles)if(EncounterTimes.Contains(P.DisplayName)||EncounterTimes.Num()<6000)EncounterTimes.Add(P.DisplayName,FPlatformTime::Seconds());
 return SubmitDuelAction(Key,-1,TEXT("view"),TEXT(""),OutA,OutB,ViewA,ViewB,Resolved,Error);
}
void UNXTGameplay::CancelDuel(const FString& Key){Duels.Remove(Key);}
