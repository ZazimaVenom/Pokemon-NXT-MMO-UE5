#include "NXTGameplay.h"
#include "NXTWorldData.h"
#include "NXTSettings.h"
#include "NXTGameplayMath.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/DateTime.h"
#include "HAL/PlatformTime.h"
#include "NXTFieldGameplay.h"
#include "NXTDialogue.h"

namespace
{
 using FObj = TSharedPtr<FJsonObject>;
 const TArray<TSharedPtr<FJsonValue>>& Arr(const FObj& O, const FString& K)
 {
  static const TArray<TSharedPtr<FJsonValue>> Empty;
  const TArray<TSharedPtr<FJsonValue>>* V = nullptr;
  return O && O->TryGetArrayField(K,V) && V ? *V : Empty;
 }
 FObj Obj(const FObj& O, const FString& K)
 {
  const FObj* V = nullptr;
  return O && O->TryGetObjectField(K,V) && V ? *V : nullptr;
 }
 int32 Num(const FObj& O, const FString& K, int32 Default=0) { double V=0; return O && O->TryGetNumberField(K,V) ? static_cast<int32>(V) : Default; }
 FString Str(const FObj& O, const FString& K, const FString& Default=FString()) { FString V; return O && O->TryGetStringField(K,V) ? V : Default; }
 bool HasInt(const TArray<TSharedPtr<FJsonValue>>& A,int32 X) { for(const auto& V:A) if(V && V->Type==EJson::Number && static_cast<int32>(V->AsNumber())==X) return true; return false; }

 bool IsWater(int32 B) { return B==16||B==17||B==18||B==19||B==21||B==26||B==27; }
 bool IsLand(int32 B) {return B==2||B==8||B==11;}
 bool IsFloor(int32 B) {return B==0||B==2||B==7||B==8||B==11||(B>=32&&B<=39);}
 bool Near(const FNXTProfile& P,const FObj& O,int32 Range=1) {return O && FMath::Max(FMath::Abs(P.Tile.X-Num(O,TEXT("x"))),FMath::Abs(P.Tile.Y-Num(O,TEXT("y"))))<=Range;}
 int32 TileValue(const FObj& M,const FString& Key,FIntPoint Tile,int32 Default=-1)
 {
  int32 W=Num(M,TEXT("width")),H=Num(M,TEXT("height"));const auto& A=Arr(M,Key);
  if(Tile.X<0||Tile.Y<0||Tile.X>=W||Tile.Y>=H) return Default;
  int32 I=Tile.Y*W+Tile.X;return A.IsValidIndex(I)?static_cast<int32>(A[I]->AsNumber()):Default;
 }
 FObj FindObject(const FObj& Map,int32 Id) {for(const auto& V:Arr(Map,TEXT("objects"))) {FObj O=V->AsObject();if(Num(O,TEXT("id"),-1)==Id)return O;}return nullptr;}
}

bool UNXTGameplay::IsAuthority() const { return GetWorld() && GetWorld()->GetNetMode()!=NM_Client; }
UNXTWorldData* UNXTGameplay::Data() const {return GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;}
TSharedPtr<FJsonObject> UNXTGameplay::Species(const FString& Id) const {return Data()?Obj(Obj(Data()->Root,TEXT("species")),Id):nullptr;}
TSharedPtr<FJsonObject> UNXTGameplay::Move(int32 Id) const {return Data()?Obj(Obj(Data()->Root,TEXT("moves")),FString::FromInt(Id)):nullptr;}
FString UNXTGameplay::CreatureLabel(const FNXTCreature& C) const {const FString N=Str(Species(C.Species),TEXT("name"),C.Species);return C.Variety==TEXT("normal")?N:C.Variety+TEXT(" ")+N;}

void UNXTGameplay::EndSession(const FString& Name){EncounterTimes.Remove(Name);Battles.Remove(Name);Checkpoints.Remove(Name);}
bool UNXTGameplay::BeginTransaction(const FString& Name)
{
 if(Checkpoints.Contains(Name)||Checkpoints.Num()>=1000)return false;
 FNXTGameplayCheckpoint Saved;
 if(const auto* State=Battles.Find(Name))Saved.Battle=*State;
 if(const auto* Time=EncounterTimes.Find(Name))Saved.EncounterTime=*Time;
 Checkpoints.Add(Name,MoveTemp(Saved));return true;
}
void UNXTGameplay::CommitTransaction(const FString& Name){Checkpoints.Remove(Name);}
void UNXTGameplay::RollbackTransaction(const FString& Name)
{
 const auto* Saved=Checkpoints.Find(Name);if(!Saved)return;
 if(Saved->Battle)Battles.Add(Name,*Saved->Battle);else Battles.Remove(Name);
 if(Saved->EncounterTime)EncounterTimes.Add(Name,*Saved->EncounterTime);else EncounterTimes.Remove(Name);
 CommitTransaction(Name);
}
bool UNXTGameplay::StartRivalBattle(FNXTProfile& P,FNXTBattleView& B,const TArray<FNXTCreature>& Team,const FString& RivalId)
{
 if(RivalId.IsEmpty()||RivalId.Len()>64)return false;
 return StartBattle(P,B,Team,TEXT("rival:")+RivalId,FString(),0);
}
FString UNXTGameplay::RollVariety(const FString& Id) const
{
 FObj Policy=Data()?Obj(Data()->Root,TEXT("varietyPolicy")):nullptr;int32 Total=Num(Policy,TEXT("rollDenominator"));if(Total<=0)return TEXT("normal");
 int32 Roll=FMath::RandRange(0,Total-1);for(const auto& V:Arr(Policy,TEXT("order"))){FString K=V->AsString();Roll-=Num(Obj(Obj(Policy,TEXT("definitions")),K),TEXT("weight"));if(Roll<0){FObj S=Species(Id);return K==TEXT("normal")||Obj(Obj(S,TEXT("varieties")),K)||(K==TEXT("shiny")&&!Str(S,TEXT("shiny")).IsEmpty())?K:TEXT("normal");}}
 return TEXT("normal");
}
void UNXTGameplay::BattleMessage(FNXTBattleView& B,const FString& Text){B.Messages.Add(Text.Left(512));if(B.Messages.Num()>12)B.Messages.RemoveAt(0,B.Messages.Num()-12);}
bool UNXTGameplay::IsWaterTile(const FNXTProfile& P)const{return Data()&&IsWater(TileValue(Data()->Map(P.MapId),TEXT("behavior"),P.Tile));}
void UNXTGameplay::MarkTravelCooldown(const FNXTProfile& P)
{
 if(IsAuthority()&&(EncounterTimes.Contains(P.DisplayName)||EncounterTimes.Num()<6000))EncounterTimes.Add(P.DisplayName,FPlatformTime::Seconds());
}
void UNXTGameplay::OnStep(FNXTProfile& P,FNXTBattleView& B,bool Surf,bool Force,bool Manual)
{
 if(!IsAuthority()||!Data()||!Data()->Root||B.bActive||P.Party.IsEmpty())return;
 const double Now=FPlatformTime::Seconds();if(!Force&&EncounterTimes.Contains(P.DisplayName)&&Now-EncounterTimes.FindRef(P.DisplayName)<=3.)return;
 if(Obj(Obj(Data()->Root,TEXT("centers")),P.MapId))return;for(const auto& Gym:Arr(Obj(Data()->Root,TEXT("adventureRom")),TEXT("gyms")))if(Str(Gym->AsObject(),TEXT("map"))==P.MapId)return;
 auto* Field=GetGameInstance()->GetSubsystem<UNXTFieldGameplay>();if(Field&&Field->IsSafariMap(P.MapId)&&(P.SafariSteps<=0||P.SafariBalls<=0))return;
 double Chance=GetDefault<UNXTSettings>()->EncounterChance;if(P.MapId.StartsWith(TEXT("kanto_")))Chance*=static_cast<double>(FMath::Max(1,P.FieldCounters.FindRef(TEXT("encounterNumerator"))))/FMath::Max(1,P.FieldCounters.FindRef(TEXT("encounterDenominator")));const auto Held=HeldRule(P.Party[0]);const auto& Rate=Arr(Held,TEXT("encounterRate"));if(Rate.Num()==2&&Rate[1]->AsNumber()>0)Chance*=Rate[0]->AsNumber()/Rate[1]->AsNumber();if(!Force&&!Manual&&FMath::FRand()>=FMath::Clamp(Chance,0.,1.))return;
 FObj M=Data()->Map(P.MapId);if(TileValue(M,TEXT("collision"),P.Tile)!=0)return;
 for(const auto& V:Arr(M,TEXT("warps"))){FObj O=V->AsObject();if(Num(O,TEXT("x"))==P.Tile.X&&Num(O,TEXT("y"))==P.Tile.Y)return;}
 FObj Area=M;for(const auto& V:Arr(M,TEXT("encounterZones"))){FObj O=V->AsObject();const auto& R=Arr(O,TEXT("rect"));if(R.Num()==4&&P.Tile.X>=R[0]->AsNumber()&&P.Tile.Y>=R[1]->AsNumber()&&P.Tile.X<R[2]->AsNumber()&&P.Tile.Y<R[3]->AsNumber()){Area=O;break;}}
 int32 Behavior=TileValue(M,TEXT("behavior"),P.Tile);FString Table;
 if(IsWater(Behavior)){if(!Surf)return;Table=TEXT("water");}
 else {if(!IsLand(Behavior)&&!(Str(Area,TEXT("encounterTerrain"))==TEXT("floor")&&IsFloor(Behavior)))return;int32 H=FDateTime::Now().GetHour();Table=TEXT("land_")+(H>=4&&H<10?FString(TEXT("morning")):H>=10&&H<18?FString(TEXT("day")):FString(TEXT("night")));}
 FObj Enc=Obj(Area,TEXT("encounters"));const auto& Rows=Arr(Enc,Table==TEXT("water")?Table:(Enc&&Enc->HasField(Table)?Table:FString(TEXT("land"))));
 if(Rows.IsEmpty())return;
 int32 Total=0;for(const auto& V:Rows)Total+=FMath::Max(0,Num(V->AsObject(),TEXT("weight")));if(Total<=0)return;
 int32 R=FMath::RandRange(1,Total);FObj Chosen;for(const auto& V:Rows){R-=Num(V->AsObject(),TEXT("weight"));if(R<=0){Chosen=V->AsObject();break;}}if(!Chosen)return;
 FString Id=Str(Chosen,TEXT("species"));int32 Low=FMath::Clamp(Num(Chosen,TEXT("min"),1),1,100),High=FMath::Clamp(Num(Chosen,TEXT("max"),Low),Low,100),Level=FMath::RandRange(Low,High);
 const auto& Weights=Arr(Chosen,TEXT("levelWeights"));if(Weights.Num()==High-Low+1){int32 Sum=0;for(auto& V:Weights)Sum+=FMath::Max(0,static_cast<int32>(V->AsNumber()));if(Sum>0){int32 LRoll=FMath::RandRange(1,Sum);for(int32 I=0;I<Weights.Num();++I){LRoll-=static_cast<int32>(Weights[I]->AsNumber());if(LRoll<=0){Level=Low+I;break;}}}}
 if((P.RepelSteps>0||(!Manual&&P.FieldCounters.FindRef(TEXT("repelProtectedStep"))>0))&&Level<P.Party[0].Level){if(!Force&&(EncounterTimes.Contains(P.DisplayName)||EncounterTimes.Num()<6000))EncounterTimes.Add(P.DisplayName,Now);return;}
 if(BeginEncounter(P,B,Id,Level,TEXT("wild"))&&!Force&&(EncounterTimes.Contains(P.DisplayName)||EncounterTimes.Num()<6000))EncounterTimes.Add(P.DisplayName,Now);
}

bool UNXTGameplay::HandleAction(FNXTProfile& P,FNXTBattleView& B,const FString& Action,const FString& Arg,FString& Message)
{
 Message.Empty();if(!IsAuthority()||!Data()||!Data()->Root){Message=TEXT("Gameplay is unavailable on this host.");return false;}
 if(Action.Len()>32||Arg.Len()>192||P.Party.IsEmpty()||P.Party.Num()>6){Message=TEXT("Invalid gameplay request.");return false;}
 if(B.bActive&&!Battles.Contains(P.DisplayName)){B.bActive=false;Message=TEXT("The previous battle has ended.");return false;}
 if(Action==TEXT("encounter")){if(B.bActive||!Arg.IsEmpty()){Message=TEXT("Finish the current battle before searching.");return false;}bool Healthy=false;for(const auto& C:P.Party)Healthy|=C.HP>0;if(!Healthy){Message=TEXT("Your party needs healing.");return false;}if(EncounterTimes.Contains(P.DisplayName)&&FPlatformTime::Seconds()-EncounterTimes.FindRef(P.DisplayName)<=3.){Message=TEXT("Wait a moment before searching again.");return false;}const double PreviousEncounter=EncounterTimes.FindRef(P.DisplayName);OnStep(P,B,P.bSurf,false,true);const bool Attempted=EncounterTimes.FindRef(P.DisplayName)>PreviousEncounter;Message=B.bActive?TEXT("A wild Pokemon appeared!"):TEXT("No encounter here. Try eligible grass, cave floor or Surf water; Repel can keep lower-level Pokemon away.");return B.bActive||Attempted;}
 bool Handled=false;bool Result=HandleBattleAction(P,B,Action,Arg,Message,Handled);if(Handled)return Result;
 Result=HandleItemAction(P,B,Action,Arg,Message,Handled);if(Handled)return Result;
 Message=B.bActive?TEXT("Finish your battle first."):TEXT("Unknown gameplay action.");return false;
}

FString UNXTGameplay::Interact(FNXTProfile& P,FNXTBattleView& B,int32 ObjectId)
{
 if(!IsAuthority()||!Data()||!Data()->Root)return TEXT("Gameplay data is unavailable.");
 if(B.bActive)return TEXT("Finish the current battle first.");
 FObj Map=Data()->Map(P.MapId),Object=FindObject(Map,ObjectId);if(!Object||!Near(P,Object,2))return TEXT("Move closer to interact.");
 const FString Key=P.MapId+TEXT(":")+FString::FromInt(ObjectId);FObj Rom=Obj(Data()->Root,TEXT("adventureRom"));
 FObj Center=Obj(Obj(Data()->Root,TEXT("centers")),P.MapId);
 if(HasInt(Arr(Center,TEXT("nurseNpcIds")),ObjectId)){HealParty(P);return TEXT("Your party is fully restored. Welcome to the Pokemon Center!");}
 FObj Pickup=Obj(Obj(Rom,TEXT("itemPickups")),Key);
 if(Pickup)
 {
  if(!Near(P,Object,1))return TEXT("Stand beside the item to collect it.");
  FString Flag=TEXT("pickup:")+Key;int32 SourceFlag=Num(Pickup,TEXT("sourceFlag"));FString SharedFlag=TEXT("pickupflag:")+(P.MapId.StartsWith(TEXT("kanto_"))?FString(TEXT("kanto:")):FString(TEXT("johto:")))+FString::FromInt(SourceFlag);
  if(P.Flags.Contains(Flag)||(SourceFlag>0&&P.Flags.Contains(SharedFlag)))return TEXT("You already collected this item.");
  if(Str(Pickup,TEXT("rewardType"),TEXT("item"))!=TEXT("item"))return TEXT("Use the nearby field interaction to collect this reward.");
  FString Item=Str(Pickup,TEXT("item"));int32 Count=FMath::Clamp(Num(Pickup,TEXT("quantity"),1),1,999);
  if(!Obj(Obj(Data()->Root,TEXT("items")),Item)||P.Bag.FindRef(Item)+Count>999||P.Flags.Num()>8000)return TEXT("Cannot collect this item: check Bag space.");
  P.Bag.FindOrAdd(Item)+=Count;P.Flags.Add(Flag);if(SourceFlag>0)P.Flags.AddUnique(SharedFlag);
  return FString::Printf(TEXT("Collected %d %s."),Count,*Str(Obj(Obj(Data()->Root,TEXT("items")),Item),TEXT("name"),Item));
 }
 FObj Trainer=Obj(Obj(Rom,TEXT("trainers")),Key);
 if(Trainer)
 {
  const int32 Now=static_cast<int32>(FMath::Clamp<int64>(FDateTime::UtcNow().ToUnixTimestamp()-1577836800LL,0,1000000000));
  if(P.FieldCounters.FindRef(TEXT("lastwin:")+Key)>Now-60)return TEXT("This trainer is resting. Rematches are available one minute after victory.");
  FString Badge;int32 GymOrder=0;FString GymSource;
  for(const auto& V:Arr(Rom,TEXT("gyms"))){FObj Gym=V->AsObject();if(Str(Gym,TEXT("trainer"))==Key){GymSource=Str(Gym,TEXT("source"));GymOrder=Num(Gym,TEXT("order"));Badge=GymSource+TEXT("_")+FString::FromInt(GymOrder);break;}}
  for(int32 Order=1;Order<GymOrder;++Order)if(!P.Badges.Contains(GymSource+TEXT("_")+FString::FromInt(Order)))return TEXT("Earn the earlier regional badges before challenging this Gym Leader.");
  TArray<FNXTCreature> Team;int32 TotalLevel=0;
  for(const auto& V:Arr(Trainer,TEXT("team")))
  {
   if(Team.Num()>=6)break;FObj Entry=V->AsObject();FNXTCreature C=CreateCreature(Str(Entry,TEXT("species")),FMath::Clamp(Num(Entry,TEXT("level"),1),1,100),TEXT("normal"),Str(Trainer,TEXT("name")));if(C.Id.IsEmpty())return TEXT("This trainer has an invalid team.");
   C.IVs.Init(FMath::Clamp(Num(Entry,TEXT("iv")),0,255)*31/255,6);C.Nature=0;C.HeldItem.Empty();C.HeldItemId=FMath::Clamp(Num(Entry,TEXT("heldItemId")),0,65535);Recalculate(C,false);
   TArray<int32> Moves;for(const auto& M:Arr(Entry,TEXT("moves"))){const int32 Id=static_cast<int32>(M->AsNumber());if(Move(Id)&&Moves.Num()<4)Moves.Add(Id);}if(!Moves.IsEmpty()){C.Moves=MoveTemp(Moves);C.PP.Empty();for(const int32 Id:C.Moves)C.PP.Add(Num(Move(Id),TEXT("pp"),1));}
   C.PPUps.Init(0,C.Moves.Num());TotalLevel+=C.Level;Team.Add(C);
  }
  if(!StartBattle(P,B,Team,Key,Badge,FMath::Max(100,TotalLevel*20)))return TEXT("A healthy party is required to battle.");
  auto& State=Battles.FindChecked(P.DisplayName);State.bSeekerRematch=P.Flags.Contains(TEXT("rematch:")+Key);if(State.bSeekerRematch)P.Flags.Remove(TEXT("rematch:")+Key);
  return Str(Trainer,TEXT("name"))+TEXT(" challenges you!");
 }
 FString Dialogue;if(NXTDialogue::TryRender(Data()->Root,P,P.MapId,ObjectId,Dialogue))return Dialogue.Left(4096);
 FObj ShopEntry=Obj(Obj(Rom,TEXT("kantoMarts")),Key);if(ShopEntry)return TEXT("Welcome! Open the Shop to buy or sell items.");
 return TEXT("There is nothing to use here right now.");
}
bool UNXTGameplay::TrySurf(FNXTProfile& P,bool& Surf,FString& Error)
{
 if(!IsAuthority()||!Data()){Error=TEXT("The host is unavailable.");return false;}
 FObj Map=Data()->Map(P.MapId);bool Water=IsWaterTile(P);
 if(Surf){if(Water){Error=TEXT("Step onto land to leave Surf.");return false;}Surf=false;Error=TEXT("Surf ended.");return true;}
 FString Badge=P.MapId.StartsWith(TEXT("kanto_"))?TEXT("kanto_5"):P.MapId.StartsWith(TEXT("johto_"))?TEXT("johto_4"):FString();
 if(Badge.IsEmpty()||!P.Badges.Contains(Badge)){Error=P.MapId.StartsWith(TEXT("kanto_"))?TEXT("Earn Koga's Soul Badge to Surf in Kanto."):TEXT("Earn Morty's Fog Badge to Surf in Johto.");return false;}
 bool Partner=false;for(const auto& C:P.Party)if(HasInt(Arr(Species(C.Species),TEXT("types")),11)){Partner=true;break;}
 if(!Partner){Error=TEXT("Add a Water-type Pokemon to your party to Surf.");return false;}
 if(Water||TileValue(Map,TEXT("elevation"),P.Tile)!=3||!Data()->IsWalkable(P.MapId,P.Tile,false)){Error=TEXT("Stand beside an accessible shoreline.");return false;}
 const FIntPoint Directions[]={FIntPoint(0,1),FIntPoint(0,-1),FIntPoint(1,0),FIntPoint(-1,0)};
 for(const FIntPoint& Direction:Directions)
 {
  FIntPoint Dest=P.Tile+Direction;if(!IsWater(TileValue(Map,TEXT("behavior"),Dest))||TileValue(Map,TEXT("elevation"),Dest)!=1||!Data()->IsWalkable(P.MapId,Dest,true))continue;
  bool Warp=false;for(const auto& V:Arr(Map,TEXT("warps"))){FObj W=V->AsObject();if(Num(W,TEXT("x"))==Dest.X&&Num(W,TEXT("y"))==Dest.Y){Warp=true;break;}}if(Warp)continue;
  P.Tile=Dest;Surf=true;Error=TEXT("Surfing. Step onto land to dismount.");return true;
 }
 Error=TEXT("No accessible shoreline is beside you.");return false;
}
