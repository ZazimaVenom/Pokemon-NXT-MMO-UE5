#include "NXTGameplay.h"
#include "NXTWorldData.h"
#include "NXTSettings.h"
#include "NXTFieldGameplay.h"
#include "Engine/GameInstance.h"
#include "NXTGameplayMath.h"
#include "NXTItemMath.h"
#include "Dom/JsonObject.h"

namespace NXTItems
{
using FObj=TSharedPtr<FJsonObject>;
const TArray<TSharedPtr<FJsonValue>>& Arr(const FObj& O,const FString& K){static const TArray<TSharedPtr<FJsonValue>> Empty;const TArray<TSharedPtr<FJsonValue>>* V=nullptr;return O&&O->TryGetArrayField(K,V)&&V?*V:Empty;}
FObj Obj(const FObj& O,const FString& K){const FObj* V=nullptr;return O&&O->TryGetObjectField(K,V)&&V?*V:nullptr;}
int32 Num(const FObj& O,const FString& K,int32 D=0){double V=0;return O&&O->TryGetNumberField(K,V)?static_cast<int32>(V):D;}
double Real(const FObj& O,const FString& K,double D=0){double V=0;return O&&O->TryGetNumberField(K,V)?V:D;}
FString Str(const FObj& O,const FString& K,const FString& D=FString()){FString V;return O&&O->TryGetStringField(K,V)?V:D;}
bool Bool(const FObj& O,const FString& K,bool D=false){bool V=false;return O&&O->TryGetBoolField(K,V)?V:D;}
bool Has(const TArray<TSharedPtr<FJsonValue>>& A,const FString& S){for(const auto& V:A)if(V->Type==EJson::String&&V->AsString()==S)return true;return false;}
bool HasInt(const TArray<TSharedPtr<FJsonValue>>& A,int32 N){for(const auto& V:A)if(V->Type==EJson::Number&&static_cast<int32>(V->AsNumber())==N)return true;return false;}
bool Index(const FString& S,int32& N,int32 Max){if(S.IsEmpty()||S.Len()>8)return false;for(TCHAR C:S)if(C<'0'||C>'9')return false;N=FCString::Atoi(*S);return N>=0&&N<=Max;}
bool Near(const FNXTProfile& P,const FObj& O){return O&&FMath::Max(FMath::Abs(P.Tile.X-Num(O,TEXT("x"))),FMath::Abs(P.Tile.Y-Num(O,TEXT("y"))))<=2;}
FObj FindObject(const FObj& Map,int32 Id){for(auto V:Arr(Map,TEXT("objects"))){auto O=V->AsObject();if(Num(O,TEXT("id"),-1)==Id)return O;}return nullptr;}
TArray<TSharedPtr<FJsonValue>> Pair(int32 A,int32 B){return {MakeShared<FJsonValueNumber>(A),MakeShared<FJsonValueNumber>(B)};}
FString TradeToken(const FString& Source,const FString& Target,const FString& Method){return Source+TEXT("|")+Target+TEXT("|")+Method;}
FString HeldCatalogKey(const FObj& Root,const FNXTCreature& C)
{
 const auto Items=Obj(Root,TEXT("items")),Item=Obj(Items,C.HeldItem);const int32 Id=C.HeldItemId>0?C.HeldItemId:Num(Item,TEXT("sourceId"));if(Id<=0)return FString();
 const FString Source=C.HeldSource.IsEmpty()?Str(Item,TEXT("source"),Str(Obj(Obj(Root,TEXT("species")),C.Species),TEXT("source"),TEXT("kanto"))):C.HeldSource;
 if(Item&&Num(Item,TEXT("sourceId"))==Id&&Str(Item,TEXT("source"),TEXT("johto"))==Source)return C.HeldItem;
 if(Items)for(const auto& Entry:Items->Values){const auto Candidate=Entry.Value->AsObject();if(Num(Candidate,TEXT("sourceId"))==Id&&Str(Candidate,TEXT("source"),TEXT("johto"))==Source)return FString(*Entry.Key);}
 return FString();
}
std::array<int,6> Efforts(const FNXTCreature& C){std::array<int,6> E{};for(int I=0;I<6;++I)E[I]=C.EVs.IsValidIndex(I)?C.EVs[I]:0;return E;}
void Shape(FNXTCreature& C){C.EVs.SetNum(6);C.PP.SetNum(C.Moves.Num());C.PPUps.SetNum(C.Moves.Num());}
bool HM(int32 Id){return Id==15||Id==19||Id==57||Id==70||Id==148||Id==249||Id==127||Id==291;}
void RemovePending(FNXTCreature& C,int32 At){if(C.PendingMoves.IsValidIndex(At))C.PendingMoves.RemoveAt(At);if(C.PendingMoveSources.IsValidIndex(At))C.PendingMoveSources.RemoveAt(At);if(C.PendingMoveLevels.IsValidIndex(At))C.PendingMoveLevels.RemoveAt(At);}
}
using namespace NXTItems;

int32 UNXTGameplay::CreatureStat(const FNXTCreature& C,int32 Index) const
{
 const auto S=Species(C.Species);const auto& Bases=Arr(S,TEXT("baseStats"));if(Index<0||Index>5||!Bases.IsValidIndex(Index))return 1;
 return NXTMath::Stat(static_cast<int32>(Bases[Index]->AsNumber()),FMath::Clamp(C.Level,1,100),C.IVs.IsValidIndex(Index)?C.IVs[Index]:0,C.EVs.IsValidIndex(Index)?C.EVs[Index]:0,FMath::Clamp(C.Nature,0,24),Index,Str(S,TEXT("name"))==TEXT("Shedinja"));
}
void UNXTGameplay::Recalculate(FNXTCreature& C,bool Preserve){const int32 Old=C.MaxHP;C.MaxHP=CreatureStat(C,0);C.HP=Preserve?NXTItemMath::PreservedHP(C.HP,Old,C.MaxHP):C.MaxHP;}
void UNXTGameplay::AdminRecalculateCreature(FNXTCreature& C,bool Preserve){if(IsAuthority())Recalculate(C,Preserve);}
bool UNXTGameplay::AdminSetExperience(FNXTCreature& C,int32 Experience,FString& Error)
{
 Error.Reset();const auto Definition=Species(C.Species);
 if(!IsAuthority()||!Definition){Error=TEXT("Host species data is unavailable.");return false;}
 const int32 Growth=Num(Definition,TEXT("growth"));
 if(Experience<0||Experience>NXTMath::GrowthExperience(100,Growth)){Error=TEXT("Experience is outside this species' level-100 curve.");return false;}
 C.Experience=Experience;C.Level=1;while(C.Level<100&&C.Experience>=NXTMath::GrowthExperience(C.Level+1,Growth))++C.Level;
 C.PendingMoves.Empty();C.PendingMoveSources.Empty();C.PendingMoveLevels.Empty();C.DeferredEvolutions.Empty();C.PendingTradeEvolutions.Empty();Recalculate(C);return true;
}
int32 UNXTGameplay::PPMax(const FNXTCreature& C,int32 Slot) const {return C.Moves.IsValidIndex(Slot)?NXTItemMath::PPMaximum(Num(Move(C.Moves[Slot]),TEXT("pp")),C.PPUps.IsValidIndex(Slot)?C.PPUps[Slot]:0):0;}
TSharedPtr<FJsonObject> UNXTGameplay::HeldRule(const FNXTCreature& C) const
{
 auto Rule=MakeShared<FJsonObject>();if(!Data()||!Data()->Root)return Rule;
 auto Item=Obj(Obj(Data()->Root,TEXT("items")),C.HeldItem);
 const FString Source=!C.HeldSource.IsEmpty()?C.HeldSource:Str(Item,TEXT("source"),Str(Species(C.Species),TEXT("source")));
 const int32 Id=C.HeldItemId>0?C.HeldItemId:Num(Item,TEXT("sourceId"));if(Id<=0)return Rule;
 if(Source!=TEXT("kanto"))
 {
  Item=Obj(Obj(Data()->Root,TEXT("items")),HeldCatalogKey(Data()->Root,C));
  auto H=Obj(Obj(Item,TEXT("mechanics")),TEXT("held"));return H?H:Rule;
 }
 Rule->SetNumberField(TEXT("legacyCode"),Id);
 const TMap<int32,int32> Boosts={{188,6},{199,8},{203,4},{204,5},{205,12},{206,17},{207,1},{208,13},{209,11},{210,2},{211,3},{212,15},{213,7},{214,14},{215,10},{216,16},{217,0}};
 if(const int32* Type=Boosts.Find(Id)){Rule->SetNumberField(TEXT("boostType"),*Type);Rule->SetArrayField(TEXT("boost"),Pair(11,10));}
 if(Id==181){auto Stats=MakeShared<FJsonObject>();Stats->SetArrayField(TEXT("3"),Pair(1,2));Rule->SetObjectField(TEXT("stats"),Stats);Rule->SetNumberField(TEXT("evMultiplier"),2);}
 if(Id==182)Rule->SetBoolField(TEXT("expShare"),true);
 if(Id==184)Rule->SetArrayField(TEXT("friendship"),Pair(3,2));
 if(Id==186)Rule->SetBoolField(TEXT("choice"),true);
 if(Id==189)Rule->SetArrayField(TEXT("prizeMoney"),Pair(2,1));
 if(Id==190)Rule->SetArrayField(TEXT("encounterRate"),Pair(2,3));
 if(Id==194)Rule->SetBoolField(TEXT("alwaysRun"),true);
 if(Id==195)Rule->SetBoolField(TEXT("preventEvolution"),true);
 if(Id==197)Rule->SetArrayField(TEXT("exp"),Pair(3,2));
 if(Id==220){Rule->SetNumberField(TEXT("boostType"),11);Rule->SetArrayField(TEXT("boost"),Pair(105,100));}
 if(Id==221)Rule->SetArrayField(TEXT("evasion"),Pair(95,100));
 return Rule;
}
void UNXTGameplay::ChangeFriendship(FNXTCreature& C,int32 Amount)
{
 const bool Bell=Num(HeldRule(C),TEXT("legacyCode"))==184;
 const auto Item=Data()?Obj(Obj(Data()->Root,TEXT("items")),C.CaptureBall):nullptr;
 const bool Luxury=C.CaptureBall==TEXT("luxuryball")||Str(Obj(Item,TEXT("mechanics")),TEXT("ballRule"))==TEXT("luxuryball");
 C.Friendship=NXTItemMath::Friendship(C.Friendship,Amount,Bell,Luxury);
}
void UNXTGameplay::PositiveFriendship(FNXTCreature& C){ChangeFriendship(C,C.Friendship<100?5:C.Friendship<200?3:2);}
FNXTCreature UNXTGameplay::CreateCreature(const FString& Id,int32 Level,const FString& Variety,const FString& Owner)
{
 FNXTCreature C;C.Id.Empty();const auto S=Species(Id);if(!IsAuthority()||!S||Level<1||Level>100)return C;
 if(Variety!=TEXT("normal")&&!Obj(Obj(S,TEXT("varieties")),Variety)&&!(Variety==TEXT("shiny")&&!Str(S,TEXT("shiny")).IsEmpty()))return C;
 C.Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);C.Species=Id;C.Variety=Variety;C.Level=Level;C.Experience=NXTMath::GrowthExperience(Level,Num(S,TEXT("growth")));C.Nature=FMath::RandRange(0,24);C.Personality=(static_cast<int64>(FMath::RandRange(0,65535))<<16)|FMath::RandRange(0,65535);C.Friendship=FMath::Clamp(Num(S,TEXT("baseFriendship"),70),0,255);C.OriginalTrainer=Owner.Left(32);
 C.IVs.SetNum(6);C.EVs.Init(0,6);C.Condition.Init(0,6);for(int32& IV:C.IVs)IV=FMath::RandRange(0,31);const auto& Abilities=Arr(S,TEXT("abilities"));C.AbilitySlot=Abilities.Num()>=2&&Abilities[1]->AsNumber()>0?static_cast<int32>(C.Personality&1):0;
 for(const auto& V:Arr(S,TEXT("learnset"))){const auto& L=V->AsArray();if(L.Num()!=2)continue;const int32 At=L[0]->AsNumber(),Mid=L[1]->AsNumber();if(At>Level)break;if(Move(Mid)&&!C.Moves.Contains(Mid)){if(C.Moves.Num()==4)C.Moves.RemoveAt(0);C.Moves.Add(Mid);}}
 C.PPUps.Init(0,C.Moves.Num());for(int32 Mid:C.Moves)C.PP.Add(Num(Move(Mid),TEXT("pp")));C.HeldSource=Str(S,TEXT("source"),TEXT("kanto"));
 if(Owner==TEXT("Wild")){const auto& Items=Arr(S,TEXT("heldItems"));if(Items.Num()>=2){const int32 Common=Items[0]->AsNumber(),Rare=Items[1]->AsNumber(),Roll=FMath::RandRange(0,99);C.HeldItemId=C.HeldSource==TEXT("kanto")?(Common==Rare?Common:Roll>=95?Rare:Roll>=45?Common:0):(Rare&&Roll<5?Rare:Common&&Roll<55?Common:0);}}
 if(C.HeldItemId>0)for(const auto& Entry:Obj(Data()->Root,TEXT("items"))->Values){const auto Item=Entry.Value->AsObject();if(Num(Item,TEXT("sourceId"))==C.HeldItemId&&Str(Item,TEXT("source"),TEXT("johto"))==C.HeldSource){C.HeldItem=FString(*Entry.Key);break;}}
 Recalculate(C,false);return C;
}
void UNXTGameplay::NewProfile(FNXTProfile& P,const FString& Region,const FString& Starter)
{
 if(!IsAuthority()||!Data())return;const FString Name=P.DisplayName;P=FNXTProfile();P.DisplayName=Name;P.Region=Region==TEXT("Johto")?TEXT("Johto"):TEXT("Kanto");P.MapId=P.Region==TEXT("Johto")?TEXT("johto_3_0"):TEXT("kanto_3_0");P.Tile=Data()->SpawnTile(P.MapId);P.LastCenterMap=P.MapId;P.LastCenterTile=P.Tile;
 const TArray<FString> Allowed={TEXT("fr_1"),TEXT("fr_4"),TEXT("fr_7"),TEXT("fr_152"),TEXT("fr_155"),TEXT("fr_158")};auto C=CreateCreature(Allowed.Contains(Starter)?Starter:Allowed[0],5,TEXT("normal"),Name);if(!C.Id.IsEmpty())P.Party.Add(C);
 const auto* Settings=GetDefault<UNXTSettings>();P.Money=FMath::Clamp(Settings->StartingMoney,0,999999999);
 const int32 Balls=FMath::Clamp(Settings->StartingPokeballs,0,999),Potions=FMath::Clamp(Settings->StartingPotions,0,999);
 if(Balls>0)P.Bag.Add(TEXT("pokeball"),Balls);if(Potions>0)P.Bag.Add(TEXT("potion"),Potions);
}
void UNXTGameplay::HealParty(FNXTProfile& P)
{
 if(!IsAuthority())return;for(auto& C:P.Party){Shape(C);Recalculate(C,false);C.Status.Empty();C.SleepTurns=0;for(int32 I=0;I<C.Moves.Num();++I)C.PP[I]=PPMax(C,I);}
}
void UNXTGameplay::QueueLearnedMoves(FNXTCreature& C,int32 OldLevel,int32 NewLevel,const FString& Source)
{
 auto Rows=Arr(Species(Source),TEXT("learnset"));Rows.StableSort([](const TSharedPtr<FJsonValue>& A,const TSharedPtr<FJsonValue>& B){return A->AsArray()[0]->AsNumber()<B->AsArray()[0]->AsNumber();});
 for(const auto& V:Rows){const auto& Row=V->AsArray();if(Row.Num()!=2)continue;const int32 L=Row[0]->AsNumber(),Mid=Row[1]->AsNumber();if(L<=OldLevel||L>NewLevel||!Move(Mid)||C.Moves.Contains(Mid)||C.PendingMoves.Contains(Mid))continue;
 if(C.Moves.Num()<4&&C.PendingMoves.IsEmpty()){C.Moves.Add(Mid);C.PP.Add(Num(Move(Mid),TEXT("pp")));C.PPUps.Add(0);}else if(C.PendingMoves.Num()<128){C.PendingMoves.Add(Mid);C.PendingMoveSources.Add(Source);C.PendingMoveLevels.Add(L);}}
}
void UNXTGameplay::AddExperience(FNXTCreature& C,int32 Amount)
{
 const auto S=Species(C.Species);if(!S)return;const int32 Growth=Num(S,TEXT("growth")),Old=C.Level;C.Experience=static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(C.Experience)+FMath::Max(0,Amount),0,NXTMath::GrowthExperience(100,Growth)));
 while(C.Level<100&&C.Experience>=NXTMath::GrowthExperience(C.Level+1,Growth))++C.Level;if(C.Level>Old){Recalculate(C);QueueLearnedMoves(C,Old,C.Level,C.Species);}
}
int32 UNXTGameplay::AwardExperience(FNXTCreature& C,const FString& EnemySpecies,int32 Amount)
{
 if(!IsAuthority()||C.HP<=0||!Species(EnemySpecies))return 0;Shape(C);const auto Held=HeldRule(C);const int32 OldLevel=C.Level;const auto& Yield=Arr(Species(EnemySpecies),TEXT("evYield"));
 for(int32 I=0;I<6;++I){int32 Value=Yield.IsValidIndex(I)?Yield[I]->AsNumber():0;if(Num(Held,TEXT("evStat"),-1)==I)Value+=Num(Held,TEXT("evAdd"),4);C.EVs[I]+=NXTItemMath::EffortGain(Efforts(C),I,Value,Num(Held,TEXT("evMultiplier"),1));}Recalculate(C);
 const auto& Ratio=Arr(Held,TEXT("exp"));const int32 NumRatio=Ratio.Num()==2?Ratio[0]->AsNumber():1,DenRatio=Ratio.Num()==2?FMath::Max(1,static_cast<int32>(Ratio[1]->AsNumber())):1;
 const int32 Actual=static_cast<int32>(FMath::Clamp<int64>(static_cast<int64>(FMath::Max(0,Amount))*NumRatio/DenRatio,1,MAX_int32));AddExperience(C,Actual);for(int32 I=OldLevel;I<C.Level;++I)PositiveFriendship(C);return Actual;
}
bool UNXTGameplay::NearService(const FNXTProfile& P,bool PC)const
{
 if(!Data())return false;const auto Center=Obj(Obj(Data()->Root,TEXT("centers")),P.MapId),Map=Data()->Map(P.MapId);if(!Center||!Map)return false;
 for(const auto& V:Arr(Center,PC?TEXT("pcNpcIds"):TEXT("nurseNpcIds")))if(Near(P,FindObject(Map,V->AsNumber())))return true;
 if(PC&&Bool(Center,TEXT("nursePcAccess")))for(const auto& V:Arr(Center,TEXT("nurseNpcIds")))if(Near(P,FindObject(Map,V->AsNumber())))return true;return false;
}

bool UNXTGameplay::UseItem(FNXTProfile& P,FNXTBattleView& B,const TArray<FString>& A,FString& Message)
{
 if(A.Num()<1||A.Num()>4){Message=TEXT("Choose an item and its target.");return false;}
 const FString Key=A[0];const auto Item=Obj(Obj(Data()->Root,TEXT("items")),Key),Rule=Obj(Item,TEXT("mechanics"));if(!Item||!Rule||P.Bag.FindRef(Key)<=0){Message=TEXT("You do not own that item.");return false;}
 if(B.bActive){bool Handled=false;return HandleBattleAction(P,B,TEXT("use_item"),FString::Join(A,TEXT(":")),Message,Handled);}
 if(!Bool(Rule,TEXT("field"))){Message=TEXT("Use this item's battle, held-item, or sale action.");return false;}
 const FString Effect=Str(Rule,TEXT("effect"));
 if(Effect==TEXT("pokeflute")&&Str(Item,TEXT("source"))==TEXT("kanto"))for(auto V:Arr(Data()->Map(P.MapId),TEXT("objects"))){const auto O=V->AsObject();const FString Story=Str(O,TEXT("storyEvent"));if(Story.StartsWith(TEXT("fr_snorlax_"))&&!P.Flags.Contains(TEXT("story:")+Story)&&Near(P,O))return GetGameInstance()->GetSubsystem<UNXTFieldGameplay>()->HandleAction(P,B,TEXT("field_item"),Key,Message);}
 auto Consume=[&](){if(!Bool(Rule,TEXT("reusable")))--P.Bag.FindOrAdd(Key);Message=Str(Item,TEXT("name"),Key)+TEXT(" used.");return true;};
 if(Effect==TEXT("repel")){if(P.RepelSteps>0){Message=TEXT("A Repel is already active.");return false;}P.RepelSteps=FMath::Clamp(Num(Rule,TEXT("steps")),1,250);return Consume();}
 if(Effect==TEXT("sacredash")||Effect==TEXT("pokeflute"))
 {
  bool Changed=false;for(auto& C:P.Party){if((Effect==TEXT("sacredash")&&C.HP==0)||(Effect==TEXT("pokeflute")&&C.HP>0&&C.Status==TEXT("sleep"))){if(Effect==TEXT("sacredash"))C.HP=CreatureStat(C,0);C.Status.Empty();C.SleepTurns=0;Changed=true;}}
  if(!Changed){Message=TEXT("No party member needs that item. Nothing was used.");return false;}return Consume();
 }
 const TSet<FString> CreatureEffects={TEXT("medicine"),TEXT("revive"),TEXT("pp"),TEXT("ppboost"),TEXT("vitamin"),TEXT("level"),TEXT("ability"),TEXT("machine"),TEXT("evolution"),TEXT("mail")};
 if(!CreatureEffects.Contains(Effect)){Message=TEXT("Choose this item's field interaction or dedicated service.");return false;}
 int32 At=0;bool Storage=false;FString Target=A.Num()>1?A[1]:TEXT("");if(Target.StartsWith(TEXT("s"))){Storage=true;Target.RightChopInline(1);}
 if(!Index(Target,At,Storage?999:5)||(Storage?!P.Storage.IsValidIndex(At):!P.Party.IsValidIndex(At))||(Storage&&Str(Item,TEXT("source"))==TEXT("kanto"))){Message=TEXT("Choose an owned Pokemon in the permitted party or storage location.");return false;}
 if(Effect==TEXT("evolution"))
 {
  if(A.Num()<3){Message=TEXT("Choose and confirm the target evolution.");return false;}
  const FString Token=Str(Rule,TEXT("evolutionAlias"),Key);FNXTProfile Candidate=P;const int32 Original=Candidate.Bag.FindRef(Token);
  if(Token!=Key){--Candidate.Bag.FindOrAdd(Key);Candidate.Bag.FindOrAdd(Token)=Original+1;}
  FString Result;if(!Evolve(Candidate,{A[1],A[2],Token},Result)){Message=Result;return false;}
  if(Token!=Key){if(Original==0)Candidate.Bag.Remove(Token);else Candidate.Bag[Token]=Original;}
  P=MoveTemp(Candidate);Message=Result;return true;
 }
 if(Effect==TEXT("mail")){bool Handled=false;return HandleItemAction(P,B,TEXT("give_item"),FString::Join(A,TEXT(":")),Message,Handled);}
 FNXTCreature& Destination=Storage?P.Storage[At]:P.Party[At];FNXTCreature C=Destination;Shape(C);bool Changed=false;const int32 OldMax=C.MaxHP;
 if(Effect==TEXT("medicine"))
 {
  if(C.HP<=0){Message=TEXT("That Pokemon has fainted. Use a revival item first.");return false;}
  const int32 Healed=FMath::Min(C.MaxHP,C.HP+FMath::Max(0,Num(Rule,TEXT("heal"))));Changed|=Healed!=C.HP;C.HP=Healed;
  const auto& Cures=Arr(Rule,TEXT("cure"));if(!C.Status.IsEmpty()&&(Has(Cures,C.Status)||Has(Cures,TEXT("all")))){C.Status.Empty();C.SleepTurns=0;Changed=true;}
 }
 else if(Effect==TEXT("revive")){if(C.HP!=0){Message=TEXT("Revival items require a fainted Pokemon.");return false;}C.HP=FMath::Clamp(static_cast<int32>(C.MaxHP*Real(Rule,TEXT("fraction"),.5)),1,C.MaxHP);C.Status.Empty();C.SleepTurns=0;Changed=true;}
 else if(Effect==TEXT("pp")||Effect==TEXT("ppboost"))
 {
  const bool All=Effect==TEXT("pp")&&Bool(Rule,TEXT("allMoves"));int32 Slot=0;
  if(!All&&(A.Num()<3||!Index(A[2],Slot,3)||!C.Moves.IsValidIndex(Slot))){Message=TEXT("Choose an existing move slot.");return false;}
  for(int32 I=0;I<C.Moves.Num();++I)if(All||I==Slot)
  {
   if(Effect==TEXT("ppboost")){if(C.Moves[I]==166||Num(Move(C.Moves[I]),TEXT("pp"))<=1){Message=TEXT("That move cannot receive PP upgrades.");return false;}if(C.PPUps[I]>=3){Message=TEXT("That move already has maximum PP upgrades.");return false;}const int32 Old=PPMax(C,I);C.PPUps[I]=FMath::Min(3,C.PPUps[I]+FMath::Clamp(Num(Rule,TEXT("increments"),1),1,3));C.PP[I]+=PPMax(C,I)-Old;Changed=true;}
   else {const int32 Restored=FMath::Min(PPMax(C,I),C.PP[I]+FMath::Max(0,Num(Rule,TEXT("pp"))));Changed|=Restored!=C.PP[I];C.PP[I]=Restored;}
  }
 }
 else if(Effect==TEXT("vitamin"))
 {
  const int32 Stat=Num(Rule,TEXT("stat"),-1);const int32 Gain=NXTItemMath::VitaminGain(Efforts(C),Stat);if(Gain<=0){Message=TEXT("This vitamin cannot add EVs: the stat cap is 100 and the total cap is 510.");return false;}C.EVs[Stat]+=Gain;Recalculate(C);PositiveFriendship(C);Changed=true;
 }
 else if(Effect==TEXT("level"))
 {
  if(C.Level>=100){Message=TEXT("That Pokemon is already level 100.");return false;}const int32 OldHP=C.HP;AddExperience(C,NXTMath::GrowthExperience(C.Level+1,Num(Species(C.Species),TEXT("growth")))-C.Experience);if(OldHP==0){C.HP=FMath::Max(1,C.MaxHP-OldMax);C.Status.Empty();C.SleepTurns=0;}PositiveFriendship(C);Changed=true;
 }
 else if(Effect==TEXT("ability"))
 {
  const auto& Abilities=Arr(Species(C.Species),TEXT("abilities"));if(Abilities.Num()<2||Abilities[0]->AsNumber()<=0||Abilities[1]->AsNumber()<=0||Abilities[0]->AsNumber()==Abilities[1]->AsNumber()){Message=TEXT("This species does not have two different regular abilities.");return false;}
  const int32 TargetSlot=1-FMath::Clamp(C.AbilitySlot,0,1),Ability=Abilities[TargetSlot]->AsNumber();if(Ability<1||Ability>77){Message=TEXT("The destination ability is outside the source battle engine's native supported set. Nothing was consumed.");return false;}C.AbilitySlot=TargetSlot;Changed=true;
 }
 else if(Effect==TEXT("machine"))
 {
  const int32 Mid=Num(Rule,TEXT("move"));int32 Slot=0;if(!Move(Mid)||!Has(Arr(Species(C.Species),TEXT("machines")),Key)){Message=TEXT("This Pokemon is not compatible with that machine.");return false;}if(C.Moves.Contains(Mid)){Message=TEXT("That Pokemon already knows this move.");return false;}
  if(A.Num()<3||!Index(A[2],Slot,3)||Slot>C.Moves.Num()){Message=TEXT("Choose an existing move or the next empty slot.");return false;}
  if(Str(Item,TEXT("source"))==TEXT("kanto")&&C.Moves.IsValidIndex(Slot)&&HM(C.Moves[Slot])){Message=TEXT("An HM move cannot be forgotten with a TM. Visit the Move Deleter first.");return false;}
  if(Slot==C.Moves.Num()){C.Moves.Add(Mid);C.PP.Add(Num(Move(Mid),TEXT("pp")));C.PPUps.Add(0);}else{C.Moves[Slot]=Mid;C.PP[Slot]=Num(Move(Mid),TEXT("pp"));C.PPUps[Slot]=0;}
  for(int32 I=C.PendingMoves.Num()-1;I>=0;--I)if(C.PendingMoves[I]==Mid)RemovePending(C,I);Changed=true;
 }
 if(!Changed){Message=TEXT("That item would have no effect. Nothing was consumed.");return false;}
 const auto& Bitter=Arr(Rule,TEXT("bitter"));if(Bitter.Num()==2)ChangeFriendship(C,static_cast<int32>(Bitter[C.Friendship>=200?1:0]->AsNumber()));Destination=MoveTemp(C);return Consume();
}

bool UNXTGameplay::Shop(FNXTProfile& P,const TArray<FString>& A,bool Buy,FString& Message)
{
 if(A.Num()!=2){Message=TEXT("Choose an item and quantity.");return false;}int32 Count=0;if(!Index(A[1],Count,Buy?99:999)||Count<1){Message=TEXT("Choose a valid quantity.");return false;}
 const auto Item=Obj(Obj(Data()->Root,TEXT("items")),A[0]),Rule=Obj(Item,TEXT("mechanics"));if(!Item||!Rule){Message=TEXT("Unknown item.");return false;}
 const auto Map=Data()->Map(P.MapId),Shops=Obj(Obj(Data()->Root,TEXT("adventureRom")),TEXT("kantoMarts"));const bool Alpha=GetDefault<UNXTSettings>()->bAllowAlphaAtlas;bool AtShop=Alpha,Stocked=Alpha;
 if(!Alpha&&P.MapId.StartsWith(TEXT("kanto_"))){if(Shops)for(const auto& Pair:Shops->Values){const auto Shop=Pair.Value->AsObject();if(Str(Shop,TEXT("map"))!=P.MapId||!Near(P,FindObject(Map,Num(Shop,TEXT("npc")))))continue;AtShop=true;const auto& Stock=Arr(Shop,TEXT("items"));Stocked|=Has(Stock,A[0]);const auto Alias=Obj(Obj(Data()->Root,TEXT("items")),TEXT("fr_")+A[0]);Stocked|=Has(Stock,TEXT("fr_")+A[0])&&Num(Alias,TEXT("sourceId"),-1)==Num(Item,TEXT("sourceId"),-2)&&Num(Alias,TEXT("price"),-1)==Num(Item,TEXT("price"),-2)&&Str(Obj(Alias,TEXT("mechanics")),TEXT("effect"))==Str(Rule,TEXT("effect"));}}
 else for(const auto& V:Arr(Map,TEXT("objects"))){auto O=V->AsObject();if(Num(O,TEXT("graphics"))==68&&Near(P,O)){AtShop=true;Stocked=true;break;}}
 if(!AtShop){Message=TEXT("Visit a Poke Mart and stand near its clerk.");return false;}
 if(Buy){const int32 Price=Num(Item,TEXT("price"));if(!Stocked||!Bool(Item,TEXT("buyable"),true)||Price<=0){Message=TEXT("This clerk does not sell that item.");return false;}const int64 Total=static_cast<int64>(Price)*Count;if(Total>P.Money||P.Bag.FindRef(A[0])+Count>999){Message=TEXT("Check your money and available Bag space.");return false;}P.Money-=static_cast<int32>(Total);P.Bag.FindOrAdd(A[0])+=Count;}
 else {const int32 Price=Num(Rule,TEXT("sellPrice"));if(Price<=0||P.Bag.FindRef(A[0])<Count){Message=TEXT("That sale is unavailable.");return false;}const int64 Total=static_cast<int64>(Price)*Count;if(Total>999999999-P.Money){Message=TEXT("Spend some money before selling more items.");return false;}P.Money+=static_cast<int32>(Total);P.Bag.FindOrAdd(A[0])-=Count;const FString Prefix=A[0]+TEXT("|");int32 Kept=0;for(int32 I=0;I<P.MailArchive.Num();)if(P.MailArchive[I].StartsWith(Prefix)&&++Kept>P.Bag.FindRef(A[0]))P.MailArchive.RemoveAt(I);else ++I;}
 Message=Buy?TEXT("Purchase saved."):TEXT("Sale saved.");return true;
}

void UNXTGameplay::MarkTraded(FNXTCreature& C)
{
 if(!IsAuthority()||Bool(HeldRule(C),TEXT("preventEvolution")))return;
 C.HeldItem=HeldCatalogKey(Data()->Root,C);
 auto Rules=Arr(Obj(Obj(Data()->Root,TEXT("adventureRom")),TEXT("evolutions")),C.Species);Rules.Append(Arr(Obj(Obj(Data()->Root,TEXT("itemMechanics")),TEXT("evolutions")),C.Species));
 for(auto V:Rules){const auto R=V->AsObject();const FString Method=Str(R,TEXT("method")),Target=Str(R,TEXT("target"));if(!Species(Target)||Target==C.Species)continue;if(Method==TEXT("trade")||(Method==TEXT("tradeItem")&&C.HeldItem==Str(R,TEXT("item"))))if(C.PendingTradeEvolutions.Num()<16)C.PendingTradeEvolutions.AddUnique(TradeToken(C.Species,Target,Method));}
}
bool UNXTGameplay::Evolve(FNXTProfile& P,const TArray<FString>& A,FString& Message)
{
 int32 At=0;bool Storage=false;FString Target=A.Num()>0?A[0]:TEXT("");if(Target.StartsWith(TEXT("s"))){Storage=true;Target.RightChopInline(1);}
 if(A.Num()<2||A.Num()>3||!Index(Target,At,Storage?999:5)||(Storage?!P.Storage.IsValidIndex(At):!P.Party.IsValidIndex(At))||!Species(A[1])){Message=TEXT("Choose an owned Pokemon and an available evolution.");return false;}
 FNXTCreature C=Storage?P.Storage[At]:P.Party[At];C.HeldItem=HeldCatalogKey(Data()->Root,C);if(Bool(HeldRule(C),TEXT("preventEvolution"))){Message=TEXT("The held item prevents evolution.");return false;}if(C.DeferredEvolutions.Contains(A[1])){Message=TEXT("Resume this paused evolution first.");return false;}
 auto Rules=Arr(Obj(Obj(Data()->Root,TEXT("adventureRom")),TEXT("evolutions")),C.Species);Rules.Append(Arr(Obj(Obj(Data()->Root,TEXT("itemMechanics")),TEXT("evolutions")),C.Species));FObj Chosen;
 for(auto V:Rules){auto R=V->AsObject();if(Str(R,TEXT("target"))!=A[1]||A[1]==C.Species)continue;const FString Method=Str(R,TEXT("method")),Item=Str(R,TEXT("item"));if(A.Num()==3&&Item!=A[2])continue;
  if((Method==TEXT("level")&&Num(R,TEXT("level"),101)<=C.Level&&Num(R,TEXT("level"))>0)||(Method==TEXT("friendship")&&C.Friendship>=220)||(Method==TEXT("stone")&&P.Bag.FindRef(Item)>0&&Bool(Obj(Obj(Data()->Root,TEXT("items")),Item),TEXT("evolutionStone")))||(Method==TEXT("trade")&&C.PendingTradeEvolutions.Contains(TradeToken(C.Species,A[1],Method)))||(Method==TEXT("tradeItem")&&C.HeldItem==Item&&C.PendingTradeEvolutions.Contains(TradeToken(C.Species,A[1],Method)))){Chosen=R;break;}}
 if(!Chosen){Message=TEXT("That evolution has not been earned.");return false;}
 const FString OldSpecies=C.Species;const int32 OldGrowth=Num(Species(C.Species),TEXT("growth")),NewGrowth=Num(Species(A[1]),TEXT("growth"));if(OldGrowth!=NewGrowth&&!Bool(Chosen,TEXT("migrateGrowth"))){Message=TEXT("This evolution has no approved growth-curve migration.");return false;}
 if(C.EvolutionHistory.Num()>=877&&!C.EvolutionHistory.Contains(OldSpecies)){Message=TEXT("Evolution history is at its finite species limit.");return false;}
 const FString Method=Str(Chosen,TEXT("method"));if(Method==TEXT("stone"))--P.Bag.FindOrAdd(Str(Chosen,TEXT("item")));
 if(Method==TEXT("tradeItem")){C.HeldItem.Empty();C.HeldSource.Empty();C.HeldItemId=0;C.HeldMail.Empty();}
 if(OldGrowth!=NewGrowth)C.Experience=NXTItemMath::MigrateExperience(C.Experience,NXTMath::GrowthExperience(C.Level,OldGrowth),NXTMath::GrowthExperience(FMath::Min(100,C.Level+1),OldGrowth),NXTMath::GrowthExperience(C.Level,NewGrowth),NXTMath::GrowthExperience(FMath::Min(100,C.Level+1),NewGrowth));
 C.Species=A[1];Recalculate(C);C.EvolutionHistory.AddUnique(OldSpecies);C.PendingTradeEvolutions.Empty();C.DeferredEvolutions.Empty();QueueLearnedMoves(C,C.Level-1,C.Level,C.Species);if(Storage)P.Storage[At]=MoveTemp(C);else P.Party[At]=MoveTemp(C);Message=TEXT("Your Pokemon evolved!");return true;
}

int32 UNXTGameplay::CreatureStatValue(const FNXTCreature& C,int32 Stat)const{return CreatureStat(C,Stat);}
void UNXTGameplay::AwardAutonomousExperience(FNXTCreature& C,int32 Amount){if(IsAuthority()){const int32 Old=C.Level;AddExperience(C,Amount);for(int32 I=Old;I<C.Level;++I)PositiveFriendship(C);}}
bool UNXTGameplay::HandleItemAction(FNXTProfile& P,FNXTBattleView& B,const FString& Action,const FString& Arg,FString& Message,bool& Handled)
{
 const TSet<FString> Actions={TEXT("use_item"),TEXT("buy"),TEXT("sell"),TEXT("evolve"),TEXT("heal"),TEXT("deposit"),TEXT("withdraw"),TEXT("swap"),TEXT("swap_storage"),TEXT("switch"),TEXT("learn"),TEXT("remember"),TEXT("defer_evolution"),TEXT("resume_evolution"),TEXT("give_item"),TEXT("give_reserve"),TEXT("take_item")};
 Handled=Actions.Contains(Action);if(!Handled)return false;if(!IsAuthority()||!Data()||!Data()->Root){Message=TEXT("The host's gameplay data is unavailable.");return false;}
 TArray<FString> A;Arg.ParseIntoArray(A,TEXT(":"),false);
 if(Action==TEXT("use_item"))return UseItem(P,B,A,Message);
 if(B.bActive){Message=TEXT("Finish your battle before changing your party or inventory.");return false;}
 if(Action==TEXT("buy")||Action==TEXT("sell"))return Shop(P,A,Action==TEXT("buy"),Message);
 if(Action==TEXT("evolve"))return Evolve(P,A,Message);
 if(Action==TEXT("heal")){if(!NearService(P,false)){Message=TEXT("Visit a Pokemon Center nurse to heal.");return false;}HealParty(P);P.LastCenterMap=P.MapId;P.LastCenterTile=P.Tile;const auto Center=Obj(Obj(Data()->Root,TEXT("centers")),P.MapId);auto Respawn=Arr(Center,TEXT("respawn"));for(const auto& V:Arr(Center,TEXT("nurseNpcIds")))if(Near(P,FindObject(Data()->Map(P.MapId),V->AsNumber()))){const auto ByNpc=Arr(Obj(Center,TEXT("respawnByNpc")),FString::FromInt(V->AsNumber()));if(ByNpc.Num()==2)Respawn=ByNpc;break;}if(Respawn.Num()==2)P.LastCenterTile=FIntPoint(Respawn[0]->AsNumber(),Respawn[1]->AsNumber());P.LastCenterReturnMaps=P.ReturnMaps;P.LastCenterReturnInsideMaps=P.ReturnInsideMaps;P.LastCenterReturnTiles=P.ReturnTiles;Message=TEXT("Your party is fully restored.");return true;}
 int32 At=0;
 if(Action==TEXT("deposit"))
 {
  if(!NearService(P,true)){Message=TEXT("Visit a Pokemon Center PC.");return false;}
  if(!Index(Arg,At,5)||!P.Party.IsValidIndex(At)||P.Party.Num()<=1||P.Storage.Num()>=FMath::Clamp(GetDefault<UNXTSettings>()->StorageCapacity,6,1000)){Message=TEXT("Keep at least one Pokemon in your party and leave storage space.");return false;}
  bool Healthy=false;for(int32 I=0;I<P.Party.Num();++I)if(I!=At&&P.Party[I].HP>0)Healthy=true;if(!Healthy){Message=TEXT("Keep a healthy Pokemon in your party.");return false;}
  P.Storage.Add(P.Party[At]);P.Party.RemoveAt(At);Message=TEXT("Pokemon deposited.");return true;
 }
 if(Action==TEXT("withdraw"))
 {
  if(!NearService(P,true)){Message=TEXT("Visit a Pokemon Center PC.");return false;}
  if(!Index(Arg,At,999)||!P.Storage.IsValidIndex(At)||P.Party.Num()>=6){Message=TEXT("Choose a stored Pokemon and leave party space.");return false;}P.Party.Add(P.Storage[At]);P.Storage.RemoveAt(At);Message=TEXT("Pokemon withdrawn.");return true;
 }
 if(Action==TEXT("swap_storage"))
 {
  int32 Other=0;if(!NearService(P,true)){Message=TEXT("Visit a Pokemon Center PC to exchange party and stored Pokemon.");return false;}
  if(A.Num()!=2||!Index(A[0],At,5)||!Index(A[1],Other,999)||!P.Party.IsValidIndex(At)||!P.Storage.IsValidIndex(Other)){Message=TEXT("Choose an owned party member and stored Pokemon.");return false;}
  bool Healthy=false;for(int32 I=0;I<P.Party.Num();++I)Healthy|=(I==At?P.Storage[Other].HP:P.Party[I].HP)>0;if(!Healthy){Message=TEXT("Keep at least one healthy Pokemon in your party.");return false;}
  FNXTCreature Previous=MoveTemp(P.Party[At]);P.Party[At]=MoveTemp(P.Storage[Other]);P.Storage[Other]=MoveTemp(Previous);Message=TEXT("Party and stored Pokemon exchanged.");return true;
 }
 if(Action==TEXT("swap")||Action==TEXT("switch"))
 {
  int32 Other=0;if(Action==TEXT("switch")){if(!Index(Arg,Other,5)){Message=TEXT("Choose a party member.");return false;}}
  else if(A.Num()!=2||!Index(A[0],At,5)||!Index(A[1],Other,5)){Message=TEXT("Choose two party members.");return false;}
  if(!P.Party.IsValidIndex(At)||!P.Party.IsValidIndex(Other)||At==Other){Message=TEXT("Choose two different party members.");return false;}
  if(Action==TEXT("switch")){FNXTCreature Lead=MoveTemp(P.Party[Other]);P.Party.RemoveAt(Other);P.Party.Insert(MoveTemp(Lead),0);}else P.Party.Swap(At,Other);Message=TEXT("Party order updated.");return true;
 }
 bool Storage=false;FString Target;
 if(Action==TEXT("give_item"))Target=A.Num()>1?A[1]:TEXT("");else if(Action==TEXT("give_reserve"))Target=A.Num()>2?A[2]:TEXT("");else Target=A.Num()>0?A[0]:TEXT("");
 if(Target.StartsWith(TEXT("s"))){Storage=true;Target.RightChopInline(1);}if(!Index(Target,At,Storage?999:5)||(Storage?!P.Storage.IsValidIndex(At):!P.Party.IsValidIndex(At))){Message=TEXT("Choose a Pokemon you own.");return false;}
 FNXTCreature& Destination=Storage?P.Storage[At]:P.Party[At];FNXTCreature C=Destination;C.HeldItem=HeldCatalogKey(Data()->Root,C);Shape(C);
 if(Action==TEXT("learn")||Action==TEXT("remember"))
 {
  int32 Mid=0,Slot=0;bool Skip=false;
  if(Action==TEXT("learn"))
  {
   if(A.Num()!=2||C.PendingMoves.IsEmpty()){Message=TEXT("There is no pending move choice.");return false;}
   if(C.PendingMoveSources.Num()!=C.PendingMoves.Num()||C.PendingMoveLevels.Num()!=C.PendingMoves.Num())
   {
    // Legacy preview saves stored only move IDs. Recover an exact earned native
    // row without changing an existing chosen move or inferring ancestor levels.
    TArray<int32> Moves,Levels;TArray<FString> Sources;
    for(int32 Pending:C.PendingMoves)if(Move(Pending)&&!C.Moves.Contains(Pending)&&!Moves.Contains(Pending))for(auto V:Arr(Species(C.Species),TEXT("learnset"))){const auto& Row=V->AsArray();if(Row.Num()==2&&Row[0]->AsNumber()>=1&&Row[0]->AsNumber()<=C.Level&&Row[1]->AsNumber()==Pending){Moves.Add(Pending);Levels.Add(Row[0]->AsNumber());Sources.Add(C.Species);break;}}
    C.PendingMoves=MoveTemp(Moves);C.PendingMoveLevels=MoveTemp(Levels);C.PendingMoveSources=MoveTemp(Sources);Destination=MoveTemp(C);Message=TEXT("Your saved move choices were refreshed. Review the next choice before learning or declining it.");return true;
   }
   Mid=C.PendingMoves[0];Skip=A[1]==TEXT("skip");bool Earned=false;
   // Every queued move retains its exact native species/level provenance.
   if(C.PendingMoveSources.IsValidIndex(0)&&C.PendingMoveLevels.IsValidIndex(0))
   {
    const FString Source=C.PendingMoveSources[0];const int32 Level=C.PendingMoveLevels[0];if(Level>=1&&Level<=C.Level&&(Source==C.Species||C.EvolutionHistory.Contains(Source)))for(auto V:Arr(Species(Source),TEXT("learnset"))){const auto& Row=V->AsArray();if(Row.Num()==2&&Row[0]->AsNumber()==Level&&Row[1]->AsNumber()==Mid)Earned=true;}
   }
   if(!Earned||!Move(Mid)){RemovePending(C,0);Destination=MoveTemp(C);Message=TEXT("An outdated move choice was removed. Review the next available choice.");return true;}
   if(!Skip&&(!Index(A[1],Slot,3)||Slot>C.Moves.Num())){Message=TEXT("Choose an existing move or the next empty slot.");return false;}
  }
  else
  {
   if(A.Num()!=3||!Index(A[1],Mid,65535)||Mid<1||!Move(Mid)||!Index(A[2],Slot,3)||Slot>C.Moves.Num()||C.PendingMoves.Contains(Mid)){Message=TEXT("Choose an earned move and an existing move or the next empty slot.");return false;}
   bool Earned=false;for(auto V:Arr(Species(C.Species),TEXT("learnset"))){const auto& Row=V->AsArray();if(Row.Num()==2&&Row[0]->AsNumber()>=1&&Row[0]->AsNumber()<=C.Level&&Row[1]->AsNumber()==Mid)Earned=true;}if(!Earned){Message=TEXT("That move is not in this Pokemon's current earned learnset.");return false;}
  }
  if(!Skip){if(C.Moves.Contains(Mid)){Message=TEXT("This Pokemon already knows that move.");return false;}if(Slot==C.Moves.Num()){C.Moves.Add(Mid);C.PP.Add(Num(Move(Mid),TEXT("pp")));C.PPUps.Add(0);}else{C.Moves[Slot]=Mid;C.PP[Slot]=Num(Move(Mid),TEXT("pp"));C.PPUps[Slot]=0;}}
  if(Action==TEXT("learn"))RemovePending(C,0);Destination=MoveTemp(C);Message=Skip?TEXT("Move learning declined."):TEXT("Move learned.");return true;
 }
 if(Action==TEXT("defer_evolution")||Action==TEXT("resume_evolution"))
 {
  if(A.Num()!=2||!Species(A[1])||A[1]==C.Species||Bool(HeldRule(C),TEXT("preventEvolution"))){Message=TEXT("Choose an available evolution.");return false;}
  bool Eligible=false;auto Rules=Arr(Obj(Obj(Data()->Root,TEXT("adventureRom")),TEXT("evolutions")),C.Species);Rules.Append(Arr(Obj(Obj(Data()->Root,TEXT("itemMechanics")),TEXT("evolutions")),C.Species));for(auto V:Rules){auto R=V->AsObject();if(Str(R,TEXT("target"))!=A[1])continue;const FString Method=Str(R,TEXT("method")),Key=Str(R,TEXT("item"));Eligible|=(Method==TEXT("level")&&Num(R,TEXT("level"))>=1&&Num(R,TEXT("level"))<=C.Level)||(Method==TEXT("friendship")&&C.Friendship>=220)||(Method==TEXT("stone")&&Bool(Obj(Obj(Data()->Root,TEXT("items")),Key),TEXT("evolutionStone")))||(Method==TEXT("trade")&&C.PendingTradeEvolutions.Contains(TradeToken(C.Species,A[1],Method)))||(Method==TEXT("tradeItem")&&C.HeldItem==Key&&C.PendingTradeEvolutions.Contains(TradeToken(C.Species,A[1],Method)));}
  if(!Eligible){Message=TEXT("That evolution is not available.");return false;}const bool Resume=Action==TEXT("resume_evolution");if(Resume!=C.DeferredEvolutions.Contains(A[1])){Message=Resume?TEXT("That evolution is not paused."):TEXT("That evolution is already paused.");return false;}if(Resume)C.DeferredEvolutions.Remove(A[1]);else{if(C.DeferredEvolutions.Num()>=16){Message=TEXT("Too many paused evolution choices.");return false;}C.DeferredEvolutions.Add(A[1]);}Destination=MoveTemp(C);Message=Resume?TEXT("Evolution resumed."):TEXT("Evolution paused.");return true;
 }
 if(Action==TEXT("give_item")||Action==TEXT("take_item")||Action==TEXT("give_reserve"))
 {
  FNXTProfile Candidate=P;FNXTCreature& Held=Storage?Candidate.Storage[At]:Candidate.Party[At];FString NewKey,NewSource,Mail;int32 NewId=0;
  auto ReturnHeld=[&]()->bool
  {
   FString Key=Held.HeldItem;const auto OldItem=Obj(Obj(Data()->Root,TEXT("items")),Key);const int32 Id=Held.HeldItemId>0?Held.HeldItemId:Num(OldItem,TEXT("sourceId"));if(Id<=0&&Key.IsEmpty())return true;
   const FString Source=Held.HeldSource.IsEmpty()?Str(OldItem,TEXT("source"),Str(Species(Held.Species),TEXT("source"),TEXT("kanto"))):Held.HeldSource;
   Key=HeldCatalogKey(Data()->Root,Held);
   if(!Key.IsEmpty()&&Obj(Obj(Data()->Root,TEXT("items")),Key))
   {
    if(Candidate.Bag.FindRef(Key)>=999){Message=TEXT("Make room in the Bag for the currently held item first.");return false;}
    if(!Held.HeldMail.IsEmpty()){if(Candidate.MailArchive.Num()>=1024){Message=TEXT("Use or sell archived mail before taking more written mail.");return false;}Candidate.MailArchive.Add(Key+TEXT("|")+Held.HeldMail);}++Candidate.Bag.FindOrAdd(Key);
   }
   else
   {
    const FString Token=Source+TEXT(":")+FString::FromInt(Id);
    if(Candidate.HeldReserve.FindRef(Token)>=999||(!Candidate.HeldReserve.Contains(Token)&&Candidate.HeldReserve.Num()>=2048)){Message=TEXT("Make room for this source-specific held item first.");return false;}++Candidate.HeldReserve.FindOrAdd(Token);
   }
   Held.HeldItem.Empty();Held.HeldSource.Empty();Held.HeldItemId=0;Held.HeldMail.Empty();return true;
  };
  if(Action==TEXT("take_item")){if(A.Num()!=1||(Held.HeldItemId<=0&&Held.HeldItem.IsEmpty())){Message=TEXT("Choose a Pokemon holding an item.");return false;}if(!ReturnHeld())return false;}
  else
  {
   if(Action==TEXT("give_reserve"))
   {
    if(A.Num()!=3||(A[0]!=TEXT("kanto")&&A[0]!=TEXT("johto"))||!Index(A[1],NewId,65535)||NewId<1){Message=TEXT("Choose a source-specific held item.");return false;}const FString Token=A[0]+TEXT(":")+A[1];if(Candidate.HeldReserve.FindRef(Token)<=0){Message=TEXT("That source-specific held item is unavailable.");return false;}--Candidate.HeldReserve.FindOrAdd(Token);NewSource=A[0];
   }
   else
   {
    if(A.Num()<2){Message=TEXT("Choose an owned item.");return false;}NewKey=A[0];const auto Item=Obj(Obj(Data()->Root,TEXT("items")),NewKey),Rule=Obj(Item,TEXT("mechanics"));const auto Role=Obj(Rule,TEXT("held"));if(!Item||!Role||Role->Values.IsEmpty()||Candidate.Bag.FindRef(NewKey)<=0){Message=TEXT("That item has no held role or is not in your Bag.");return false;}if(Storage&&Str(Item,TEXT("source"))==TEXT("kanto")){Message=TEXT("Select a Pokemon in your current party for this Kanto item.");return false;}if(Held.HeldItem==NewKey){Message=TEXT("This Pokemon is already holding that item.");return false;}
    --Candidate.Bag.FindOrAdd(NewKey);NewId=Num(Item,TEXT("sourceId"));NewSource=Str(Item,TEXT("source"),TEXT("johto"));if(Str(Rule,TEXT("effect"))==TEXT("mail"))
    {
     const FString Prefix=NewKey+TEXT("|");for(int32 I=0;I<Candidate.MailArchive.Num();++I)if(Candidate.MailArchive[I].StartsWith(Prefix)){Mail=Candidate.MailArchive[I].RightChop(Prefix.Len());Candidate.MailArchive.RemoveAt(I);break;}
     if(A.Num()>2){Mail=A[2];for(int32 I=3;I<A.Num();++I)Mail+=TEXT(":")+A[I];}if(Mail.Len()>144){Message=TEXT("Mail can contain at most 144 printable characters.");return false;}for(TCHAR Ch:Mail)if(!FChar::IsPrint(Ch)&&Ch!='\n'){Message=TEXT("Mail can contain printable characters and newlines only.");return false;}Mail.TrimStartAndEndInline();
    }
   }
   if(!ReturnHeld())return false;Held.HeldItem=NewKey;Held.HeldSource=NewSource;Held.HeldItemId=NewId;Held.HeldMail=Mail;Held.HeldItem=HeldCatalogKey(Data()->Root,Held);
  }
  P=MoveTemp(Candidate);Message=Action==TEXT("take_item")?TEXT("Held item returned to your inventory."):TEXT("Held item equipped.");return true;
 }
 Message=TEXT("Choose a supported item or party action.");return false;
}

void UNXTGameplay::AwardBattleExperience(FNXTProfile& P,const FString& EnemySpecies,int32 EnemyLevel,bool Trainer,const TArray<FString>& Participants,TArray<FString>& Messages,NXTNative::Battle* AudioBattle)
{
 if(!IsAuthority()||!Species(EnemySpecies))return;TArray<int32> Fighters,Holders;for(int32 I=0;I<P.Party.Num();++I)if(P.Party[I].HP>0){if(Participants.Contains(P.Party[I].Id))Fighters.Add(I);if(Bool(HeldRule(P.Party[I]),TEXT("expShare")))Holders.Add(I);}
 const int64 Base=static_cast<int64>(FMath::Max(0,Num(Species(EnemySpecies),TEXT("baseExperience"))))*FMath::Clamp(EnemyLevel,1,100)*(Trainer?3:2)/14;const int32 Total=static_cast<int32>(FMath::Clamp<double>(Base*FMath::Clamp(GetDefault<UNXTSettings>()->ExperienceRate,1.f,15.f),1,MAX_int32));TArray<int32> Awards;Awards.Init(0,P.Party.Num());
 if(Holders.IsEmpty()){for(int32 I:Fighters)Awards[I]=FMath::Max(1,Total/Fighters.Num());}else{for(int32 I:Fighters)Awards[I]+=FMath::Max(1,Total/2/Fighters.Num());for(int32 I:Holders)Awards[I]+=FMath::Max(1,Total/2/Holders.Num());}
 for(int32 I=0;I<Awards.Num();++I)if(Awards[I]>0){auto& C=P.Party[I];const int32 Old=C.Level,Actual=AwardExperience(C,EnemySpecies,Awards[I]);if(AudioBattle){AudioBattle->Audio("experience",0,{{"species",TCHAR_TO_UTF8(*C.Species)}},{{"amount",static_cast<double>(Actual)}});if(C.Level>Old)AudioBattle->Audio("level_up",0,{{"species",TCHAR_TO_UTF8(*C.Species)}},{{"level",static_cast<double>(C.Level)},{"gained",static_cast<double>(C.Level-Old)}});}Messages.Add(FString::Printf(TEXT("%s gained %d EXP."),*CreatureLabel(C),Actual));if(C.Level>Old)Messages.Add(FString::Printf(TEXT("%s grew to level %d!"),*CreatureLabel(C),C.Level));}
}
