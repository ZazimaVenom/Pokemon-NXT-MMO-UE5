#include "NXTFieldGameplay.h"
#include "NXTWorldData.h"
#include "NXTWorldRules.h"
#include "NXTGameplay.h"
#include "NXTSettings.h"
#include "NXTJournal.h"
#include "NXTFieldInteractionRules.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace NXTField
{
using J=TSharedPtr<FJsonObject>; using V=TSharedPtr<FJsonValue>;
static J O(const J& Jv,const FString& K){const J* P=nullptr;return Jv&&Jv->TryGetObjectField(K,P)?*P:nullptr;}
static FString S(const J& Jv,const FString& K,const FString& D=FString()){FString R;return Jv&&Jv->TryGetStringField(K,R)?R:D;}
static int32 N(const J& Jv,const FString& K,int32 D=0){double R;return Jv&&Jv->TryGetNumberField(K,R)?static_cast<int32>(R):D;}
static bool B(const J& Jv,const FString& K,bool D=false){bool R;return Jv&&Jv->TryGetBoolField(K,R)?R:D;}
static TArray<V> A(const J& Jv,const FString& K){const TArray<V>* P=nullptr;return Jv&&Jv->TryGetArrayField(K,P)?*P:TArray<V>();}
static bool In(const TArray<V>& Values,const FString& Id){for(const auto& E:Values)if(E->AsString()==Id)return true;return false;}
static bool Has(const FNXTProfile& P,const FString& F){return P.Flags.Contains(F);}
static void Flag(FNXTProfile& P,const FString& F){if(P.Flags.Num()<32768)P.Flags.AddUnique(F);}
static FString K(const FString& MapId,int32 Id){return MapId+TEXT(":")+FString::FromInt(Id);}
static FString NativeFlag(int32 F){return TEXT("kflag:")+FString::FromInt(F);}
static FIntPoint Pt(const TArray<V>& Vals){return Vals.Num()>=2?FIntPoint(static_cast<int32>(Vals[0]->AsNumber()),static_cast<int32>(Vals[1]->AsNumber())):FIntPoint(-1,-1);}
static FIntPoint Pt(const J& Obj){return FIntPoint(N(Obj,TEXT("x")),N(Obj,TEXT("y")));}
static bool ContainsPoint(const TArray<V>& Points,FIntPoint P){for(const auto& E:Points)if(Pt(E->AsArray())==P)return true;return false;}
static FIntPoint Facing(const FNXTProfile& P){switch(P.FieldCounters.FindRef(TEXT("facing"))){case 1:return FIntPoint(0,-1);case 2:return FIntPoint(-1,0);case 3:return FIntPoint(1,0);default:return FIntPoint(0,1);}}
static bool Good(const J& M,FIntPoint P){return M&&P.X>=0&&P.Y>=0&&P.X<N(M,TEXT("width"))&&P.Y<N(M,TEXT("height"));}
static int32 Tile(const J& M,FIntPoint P,const FString& Key,int32 Default=1){auto R=A(M,Key);int32 I=P.Y*N(M,TEXT("width"))+P.X;return Good(M,P)&&R.IsValidIndex(I)?static_cast<int32>(R[I]->AsNumber()):Default;}
static bool Healthy(const FNXTProfile& P){return P.Party.ContainsByPredicate([](const FNXTCreature& C){return C.HP>0;});}
static bool Reject(FString& Message,const TCHAR* Text){Message=Text;return false;}
static bool EscapeAllowed(const J& Map){return B(Map,TEXT("escapeAllowed"),N(Map,TEXT("mapType"))==4);}
static void ClearEscape(FNXTProfile& P){for(auto It=P.FieldObjects.CreateIterator();It;++It)if(It.Key().StartsWith(TEXT("escapeanchor:"))||It.Key().StartsWith(TEXT("escapeReturn:")))It.RemoveCurrent();P.FieldCounters.Remove(TEXT("escapeSurf"));}
static bool IsKanto(const FString& Map){return Map.StartsWith(TEXT("kanto_"));}
static FString Region(const FString& Map){return IsKanto(Map)?TEXT("kanto"):TEXT("johto");}
static FString PickFlag(const J& Pickup){return TEXT("pickup:")+S(Pickup,TEXT("id"));}
static FString SharedFlag(const J& Pickup){return TEXT("pickupflag:")+Region(S(Pickup,TEXT("map")))+TEXT(":")+FString::FromInt(N(Pickup,TEXT("sourceFlag")));}
static int32 PrefixCount(const FNXTProfile& P,const FString& Prefix){int32 C=0;for(const FString& F:P.Flags)if(F.StartsWith(Prefix))++C;return C;}
}
using namespace NXTField;
void UNXTFieldGameplay::Initialize(FSubsystemCollectionBase& Collection){Super::Initialize(Collection);Collection.InitializeDependency<UNXTWorldData>();Rules=UNXTWorldData::LoadData(TEXT("field_rules.json"));}
UNXTWorldData* UNXTFieldGameplay::Data() const{return GetGameInstance()?GetGameInstance()->GetSubsystem<UNXTWorldData>():nullptr;}
J UNXTFieldGameplay::Map(const FString& Id)const{return Data()?Data()->Map(Id):nullptr;}
J UNXTFieldGameplay::Catalog()const{return Data()?O(Data()->Root,TEXT("kantoFieldServices")):nullptr;}
J UNXTFieldGameplay::Object(const FString& Id,int32 Index)const{for(const auto& E:A(Map(Id),TEXT("objects"))){auto X=E->AsObject();if(N(X,TEXT("id"))==Index)return X;}return nullptr;}
FString UNXTFieldGameplay::ItemKey(int32 SourceId)const{auto Items=Data()?O(Data()->Root,TEXT("items")):nullptr;if(Items)for(const auto& E:Items->Values){auto X=E.Value->AsObject();if(S(X,TEXT("source"))==TEXT("kanto")&&N(X,TEXT("sourceId"))==SourceId)return FString(*E.Key);}return FString();}
FIntPoint UNXTFieldGameplay::ObjectPosition(const FNXTProfile& P,const FString& MapId,const J& Obj)const{if(N(Obj,TEXT("graphics"))==97)if(const FIntPoint* Pos=P.FieldObjects.Find(K(MapId,N(Obj,TEXT("id")))))return *Pos;return Pt(Obj);}
bool UNXTFieldGameplay::Near(const FNXTProfile& P,const FString& MapId,int32 Id,int32 Radius)const{auto Obj=Object(MapId,Id);if(P.MapId!=MapId||!Obj)return false;const FIntPoint Pos=ObjectPosition(P,MapId,Obj);return FMath::Max(FMath::Abs(Pos.X-P.Tile.X),FMath::Abs(Pos.Y-P.Tile.Y))<=Radius;}
bool UNXTFieldGameplay::IsCollected(const FNXTProfile& P,const J& Pickup)const{return Has(P,PickFlag(Pickup))||(N(Pickup,TEXT("sourceFlag"))>0&&Has(P,SharedFlag(Pickup)));}
bool UNXTFieldGameplay::GroupReceived(const FNXTProfile& P,const FString& Group)const{for(const auto& V:A(Rules,TEXT("gifts"))){auto Gift=V->AsObject();if(S(Gift,TEXT("group"))==Group&&Has(P,TEXT("gift:")+S(Gift,TEXT("id"))))return true;}return false;}
bool UNXTFieldGameplay::IsObjectVisible(const FNXTProfile& P,const FString& MapId,int32 Id)const
{
 auto Obj=Object(MapId,Id);if(!Obj)return false;const FString Key=K(MapId,Id);
 if(N(Obj,TEXT("graphics"))==95&&Has(P,TEXT("cut:")+Key))return false;
 if(N(Obj,TEXT("graphics"))==96&&Has(P,TEXT("smash:")+Key))return false;
 const FString Story=S(Obj,TEXT("storyEvent"));if(!Story.IsEmpty()&&Has(P,TEXT("story:")+Story))return false;
 auto Rom=Data()?O(Data()->Root,TEXT("adventureRom")):nullptr;auto Pickup=O(O(Rom,TEXT("itemPickups")),Key);
 if(Pickup&&IsCollected(P,Pickup))return false;
 const int32 Graphics=N(Obj,TEXT("graphics"));if(Graphics==92||Graphics==98||Graphics==99)
  for(const auto& V:A(Rules,TEXT("gifts"))){auto G=V->AsObject();if(S(G,TEXT("map"))==MapId&&N(G,TEXT("npc"))==Id&&(Has(P,TEXT("gift:")+S(G,TEXT("id")))||(!S(G,TEXT("group")).IsEmpty()&&GroupReceived(P,S(G,TEXT("group"))))))return false;}
 return true;
}
TArray<V> UNXTFieldGameplay::TilePatches(const FNXTProfile& P,const FString& MapId)const
{
 TMap<FIntPoint,V> Result;auto Add=[&](const TArray<V>& Tiles){for(const auto& T:Tiles)Result.Add(Pt(T->AsObject()),T);};
 for(const auto& V:A(Catalog(),TEXT("doors"))){auto D=V->AsObject();if(S(D,TEXT("map"))==MapId&&Has(P,TEXT("door:")+S(D,TEXT("id"))))Add(A(D,TEXT("openTiles")));}
 for(const auto& V:A(Catalog(),TEXT("trainerDoors")))
 {
  auto D=V->AsObject();if(S(D,TEXT("map"))!=MapId)continue;TSet<int32> Defeated;
  auto Trainers=Data()?O(O(Data()->Root,TEXT("adventureRom")),TEXT("trainers")):nullptr;
  if(Trainers)for(const auto& Pair:Trainers->Values){auto T=Pair.Value->AsObject();if(S(T,TEXT("source"))==TEXT("kanto")&&Has(P,TEXT("trainer:")+FString(*Pair.Key)))Defeated.Add(N(T,TEXT("trainerId")));}
  bool Complete=true;for(const auto& Id:A(D,TEXT("requiredTrainerIds")))Complete&=Defeated.Contains(static_cast<int32>(Id->AsNumber()));if(Complete)Add(A(D,TEXT("openTiles")));
 }
 for(const auto& V:A(Catalog(),TEXT("mansionSwitches"))){auto D=V->AsObject();if(S(D,TEXT("map"))==MapId)Add(A(D,Has(P,NativeFlag(N(D,TEXT("sourceFlag"))))?TEXT("on"):TEXT("off")));}
 TArray<V> Rows;Result.GenerateValueArray(Rows);Rows.Sort([](const V& L,const V& R){const auto A=Pt(L->AsObject()),B=Pt(R->AsObject());return A.Y==B.Y?A.X<B.X:A.Y<B.Y;});return Rows;
}
bool UNXTFieldGameplay::Walkable(const FNXTProfile& P,const FString& MapId,FIntPoint To,bool bSurf,TOptional<int32> FromElevation,int32 FromBehavior)const
{
 auto M=Map(MapId);if(!Good(M,To))return false;
 bool Override=false,Blocked=false;const int32 Behavior=Tile(M,To,TEXT("behavior"),0);
 for(const auto& E:A(M,TEXT("objects")))
 {
  auto Obj=E->AsObject();const auto Pos=ObjectPosition(P,MapId,Obj);
  if(N(Obj,TEXT("graphics"))==97&&Pos!=Pt(Obj)&&Pt(Obj)==To)Override=true;
  if(Pos!=To)continue;const bool Visible=IsObjectVisible(P,MapId,N(Obj,TEXT("id")));
  if(!Visible&&(N(Obj,TEXT("graphics"))==95||N(Obj,TEXT("graphics"))==96||!S(Obj,TEXT("storyEvent")).IsEmpty()))Override=true;
  if(!Visible)continue;
  if(bSurf&&(UNXTWorldData::IsWaterBehavior(Behavior)||UNXTWorldData::IsWaterBehavior(FromBehavior)))Blocked=true;
  if(N(Obj,TEXT("graphics"))==95||N(Obj,TEXT("graphics"))==96||N(Obj,TEXT("graphics"))==97||!S(Obj,TEXT("storyEvent")).IsEmpty())Blocked=true;
 }
 for(const auto& T:TilePatches(P,MapId))if(Pt(T->AsObject())==To){if(N(T->AsObject(),TEXT("collision"))!=0)return false;Override=true;}
 return NXTWorldRules::CanEnter(Tile(M,To,TEXT("collision")),Behavior,Tile(M,To,TEXT("elevation"),0),
  FromElevation.IsSet()?FromElevation.GetValue():-1,FromBehavior,bSurf,Override,Blocked);
}
bool UNXTFieldGameplay::CanMove(const FNXTProfile& P,FIntPoint From,FIntPoint To,bool bIgnoreElevation)const
{return Walkable(P,P.MapId,To,P.bSurf,bIgnoreElevation?TOptional<int32>():TOptional<int32>(Tile(Map(P.MapId),From,TEXT("elevation"),0)),Tile(Map(P.MapId),From,TEXT("behavior"),0));}
bool UNXTFieldGameplay::IsSafariMap(const FString& Id)const{for(int32 I=63;I<=71;++I)if(Id==TEXT("kanto_1_")+FString::FromInt(I))return true;return false;}
void UNXTFieldGameplay::AfterTransition(FNXTProfile& P,const FString& Previous)const
{
 if(P.MapId==Previous)return;
 const int32 MapType=N(Map(P.MapId),TEXT("mapType"));if(MapType>=1&&MapType<=3)ClearEscape(P);
 for(auto It=P.FieldObjects.CreateIterator();It;++It)if(It.Key().StartsWith(Previous+TEXT(":")))It.RemoveCurrent();
 if(Previous==TEXT("kanto_12_4")&&P.FieldCounters.FindRef(TEXT("fossilSpecies"))>0)P.FieldCounters.Add(TEXT("fossilReady"),1);
 for(auto It=P.Flags.CreateIterator();It;++It)if(It->StartsWith(TEXT("rematch:")))It.RemoveCurrent();
 if(!B(Map(P.MapId),TEXT("bicycleAllowed")))P.bBicycle=false;
 if(!IsSafariMap(P.MapId)){P.SafariBalls=0;P.SafariSteps=0;P.Bag.Remove(TEXT("fr_safariball"));}
 Flag(P,TEXT("visited:")+P.MapId);
 if(!UNXTWorldData::IsWaterBehavior(Tile(Map(P.MapId),P.Tile,TEXT("behavior"),0))){P.bSurf=false;P.SurfPartner.Empty();}
}
bool UNXTFieldGameplay::PortalBlocked(const FNXTProfile& P,const FString& From,const FString& To,FString& Error)const
{
 FString Required,Reason;
 if(From==TEXT("kanto_3_8")&&To==TEXT("kanto_12_0")){Required=TEXT("fr_secretkey");Reason=TEXT("The Cinnabar Gym is locked. Find the Secret Key in Pokemon Mansion.");}
 if(From==TEXT("kanto_3_5")&&To==TEXT("kanto_1_4")){Required=TEXT("fr_ssticket");Reason=TEXT("Show the S.S. Ticket to board the S.S. Anne.");}
 if(To==TEXT("kanto_1_46")&&(From==TEXT("kanto_1_42")||From==TEXT("kanto_1_43")||From==TEXT("kanto_1_44")||From==TEXT("kanto_1_45"))){Required=TEXT("fr_liftkey");Reason=TEXT("The Rocket Hideout lift needs the Lift Key.");}
 if(!Required.IsEmpty()&&P.Bag.FindRef(Required)<=0){Error=Reason;return true;}
 if(To==TEXT("kanto_3_10")&&(From==TEXT("kanto_17_1")||From==TEXT("kanto_18_0")||From==TEXT("kanto_19_0")||From==TEXT("kanto_20_0"))&&P.FieldCounters.FindRef(TEXT("var:16482"))<1){Error=TEXT("The guard is thirsty. Bring Tea from Celadon Mansion to a gate guard.");return true;}
 if(IsSafariMap(To)&&(P.SafariSteps<=0||P.SafariBalls<=0)){Error=TEXT("Speak to the Safari Zone receptionist before entering.");return true;}
 return false;
}
void UNXTFieldGameplay::RecordEscape(FNXTProfile& P,const FString& Target)const
{
 if(Target==P.MapId||!EscapeAllowed(Map(Target))||EscapeAllowed(Map(P.MapId)))return;
 for(const auto& Pair:P.FieldObjects)if(Pair.Key.StartsWith(TEXT("escapeanchor:")))return;
 ClearEscape(P);P.FieldObjects.Add(TEXT("escapeanchor:")+P.MapId,P.Tile);P.FieldCounters.Add(TEXT("escapeSurf"),P.bSurf?1:0);
 const int32 Count=FMath::Min(32,FMath::Min3(P.ReturnMaps.Num(),P.ReturnInsideMaps.Num(),P.ReturnTiles.Num()));
 for(int32 I=0;I<Count;++I)P.FieldObjects.Add(TEXT("escapeReturn:")+FString::FromInt(I)+TEXT(":")+P.ReturnInsideMaps[I]+TEXT(":")+P.ReturnMaps[I],P.ReturnTiles[I]);
}
bool UNXTFieldGameplay::UseEscapeRope(FNXTProfile& P,const FString& Item,FString& Message)const
{
 if(!EscapeAllowed(Map(P.MapId)))return Reject(Message,TEXT("Escape Rope cannot be used on this map."));
 FString Target;FIntPoint Arrival=FIntPoint::ZeroValue;bool Surf=false,Recorded=false;
 auto Valid=[&](const FString& Id,FIntPoint Position,bool bWater){return Map(Id)&&!EscapeAllowed(Map(Id))&&Walkable(P,Id,Position,bWater);};
 for(const auto& Pair:P.FieldObjects)if(Pair.Key.StartsWith(TEXT("escapeanchor:")))
 {const FString Id=Pair.Key.Mid(13);const bool bWater=P.FieldCounters.FindRef(TEXT("escapeSurf"))>0;if(Valid(Id,Pair.Value,bWater)){Target=Id;Arrival=Pair.Value;Surf=bWater;Recorded=true;break;}}
 const int32 Count=FMath::Min3(P.ReturnMaps.Num(),P.ReturnInsideMaps.Num(),P.ReturnTiles.Num());
 if(Target.IsEmpty())for(int32 I=Count-1;I>=0;--I)if(Valid(P.ReturnMaps[I],P.ReturnTiles[I],false)){Target=P.ReturnMaps[I];Arrival=P.ReturnTiles[I];break;}
 // Legacy saves may recover only one already-visited outdoor exit at the
 // nearest depth, through reviewed static portal edges. Ambiguity fails closed.
 if(Target.IsEmpty())
 {
  TArray<FString> Pending{P.MapId};TSet<FString> Seen;
  for(int32 Depth=0;Depth<32&&!Pending.IsEmpty()&&Target.IsEmpty();++Depth)
  {
   TArray<FString> Next;TMap<FString,FIntPoint> Candidates;
   for(const FString& Id:Pending)
   {
    if(Seen.Contains(Id))continue;Seen.Add(Id);
    for(const auto& V:A(Map(Id),TEXT("warps")))
    {
     auto W=V->AsObject(),Access=O(W,TEXT("access"));const FString Dest=S(W,TEXT("target"));auto M=Map(Dest);auto Point=A(Access,TEXT("arrival"));
     if(!M||B(Access,TEXT("dynamic"))||Point.Num()!=2)continue;
     if(EscapeAllowed(M)){if(!Seen.Contains(Dest))Next.AddUnique(Dest);}
     else{const int32 Type=N(M,TEXT("mapType"));if(Type>=1&&Type<=3&&Has(P,TEXT("visited:")+Dest)&&Valid(Dest,Pt(Point),false)&&!Candidates.Contains(Dest))Candidates.Add(Dest,Pt(Point));}
    }
   }
   if(Candidates.Num()>1)return Reject(Message,TEXT("This older save has no unambiguous cave entrance. Exit and re-enter once; your Escape Rope was not used."));
   if(Candidates.Num()==1){for(const auto& Pair:Candidates){Target=Pair.Key;Arrival=Pair.Value;}break;}Pending=MoveTemp(Next);
  }
 }
 if(Target.IsEmpty())return Reject(Message,TEXT("This older save has no unambiguous cave entrance. Exit and re-enter once; your Escape Rope was not used."));
 FNXTProfile Candidate=P;Candidate.ReturnMaps.Empty();Candidate.ReturnInsideMaps.Empty();Candidate.ReturnTiles.Empty();
 if(Recorded)
 {
  struct FReturn {int32 Index;FString Inside;FString Outside;FIntPoint Tile;};TArray<FReturn> Returns;
  for(const auto& Pair:P.FieldObjects)if(Pair.Key.StartsWith(TEXT("escapeReturn:")))
  {TArray<FString> Fields;Pair.Key.Mid(13).ParseIntoArray(Fields,TEXT(":"),false);if(Fields.Num()!=3)continue;const int32 Index=FCString::Atoi(*Fields[0]);if(Index<0||Index>=32||!Map(Fields[1])||!Map(Fields[2]))continue;Returns.Add({Index,Fields[1],Fields[2],Pair.Value});}
  Returns.Sort([](const FReturn& A,const FReturn& B){return A.Index<B.Index;});
  for(const auto& Row:Returns){Candidate.ReturnInsideMaps.Add(Row.Inside);Candidate.ReturnMaps.Add(Row.Outside);Candidate.ReturnTiles.Add(Row.Tile);}
 }
 const FString Previous=Candidate.MapId;Candidate.MapId=Target;Candidate.Tile=Arrival;Candidate.bSurf=Surf&&UNXTWorldData::IsWaterBehavior(Tile(Map(Target),Arrival,TEXT("behavior"),0));Candidate.bBicycle=false;Candidate.SurfPartner.Empty();
 if(Candidate.bSurf)for(const auto& C:Candidate.Party){bool Water=false;for(const auto& Type:A(O(O(Data()->Root,TEXT("species")),C.Species),TEXT("types")))Water|=static_cast<int32>(Type->AsNumber())==11;if(Water){Candidate.SurfPartner=C.Id;break;}}
 if(!ValidateLiveSurf(Candidate,Message))return false;AfterTransition(Candidate,Previous);ClearEscape(Candidate);RefreshProfile(Candidate);Candidate.Bag.FindOrAdd(Item)--;P=MoveTemp(Candidate);
 Message=TEXT("Used Escape Rope and returned safely to the recorded entrance.");return true;
}
bool UNXTFieldGameplay::Relocate(FNXTProfile& P,const FString& Id,FIntPoint Pos,FString& Error,bool bClearReturns)const
{
 auto M=Map(Id);if(!M||!B(M,TEXT("playable"),true))return Reject(Error,TEXT("This map has no playable area."));
 if(!Walkable(P,Id,Pos,false))
 {
  bool Found=false;int32 Best=MAX_int32;FIntPoint Result=Pos;
  for(int32 Y=FMath::Max(0,Pos.Y-4);Y<FMath::Min(N(M,TEXT("height")),Pos.Y+5);++Y)for(int32 X=FMath::Max(0,Pos.X-4);X<FMath::Min(N(M,TEXT("width")),Pos.X+5);++X)
   if(Walkable(P,Id,FIntPoint(X,Y),false)){const int32 D=FMath::Abs(X-Pos.X)+FMath::Abs(Y-Pos.Y);if(D<Best){Best=D;Result=FIntPoint(X,Y);Found=true;}}
  if(!Found)return Reject(Error,TEXT("The destination has no safe arrival tile."));Pos=Result;
 }
 const FString Previous=P.MapId;RecordEscape(P,Id);P.MapId=Id;P.Tile=Pos;P.bSurf=false;P.SurfPartner.Empty();
 if(bClearReturns){P.ReturnInsideMaps.Empty();P.ReturnMaps.Empty();P.ReturnTiles.Empty();}
 AfterTransition(P,Previous);return true;
}
bool UNXTFieldGameplay::ResolveTransition(FNXTProfile& P,int32 DX,int32 DY,FString& Error,bool* bPortalTransition)
{
 if(bPortalTransition)*bPortalTransition=false;
 if(!GetWorld()||GetWorld()->GetNetMode()==NM_Client||FMath::Abs(DX)+FMath::Abs(DY)!=1)return false;
 auto M=Map(P.MapId);if(!M)return false;const FString Previous=P.MapId;const FIntPoint From=P.Tile;
 const int32 Dir=DY>0?0:DY<0?1:DX<0?2:3;P.FieldCounters.Add(TEXT("facing"),Dir);
 FIntPoint To=From+FIntPoint(DX,DY);
 if(!Good(M,To))
 {
  const int32 Connection=DY>0?1:DY<0?2:DX<0?3:4;
  for(const auto& V:A(M,TEXT("connections")))
  {
   auto C=V->AsObject();if(N(C,TEXT("direction"))!=Connection)continue;const FString Target=S(C,TEXT("target"));auto Next=Map(Target);if(!Next)continue;
   FIntPoint Arrival=To;const int32 Offset=N(C,TEXT("offset"));
   if(DY>0){Arrival.Y=0;Arrival.X-=Offset;}else if(DY<0){Arrival.Y=N(Next,TEXT("height"))-1;Arrival.X-=Offset;}else if(DX<0){Arrival.X=N(Next,TEXT("width"))-1;Arrival.Y-=Offset;}else{Arrival.X=0;Arrival.Y-=Offset;}
   if(PortalBlocked(P,Previous,Target,Error))return false;
   if(Walkable(P,Target,Arrival,P.bSurf)){RecordEscape(P,Target);if(bPortalTransition)*bPortalTransition=true;P.MapId=Target;P.Tile=Arrival;AfterTransition(P,Previous);return true;}
  }return false;
 }
 const int32 Behavior=Tile(M,To,TEXT("behavior"),0);const int32 Ledge=DX>0?56:DX<0?57:DY<0?58:59;
 const bool bJump=!P.bSurf&&Behavior==Ledge;if(bJump)To+=FIntPoint(DX,DY);
 // Only reviewed access descriptors can activate doors. Ordinary-floor warps
 // without an access descriptor are inert, as in the supplied portal planner.
 const FString Direction=DY>0?TEXT("down"):DY<0?TEXT("up"):DX<0?TEXT("left"):TEXT("right");
 if(!bJump)for(const auto& V:A(M,TEXT("warps")))
 {
  auto W=V->AsObject();auto Access=O(W,TEXT("access"));if(Pt(W)!=To||!Access||!In(A(Access,TEXT("directions")),Direction))continue;
  const int32 Depth=FMath::Min3(P.ReturnMaps.Num(),P.ReturnInsideMaps.Num(),P.ReturnTiles.Num());
  P.ReturnMaps.SetNum(Depth);P.ReturnInsideMaps.SetNum(Depth);P.ReturnTiles.SetNum(Depth);
  FString Target;FIntPoint Arrival;int32 Consume=-1;
  if(B(Access,TEXT("dynamic")))
  {
   for(int32 I=Depth-1;I>=0;--I)if(P.ReturnInsideMaps[I]==Previous){Consume=I;break;}
   if(Consume<0)return Reject(Error,TEXT("This shared room has no saved entrance. Return home, then enter through the building door."));
   Target=P.ReturnMaps[Consume];Arrival=P.ReturnTiles[Consume];
  }
  else{Target=S(W,TEXT("target"));Arrival=Pt(A(Access,TEXT("arrival")));if(!Map(Target)||!Walkable(P,Target,Arrival,false))continue;}
  if(PortalBlocked(P,Previous,Target,Error))return false;
  if(!Walkable(P,Target,Arrival,false))return Reject(Error,TEXT("The saved exit is no longer safe."));
  RecordEscape(P,Target);
  if(Consume<0)for(int32 I=Depth-1;I>=0;--I)if(P.ReturnInsideMaps[I]==Previous&&P.ReturnMaps[I]==Target){Consume=I;break;}
  if(Consume>=0){P.ReturnMaps.SetNum(Consume);P.ReturnInsideMaps.SetNum(Consume);P.ReturnTiles.SetNum(Consume);}
  bool Dynamic=false;for(const auto& Exit:A(Map(Target),TEXT("warps")))Dynamic|=B(O(Exit->AsObject(),TEXT("access")),TEXT("dynamic"));
  if(Target!=Previous&&Dynamic&&!P.ReturnInsideMaps.Contains(Target))
  {
   if(!Walkable(P,Previous,From,false))return false;
   if(P.ReturnMaps.Num()>=32){P.ReturnMaps.RemoveAt(0);P.ReturnInsideMaps.RemoveAt(0);P.ReturnTiles.RemoveAt(0);}
   P.ReturnInsideMaps.Add(Target);P.ReturnMaps.Add(Previous);P.ReturnTiles.Add(From);
  }
  if(bPortalTransition)*bPortalTransition=true;P.MapId=Target;P.Tile=Arrival;P.bSurf=false;P.SurfPartner.Empty();AfterTransition(P,Previous);return true;
 }
 if(!CanMove(P,From,To,bJump))return false;
 P.Tile=To;if(P.bSurf&&!UNXTWorldData::IsWaterBehavior(Tile(M,To,TEXT("behavior"),0))){P.bSurf=false;P.SurfPartner.Empty();}
 return true;
}
void UNXTFieldGameplay::Observe(FNXTProfile& P,const FString& Species,bool bCaught,const FString& Variety)const
{
 if(!Data()||!O(O(Data()->Root,TEXT("species")),Species))return;
 Flag(P,TEXT("seen:")+Species);if(bCaught)Flag(P,TEXT("caught:")+Species);
 const TArray<FString> Kinds={TEXT("normal"),TEXT("ancient"),TEXT("metallic"),TEXT("shiny"),TEXT("mystic"),TEXT("shadow")};const FString Kind=Kinds.Contains(Variety)?Variety:FString(TEXT("normal"));
 Flag(P,TEXT("seenvar:")+Species+TEXT(":")+Kind);if(bCaught)Flag(P,TEXT("caughtvar:")+Species+TEXT(":")+Kind);
}
bool UNXTFieldGameplay::ValidateLiveSurf(const FNXTProfile& P,FString& Error)const
{
 if(!UNXTWorldData::IsWaterBehavior(Tile(Map(P.MapId),P.Tile,TEXT("behavior"),0)))return true;
 const FString Badge=IsKanto(P.MapId)?TEXT("kanto_5"):TEXT("johto_4");if(!P.Badges.Contains(Badge))return Reject(Error,TEXT("Earn this region's Surf badge before entering its water."));
 bool Partner=false;for(const auto& C:P.Party)for(const auto& T:A(O(O(Data()->Root,TEXT("species")),C.Species),TEXT("types")))if(static_cast<int32>(T->AsNumber())==11)Partner=true;
 if(!Partner)return Reject(Error,TEXT("Keep a Water-type Pokemon in your party while Surfing. Step onto land first."));
 if(!P.bSurf||!Walkable(P,P.MapId,P.Tile,true))return Reject(Error,TEXT("Enter the water from a safe shoreline using Surf."));return true;
}
void UNXTFieldGameplay::RecoverAfterDefeat(FNXTProfile& P)const
{
 if(!Data()||!Data()->Root)return;
 // Saved return entries are current-state destinations, never a movement history.
 TArray<FString> Outside,Inside;TArray<FIntPoint> Positions;
 const int32 Count=FMath::Min3(P.LastCenterReturnMaps.Num(),P.LastCenterReturnInsideMaps.Num(),P.LastCenterReturnTiles.Num());
 for(int32 I=FMath::Max(0,Count-32);I<Count;++I)
  if(Map(P.LastCenterReturnMaps[I])&&Map(P.LastCenterReturnInsideMaps[I])&&!Inside.Contains(P.LastCenterReturnInsideMaps[I])&&Walkable(P,P.LastCenterReturnMaps[I],P.LastCenterReturnTiles[I],false))
  {Outside.Add(P.LastCenterReturnMaps[I]);Inside.Add(P.LastCenterReturnInsideMaps[I]);Positions.Add(P.LastCenterReturnTiles[I]);}
 FString Destination=P.LastCenterMap;auto Center=O(O(Data()->Root,TEXT("centers")),Destination);auto DestinationMap=Map(Destination);
 bool NeedsReturn=false;for(const auto& W:A(DestinationMap,TEXT("warps")))NeedsReturn|=B(O(W->AsObject(),TEXT("access")),TEXT("dynamic"));
 const bool ValidCenter=Center&&DestinationMap&&(!NeedsReturn||Inside.Contains(Destination));
 FIntPoint Point=P.LastCenterTile;
 if(!ValidCenter)
 {
  Destination=S(O(Data()->Root,TEXT("homes")),P.Region,P.Region==TEXT("Johto")?TEXT("johto_3_0"):TEXT("kanto_3_0"));
  if(!Map(Destination))Destination=P.Region==TEXT("Johto")?TEXT("kanto_3_0"):TEXT("johto_3_0");
  if(!Map(Destination))Destination=P.MapId;
  Outside.Empty();Inside.Empty();Positions.Empty();Point=Data()->SpawnTile(Destination);
 }
 else if(!Walkable(P,Destination,Point,false))
 {
  const auto& Respawn=A(Center,TEXT("respawn"));Point=Respawn.Num()==2?FIntPoint(static_cast<int32>(Respawn[0]->AsNumber()),static_cast<int32>(Respawn[1]->AsNumber())):Data()->SpawnTile(Destination);
  if(!Walkable(P,Destination,Point,false))Point=Data()->SpawnTile(Destination);
 }
 const FString Previous=P.MapId;P.MapId=Destination;P.Tile=Point;P.ReturnMaps=MoveTemp(Outside);P.ReturnInsideMaps=MoveTemp(Inside);P.ReturnTiles=MoveTemp(Positions);P.bSurf=false;P.bBicycle=false;P.SurfPartner.Empty();AfterTransition(P,Previous);RefreshProfile(P);
}
void UNXTFieldGameplay::RefreshProfile(FNXTProfile& P)const
{
 if(!Data())return;Flag(P,TEXT("visited:")+P.MapId);
 for(const auto& C:P.Party)Observe(P,C.Species,true,C.Variety);for(const auto& C:P.Storage)Observe(P,C.Species,true,C.Variety);
 for(const auto& V:A(O(Data()->Root,TEXT("adventure")),TEXT("storyEvents")))
 {
  auto E=V->AsObject();if(!B(E,TEXT("awardItemOnBadge")))continue;
  const FString Item=S(E,TEXT("requiredItem")),Badge=S(E,TEXT("requiredBadge"));
  if(P.Badges.Contains(Badge))P.Bag.Add(Item,1);else P.Bag.Remove(Item);
 }
 bool Berry=Has(P,NativeFlag(2119))||P.Bag.FindRef(ItemKey(365))>0,Machine=P.Bag.FindRef(ItemKey(364))>0;
 auto Items=O(Data()->Root,TEXT("items"));for(const auto& Row:P.Bag)
 {
  auto Def=O(Items,Row.Key);if(Row.Value<=0||S(Def,TEXT("source"))!=TEXT("kanto"))continue;
  if(N(Def,TEXT("pocket"))==5)Berry=true;if(N(Def,TEXT("pocket"))==4)Machine=true;
 }
 if(Berry){Flag(P,NativeFlag(2119));const FString Key=ItemKey(365);if(!Key.IsEmpty())P.Bag.Add(Key,1);}
 if(Machine){const FString Key=ItemKey(364);if(!Key.IsEmpty())P.Bag.Add(Key,1);}
 // Normalize the bounded stack while preserving the first owner's exterior.
 TArray<FString> Inside,Outside;TArray<FIntPoint> Positions;
 const int32 Count=FMath::Min3(P.ReturnInsideMaps.Num(),P.ReturnMaps.Num(),P.ReturnTiles.Num());
 for(int32 I=FMath::Max(0,Count-32);I<Count;++I)
  if(Map(P.ReturnInsideMaps[I])&&Map(P.ReturnMaps[I])&&!Inside.Contains(P.ReturnInsideMaps[I])&&Walkable(P,P.ReturnMaps[I],P.ReturnTiles[I],false))
  {Inside.Add(P.ReturnInsideMaps[I]);Outside.Add(P.ReturnMaps[I]);Positions.Add(P.ReturnTiles[I]);}
 P.ReturnInsideMaps=MoveTemp(Inside);P.ReturnMaps=MoveTemp(Outside);P.ReturnTiles=MoveTemp(Positions);
 P.SafariBalls=FMath::Clamp(P.SafariBalls,0,30);P.SafariSteps=FMath::Clamp(P.SafariSteps,0,600);P.Coins=FMath::Clamp(P.Coins,0,9999);
 if(!IsSafariMap(P.MapId)){P.SafariSteps=0;P.SafariBalls=0;P.Bag.Remove(TEXT("fr_safariball"));}
 auto ClearSurf=[&](){P.bSurf=false;P.SurfPartner.Empty();for(auto It=P.FieldObjects.CreateIterator();It;++It)if(It.Key().StartsWith(TEXT("surfanchor:")))It.RemoveCurrent();};
 const bool Water=UNXTWorldData::IsWaterBehavior(Tile(Map(P.MapId),P.Tile,TEXT("behavior"),0));
 if(!Water){ClearSurf();return;}
 const FString Badge=IsKanto(P.MapId)?TEXT("kanto_5"):TEXT("johto_4");FString Partner;
 for(const auto& C:P.Party)for(const auto& T:A(O(O(Data()->Root,TEXT("species")),C.Species),TEXT("types")))if(static_cast<int32>(T->AsNumber())==11&&(Partner.IsEmpty()||C.Id==P.SurfPartner))Partner=C.Id;
 if(P.bSurf&&P.Badges.Contains(Badge)&&!Partner.IsEmpty()&&Walkable(P,P.MapId,P.Tile,true)){P.SurfPartner=Partner;P.bBicycle=false;return;}
 // Detached saves recover to their validated launch shore first. Otherwise use
 // the connected water component, preserving native elevation/obstacle rules.
 // Live trades/item operations must call ValidateLiveSurf before this repair.
 auto SafeLand=[&](const FString& Id,FIntPoint Position){const int32 Behavior=Tile(Map(Id),Position,TEXT("behavior"),0);return Good(Map(Id),Position)&&!UNXTWorldData::IsWaterBehavior(Behavior)&&!(Behavior>=56&&Behavior<=59)&&Walkable(P,Id,Position,false);};
 FString SafeMap;FIntPoint SafeTile=FIntPoint::ZeroValue;
 for(const auto& Pair:P.FieldObjects)if(Pair.Key.StartsWith(TEXT("surfanchor:"))&&SafeLand(Pair.Key.Mid(11),Pair.Value)){SafeMap=Pair.Key.Mid(11);SafeTile=Pair.Value;break;}
 auto M=Map(P.MapId);TArray<FIntPoint> Pending;TSet<FIntPoint> Seen;
 if(SafeMap.IsEmpty()&&Good(M,P.Tile)){Pending.Add(P.Tile);Seen.Add(P.Tile);}
 for(int32 Read=0;Read<Pending.Num()&&SafeMap.IsEmpty();++Read)
 {
  const auto From=Pending[Read];for(const FIntPoint Delta:TArray<FIntPoint>{FIntPoint(0,-1),FIntPoint(1,0),FIntPoint(0,1),FIntPoint(-1,0)})
  {
   const auto To=From+Delta;if(Seen.Contains(To)||!Good(M,To))continue;Seen.Add(To);const int32 Behavior=Tile(M,To,TEXT("behavior"),0);
   if(Behavior>=56&&Behavior<=59)continue;if(!Walkable(P,P.MapId,To,true,Tile(M,From,TEXT("elevation"),0),Tile(M,From,TEXT("behavior"),0)))continue;
   if(!UNXTWorldData::IsWaterBehavior(Behavior)){SafeMap=P.MapId;SafeTile=To;break;}Pending.Add(To);
  }
 }
 const FString Home=P.Region==TEXT("Johto")?TEXT("johto_3_0"):TEXT("kanto_3_0");
 if(SafeMap.IsEmpty())
 {
  auto H=Map(Home);const auto Spawn=Data()->SpawnTile(Home);int32 Best=MAX_int32;
  for(int32 X=0;X<N(H,TEXT("width"));++X)for(int32 Y=0;Y<N(H,TEXT("height"));++Y)if(SafeLand(Home,FIntPoint(X,Y)))
  {const int32 Distance=FMath::Abs(X-Spawn.X)+FMath::Abs(Y-Spawn.Y);if(Distance<Best){Best=Distance;SafeMap=Home;SafeTile=FIntPoint(X,Y);}}
 }
 ClearSurf();P.bBicycle=false;
 if(!SafeMap.IsEmpty())
 {
  const FString Previous=P.MapId;P.MapId=SafeMap;P.Tile=SafeTile;P.FieldCounters.Add(TEXT("facing"),0);
  if(P.MapId==Home){P.ReturnMaps.Empty();P.ReturnInsideMaps.Empty();P.ReturnTiles.Empty();}AfterTransition(P,Previous);
 }

}
void UNXTFieldGameplay::FinishSafari(FNXTProfile& P)const
{
 const FString Previous=P.MapId;P.SafariBalls=0;P.SafariSteps=0;P.Bag.Remove(TEXT("fr_safariball"));P.MapId=TEXT("kanto_11_0");P.Tile=FIntPoint(4,4);P.bSurf=false;P.bBicycle=false;P.SurfPartner.Empty();P.ReturnMaps.Empty();P.ReturnInsideMaps.Empty();P.ReturnTiles.Empty();AfterTransition(P,Previous);
}
void UNXTFieldGameplay::OnStep(FNXTProfile& P,FNXTBattleView& Battle,FString& Message)
{
 if(!GetWorld()||GetWorld()->GetNetMode()==NM_Client)return;
 P.FieldCounters.Add(TEXT("repelProtectedStep"),P.RepelSteps>0?1:0);
 if(P.RepelSteps>0){--P.RepelSteps;if(P.RepelSteps==0)Message=TEXT("The Repel wore off.");}
 if(P.Bag.FindRef(TEXT("fr_vsseeker"))>0)P.FieldCounters.Add(TEXT("vsSeekerCharge"),FMath::Clamp(P.FieldCounters.FindRef(TEXT("vsSeekerCharge"))+1,0,100));
 if(IsSafariMap(P.MapId)&&P.SafariSteps>0){--P.SafariSteps;if(P.SafariSteps<=0||P.SafariBalls<=0){FinishSafari(P);Message=TEXT("Ding-dong! Your Safari Game is over. You returned to reception.");}}
 Flag(P,TEXT("visited:")+P.MapId);
}
void UNXTFieldGameplay::OnBattleWon(FNXTProfile& P,const FString& EncounterId,bool bCaptured)
{
 if(EncounterId.StartsWith(TEXT("story:")))
 {
  const FString Id=EncounterId.Mid(6);for(const auto& V:A(O(Data()->Root,TEXT("adventure")),TEXT("storyEvents")))
  {auto E=V->AsObject();if(S(E,TEXT("id"))==Id&&S(E,TEXT("map"))==P.MapId){Flag(P,TEXT("story:")+Id);break;}}
 }
 RefreshProfile(P);
 if(IsSafariMap(P.MapId)&&P.SafariBalls<=0)FinishSafari(P);
}
bool UNXTFieldGameplay::Collect(FNXTProfile& P,const J& Pickup,FString& Message)const
{
 if(!Pickup||S(Pickup,TEXT("map"))!=P.MapId)return Reject(Message,TEXT("That field item is unavailable."));
 if(IsCollected(P,Pickup))return Reject(Message,TEXT("You already collected this field item."));
 const int32 Quantity=N(Pickup,TEXT("quantity"));if(Quantity<1||Quantity>999)return Reject(Message,TEXT("This pickup has invalid quantity data."));
 const FString Item=S(Pickup,TEXT("item"));
 if(S(Pickup,TEXT("rewardType"))==TEXT("coins"))
 {
  if(P.Bag.FindRef(ItemKey(260))<=0)return Reject(Message,TEXT("You need the Coin Case to collect these coins."));
  if(P.Coins+Quantity>9999)return Reject(Message,TEXT("Make room in the Coin Case first."));P.Coins+=Quantity;Message=FString::Printf(TEXT("Collected %d coins."),Quantity);
 }
 else
 {
  auto Def=O(O(Data()->Root,TEXT("items")),Item);if(!Def)return Reject(Message,TEXT("This pickup item is unavailable."));
  if(P.Bag.FindRef(Item)+Quantity>999)return Reject(Message,TEXT("Make room in your Bag before collecting this item."));
  P.Bag.FindOrAdd(Item)+=Quantity;Message=FString::Printf(TEXT("Collected %d %s."),Quantity,*S(Def,TEXT("name"),Item));
 }
 Flag(P,PickFlag(Pickup));if(N(Pickup,TEXT("sourceFlag"))>0){Flag(P,SharedFlag(Pickup));if(IsKanto(P.MapId))Flag(P,NativeFlag(N(Pickup,TEXT("sourceFlag"))));}
 RefreshProfile(P);return true;
}
FString UNXTFieldGameplay::GiftReason(const FNXTProfile& P,const J& G)const
{
 if(Has(P,TEXT("gift:")+S(G,TEXT("id"))))return TEXT("Already received.");
 if(!S(G,TEXT("group")).IsEmpty()&&GroupReceived(P,S(G,TEXT("group"))))return TEXT("You already chose a reward from this event.");
 if(!S(G,TEXT("requiredGiftGroup")).IsEmpty()&&!GroupReceived(P,S(G,TEXT("requiredGiftGroup"))))return TEXT("Help Lostelle in Berry Forest first.");
 const FString Badge=S(G,TEXT("badge"));if(!Badge.IsEmpty()&&!P.Badges.Contains(Badge))return TEXT("Earn ")+S(O(O(Data()->Root,TEXT("adventure")),TEXT("badgeNames")),Badge,Badge)+TEXT(" first.");
 for(const auto& T:A(G,TEXT("trainers")))if(!Has(P,TEXT("trainer:")+T->AsString()))return TEXT("Defeat the required native trainers first.");
 TSet<FString> Species;auto Dex=O(Data()->Root,TEXT("species"));
 for(const FString& F:P.Flags)if(F.StartsWith(TEXT("caught:"))){auto D=O(Dex,F.Mid(7));FString Id=N(D,TEXT("nationalDex"),N(D,TEXT("dexNumber")))>0?FString::FromInt(N(D,TEXT("nationalDex"),N(D,TEXT("dexNumber")))):S(D,TEXT("name"),F.Mid(7));Species.Add(Id);}
 if(Species.Num()<N(G,TEXT("caughtCount")))return FString::Printf(TEXT("Register %d caught species first."),N(G,TEXT("caughtCount")));
 if(B(G,TEXT("berryPouchRequired"))&&!Has(P,NativeFlag(2119))&&P.Bag.FindRef(ItemKey(365))<=0)return TEXT("Obtain a Berry and Berry Pouch first.");
 for(const FString& Set:TArray<FString>{TEXT("requiredItems"),TEXT("consumeItems")})if(auto Costs=O(G,Set))for(const auto& C:Costs->Values)
 {const FString Item=ItemKey(FCString::Atoi(*C.Key));if(P.Bag.FindRef(Item)<static_cast<int32>(C.Value->AsNumber()))return TEXT("Bring ")+S(O(O(Data()->Root,TEXT("items")),Item),TEXT("name"),Item)+TEXT(" first.");}
 const FString Item=S(G,TEXT("item"));auto Definition=O(O(Data()->Root,TEXT("items")),Item);const int32 Max=B(Definition,TEXT("keyItem"))?1:999;
 if(P.Bag.FindRef(Item)+N(G,TEXT("quantity"))>Max)return TEXT("Make room in your Bag first.");return FString();
}
bool UNXTFieldGameplay::Gift(FNXTProfile& P,const FString& Id,FString& Message)const
{
 J G;for(const auto& V:A(Rules,TEXT("gifts")))if(S(V->AsObject(),TEXT("id"))==Id){G=V->AsObject();break;}
 if(!G||!Near(P,S(G,TEXT("map")),N(G,TEXT("npc"))))return Reject(Message,TEXT("Speak to this gift's NPC first."));
 Message=GiftReason(P,G);if(!Message.IsEmpty())return false;
 if(auto Costs=O(G,TEXT("consumeItems")))for(const auto& C:Costs->Values){const FString Item=ItemKey(FCString::Atoi(*C.Key));P.Bag.FindOrAdd(Item)-=static_cast<int32>(C.Value->AsNumber());if(P.Bag.FindRef(Item)<=0)P.Bag.Remove(Item);}
 P.Bag.FindOrAdd(S(G,TEXT("item")))+=N(G,TEXT("quantity"));Flag(P,TEXT("gift:")+Id);
 for(const auto& V:A(G,TEXT("sourceFlags")))Flag(P,NativeFlag(static_cast<int32>(V->AsNumber())));
 RefreshProfile(P);Message=TEXT("Received ")+S(G,TEXT("name"))+TEXT(". Your character's gift receipt is saved.");return true;
}
int32 UNXTFieldGameplay::GoalCurrent(const FNXTProfile& P,const J& Goal)const
{
 return NXTJournal::GoalCurrent(P,Goal);
}
bool UNXTFieldGameplay::Claim(FNXTProfile& P,const FString& Id,FString& Message)const
{
 J G;for(const auto& V:A(O(Data()->Root,TEXT("adventure")),TEXT("goals")))if(S(V->AsObject(),TEXT("id"))==Id){G=V->AsObject();break;}
 if(!G)return Reject(Message,TEXT("This journal objective is unavailable."));if(Has(P,TEXT("claim:")+Id))return Reject(Message,TEXT("This objective reward was already claimed."));
 if(GoalCurrent(P,G)<N(G,TEXT("target")))return Reject(Message,TEXT("Finish the objective before claiming its reward."));
 auto Reward=O(G,TEXT("reward"));const int32 Money=N(Reward,TEXT("money"));if(static_cast<int64>(P.Money)+Money>999999999LL)return Reject(Message,TEXT("Spend some money before claiming this reward."));
 auto Items=O(Reward,TEXT("items"));if(Items)for(const auto& E:Items->Values)if(!O(O(Data()->Root,TEXT("items")),FString(*E.Key))||P.Bag.FindRef(FString(*E.Key))+E.Value->AsNumber()>999)return Reject(Message,TEXT("Make room in your Bag first."));
 P.Money+=Money;if(Items)for(const auto& E:Items->Values)P.Bag.FindOrAdd(FString(*E.Key))+=static_cast<int32>(E.Value->AsNumber());Flag(P,TEXT("claim:")+Id);RefreshProfile(P);Message=TEXT("Objective reward received.");return true;
}
bool UNXTFieldGameplay::Obstacle(FNXTProfile& P,const FString& Action,int32 Id,FString& Message)
{
 auto Obj=Object(P.MapId,Id);if(!Obj||!Near(P,P.MapId,Id))return Reject(Message,TEXT("Move beside that obstacle first."));
 const FString Key=K(P.MapId,Id);const int32 G=N(Obj,TEXT("graphics"));
 if(Action==TEXT("cut"))
 {
  if(G!=95)return Reject(Message,TEXT("Cut only clears small HM trees."));
  if(!P.Badges.Contains(IsKanto(P.MapId)?TEXT("kanto_2"):TEXT("johto_2")))return Reject(Message,TEXT("Earn the Cascade Badge in Kanto or Hive Badge in Johto before using Cut."));
  if(!IsObjectVisible(P,P.MapId,Id))return Reject(Message,TEXT("This tree is already cleared."));
  Flag(P,TEXT("cut:")+Key);Message=TEXT("You used Cut. The path is cleared for your character.");return true;
 }
 if(!IsKanto(P.MapId))return Reject(Message,TEXT("These Strength and Rock Smash licences apply in Kanto."));
 if(P.bSurf)return Reject(Message,TEXT("Step onto dry land before using this field action."));
 const bool Smash=Action==TEXT("smash");if(G!=(Smash?96:97))return Reject(Message,TEXT("This object does not support that field action."));
 if(!P.Badges.Contains(Smash?TEXT("kanto_6"):TEXT("kanto_4")))return Reject(Message,Smash?TEXT("Earn the Marsh Badge to use Rock Smash."):TEXT("Earn the Rainbow Badge to use Strength."));
 if(!IsObjectVisible(P,P.MapId,Id))return Reject(Message,TEXT("This rock is already cleared."));
 const FIntPoint Pos=ObjectPosition(P,P.MapId,Obj),Delta=Pos-P.Tile;if(FMath::Abs(Delta.X)+FMath::Abs(Delta.Y)!=1)return Reject(Message,TEXT("Stand directly beside the obstacle."));
 if(Smash){Flag(P,TEXT("smash:")+Key);Message=TEXT("You smashed the rock. This clearance is saved for your character.");return true;}
 const FIntPoint To=Pos+Delta;auto M=Map(P.MapId);const int32 Behavior=Tile(M,To,TEXT("behavior"),0);
 if(!Good(M,To)||UNXTWorldData::IsWaterBehavior(Behavior)||(Behavior>=56&&Behavior<=59))return Reject(Message,TEXT("The boulder needs solid, level ground."));
 for(const auto& W:A(M,TEXT("warps")))if(Pt(W->AsObject())==To)return Reject(Message,TEXT("A boulder cannot be pushed into a door or ladder."));
 for(const auto& V:A(M,TEXT("objects"))){auto Other=V->AsObject();if(N(Other,TEXT("id"))!=Id&&IsObjectVisible(P,P.MapId,N(Other,TEXT("id")))&&ObjectPosition(P,P.MapId,Other)==To)return Reject(Message,TEXT("Another object blocks the boulder."));}
 if(!Walkable(P,P.MapId,To,false,Tile(M,Pos,TEXT("elevation"),0),Tile(M,Pos,TEXT("behavior"),0)))return Reject(Message,TEXT("There is not enough room to push the boulder."));
 P.FieldObjects.Add(Key,To);P.Tile=Pos;P.FieldCounters.Add(TEXT("facing"),Delta.X>0?3:Delta.X<0?2:Delta.Y<0?1:0);Message=TEXT("You pushed the boulder. Boulders reset when you leave this map.");return true;
}
bool UNXTFieldGameplay::BeginStory(FNXTProfile& P,FNXTBattleView& Battle,int32 Id,FString& Message)
{
 auto Obj=Object(P.MapId,Id);if(!Obj||!Near(P,P.MapId,Id))return Reject(Message,TEXT("Move beside the story obstacle first."));
 const FString Story=S(Obj,TEXT("storyEvent"));J Event;
 for(const auto& V:A(O(Data()->Root,TEXT("adventure")),TEXT("storyEvents")))if(S(V->AsObject(),TEXT("id"))==Story&&S(V->AsObject(),TEXT("map"))==P.MapId&&N(V->AsObject(),TEXT("npc"))==Id){Event=V->AsObject();break;}
 if(!Event)return Reject(Message,TEXT("This object has no reviewed story encounter."));if(Has(P,TEXT("story:")+Story))return Reject(Message,TEXT("This route is already clear for your character."));
 const FString Badge=S(Event,TEXT("requiredBadge")),Item=S(Event,TEXT("requiredItem"));
 if(!Badge.IsEmpty()&&!P.Badges.Contains(Badge))return Reject(Message,TEXT("Earn the required regional badge before this encounter."));
 if(!Item.IsEmpty()&&P.Bag.FindRef(Item)<=0){Message=TEXT("You need the ")+S(Event,TEXT("itemName"),Item)+TEXT(" first.");return false;}
 if(!Healthy(P))return Reject(Message,TEXT("Your party needs healing."));
 if(!GetGameInstance()->GetSubsystem<UNXTGameplay>()->BeginEncounter(P,Battle,S(Event,TEXT("species")),N(Event,TEXT("level")),TEXT("story:")+Story,false))return Reject(Message,TEXT("The story battle could not start."));
 Message=S(Event,TEXT("description"));return true;
}
bool UNXTFieldGameplay::Surf(FNXTProfile& P,FString& Message)
{
 if(P.bSurf)return Reject(Message,TEXT("You are already Surfing. Step onto dry land to dismount."));
 const FString Badge=IsKanto(P.MapId)?TEXT("kanto_5"):TEXT("johto_4");if(!P.Badges.Contains(Badge))return Reject(Message,TEXT("Earn the Soul Badge in Kanto or Fog Badge in Johto to Surf here."));
 FString Partner;for(const auto& C:P.Party){for(const auto& T:A(O(O(Data()->Root,TEXT("species")),C.Species),TEXT("types")))if(static_cast<int32>(T->AsNumber())==11){Partner=C.Id;break;}if(!Partner.IsEmpty())break;}
 if(Partner.IsEmpty())return Reject(Message,TEXT("Add a Water-type Pokemon to your party to Surf."));
 auto M=Map(P.MapId);const int32 Behavior=Tile(M,P.Tile,TEXT("behavior"),0),Elevation=Tile(M,P.Tile,TEXT("elevation"),0);
 if(UNXTWorldData::IsWaterBehavior(Behavior)||(Behavior>=56&&Behavior<=59)||Elevation!=3||!Walkable(P,P.MapId,P.Tile,false))return Reject(Message,TEXT("Stand on a safe shoreline beside the water."));
 TArray<FIntPoint> Directions{Facing(P),FIntPoint(0,-1),FIntPoint(1,0),FIntPoint(0,1),FIntPoint(-1,0)};
 for(const auto& Dir:Directions)
 {
  const FIntPoint To=P.Tile+Dir;if(!Good(M,To)||!UNXTWorldData::IsWaterBehavior(Tile(M,To,TEXT("behavior"),0))||Tile(M,To,TEXT("elevation"),0)!=1)continue;
  bool Warp=false;for(const auto& W:A(M,TEXT("warps")))Warp|=Pt(W->AsObject())==To;if(Warp||!Walkable(P,P.MapId,To,true,Elevation,Behavior))continue;
  for(auto It=P.FieldObjects.CreateIterator();It;++It)if(It.Key().StartsWith(TEXT("surfanchor:")))It.RemoveCurrent();
  P.FieldObjects.Add(TEXT("surfanchor:")+P.MapId,P.Tile);P.Tile=To;P.bSurf=true;P.bBicycle=false;P.SurfPartner=Partner;P.FieldCounters.Add(TEXT("facing"),Dir.X>0?3:Dir.X<0?2:Dir.Y<0?1:0);Message=TEXT("You started Surfing with your Water-type partner.");return true;
 }
 return Reject(Message,TEXT("There is no safe water tile beside this shoreline."));
}
bool UNXTFieldGameplay::Fish(FNXTProfile& P,FNXTBattleView& Battle,const FString& Rod,FString& Message)
{
 if(Rod!=TEXT("old")&&Rod!=TEXT("good")&&Rod!=TEXT("super"))return Reject(Message,TEXT("Choose a fishing rod."));
 if(P.bBicycle)return Reject(Message,TEXT("Get off your Bicycle before fishing."));if(!Healthy(P))return Reject(Message,TEXT("Your party needs healing before fishing."));
 if(IsSafariMap(P.MapId)&&(P.SafariBalls<=0||P.SafariSteps<=0))return Reject(Message,TEXT("Start a Safari Game at reception first."));
 auto M=Map(P.MapId);const FIntPoint To=P.Tile+Facing(P);if(!Good(M,To)||!UNXTWorldData::IsWaterBehavior(Tile(M,To,TEXT("behavior"),0)))return Reject(Message,TEXT("Face the water from its edge or while Surfing."));
 J Area=M;for(const auto& V:A(M,TEXT("encounterZones"))){auto Z=V->AsObject();const auto Rect=A(Z,TEXT("rect"));if(Rect.Num()==4&&To.X>=Rect[0]->AsNumber()&&To.Y>=Rect[1]->AsNumber()&&To.X<Rect[2]->AsNumber()&&To.Y<Rect[3]->AsNumber()){Area=Z;break;}}
 const auto Tables=O(Area,TEXT("encounters"));auto Slots=A(Tables,TEXT("fishing_")+Rod);
 if(!Tables||!Tables->HasField(TEXT("fishing_")+Rod)){auto All=A(Tables,TEXT("fishing"));if(All.Num()==10){const int32 Start=Rod==TEXT("old")?0:Rod==TEXT("good")?2:5,End=Rod==TEXT("old")?2:Rod==TEXT("good")?5:10;for(int32 I=Start;I<End;++I)Slots.Add(All[I]);}}
 if(Slots.IsEmpty())return Reject(Message,TEXT("There are no fishing encounters in this water."));
 int32 Total=0;for(const auto& V:Slots)Total+=FMath::Max(0,N(V->AsObject(),TEXT("weight")));if(Total<=0)return Reject(Message,TEXT("This water has invalid encounter data."));
 int32 Roll=FMath::RandRange(1,Total);J Pick=Slots.Last()->AsObject();for(const auto& V:Slots){Roll-=N(V->AsObject(),TEXT("weight"));if(Roll<=0){Pick=V->AsObject();break;}}
 int32 Level=FMath::RandRange(N(Pick,TEXT("min"),1),N(Pick,TEXT("max"),1));auto Weights=A(Pick,TEXT("levelWeights"));if(!Weights.IsEmpty())
 {int32 Sum=0;for(const auto& V:Weights)Sum+=static_cast<int32>(V->AsNumber());int32 R=FMath::RandRange(1,FMath::Max(1,Sum));for(int32 I=0;I<Weights.Num();++I){R-=static_cast<int32>(Weights[I]->AsNumber());if(R<=0){Level=N(Pick,TEXT("min"),1)+I;break;}}}
 if(!GetGameInstance()->GetSubsystem<UNXTGameplay>()->BeginEncounter(P,Battle,S(Pick,TEXT("species")),Level,TEXT("fishing"),IsSafariMap(P.MapId)))return Reject(Message,TEXT("The fishing battle could not start."));
 P.bBicycle=false;Message=TEXT("A Pokemon is on the hook!");return true;
}
J UNXTFieldGameplay::HiddenAt(const FNXTProfile& P,bool bFinder)const
{
 if(!Data()||!Good(Map(P.MapId),P.Tile))return nullptr;
 auto Hidden=O(O(Data()->Root,TEXT("adventureRom")),TEXT("hiddenItemPickups"));if(!Hidden)return nullptr;
 const int32 Elevation=Tile(Map(P.MapId),P.Tile,TEXT("elevation"),0);
 const FIntPoint Ahead=P.Tile+Facing(P);J Selected;int Best=2;
 // Source order is underfoot first, then the faced tile. A request never
 // contains a pickup ID or location supplied by the client.
 for(const auto& Pair:Hidden->Values)
 {
  auto H=Pair.Value->AsObject();if(S(H,TEXT("map"))!=P.MapId)continue;const auto Point=Pt(H);
  const NXTFieldInteractionRules::HiddenCandidate Candidate{{Point.X,Point.Y},N(H,TEXT("elevation")),IsCollected(P,H),B(H,TEXT("requiresItemfinder")),B(H,TEXT("underfootOnly"))};
  const int Priority=NXTFieldInteractionRules::HiddenPriority({P.Tile.X,P.Tile.Y},{Ahead.X,Ahead.Y},Elevation,Candidate,bFinder);
  if(Priority>=0&&Priority<Best){Best=Priority;Selected=H;if(Best==0)break;}
 }
 return Selected;
}
bool UNXTFieldGameplay::ResolveContextAction(const FNXTProfile& P,FString& OutAction)const
{
 OutAction.Reset();if(!GetWorld()||GetWorld()->GetNetMode()==NM_Client||!Data()||!Good(Map(P.MapId),P.Tile))return false;
 const FIntPoint Ahead=P.Tile+Facing(P);
 for(const auto& V:A(Catalog(),TEXT("mansionSwitches"))){const auto Row=V->AsObject();if(S(Row,TEXT("map"))==P.MapId&&ContainsPoint(A(Row,TEXT("switches")),Ahead)){OutAction=TEXT("field_switch");return true;}}
 if(HiddenAt(P,false)){OutAction=TEXT("field_hidden");return true;}
 return false;
}
bool UNXTFieldGameplay::Hidden(FNXTProfile& P,bool bFinder,FString& Message)const
{
 auto Hidden=O(O(Data()->Root,TEXT("adventureRom")),TEXT("hiddenItemPickups"));if(!Hidden)return Reject(Message,TEXT("No hidden item data is available."));
 if(const auto Found=HiddenAt(P,bFinder))return Collect(P,Found,Message);
 J Closest;int32 Best=MAX_int32;
 for(const auto& Pair:Hidden->Values)
 {
  auto H=Pair.Value->AsObject();if(S(H,TEXT("map"))!=P.MapId||IsCollected(P,H))continue;const auto Pos=Pt(H);
  if(bFinder&&FMath::Abs(Pos.X-P.Tile.X)<=7&&FMath::Abs(Pos.Y-P.Tile.Y)<=5&&!B(H,TEXT("underfootOnly"))&&!B(H,TEXT("requiresItemfinder")))
  {const int32 D=FMath::Abs(Pos.X-P.Tile.X)+FMath::Abs(Pos.Y-P.Tile.Y);if(D<Best){Best=D;Closest=H;}}
 }
 if(Closest){const auto Delta=Pt(Closest)-P.Tile;const FString Direction=FMath::Abs(Delta.X)>FMath::Abs(Delta.Y)?(Delta.X>0?TEXT("right"):TEXT("left")):(Delta.Y>0?TEXT("down"):TEXT("up"));Message=TEXT("The Itemfinder is responding! A hidden item is nearby, to the ")+Direction+TEXT(".");return true;}
 Message=bFinder?TEXT("The Itemfinder is silent. No hidden item was detected nearby."):TEXT("There is no uncollected hidden item underfoot or directly ahead.");return bFinder;
}
bool UNXTFieldGameplay::AddCreature(FNXTProfile& P,const FString& Species,int32 Level,FString& Message)
{
 if(P.Party.Num()+P.Storage.Num()>=FMath::Clamp(GetDefault<UNXTSettings>()->StorageCapacity,6,1000)+6)return Reject(Message,TEXT("Make room in Pokemon storage first."));
 if(!O(O(Data()->Root,TEXT("species")),Species))return Reject(Message,TEXT("The reward species is unavailable."));
 auto Creature=GetGameInstance()->GetSubsystem<UNXTGameplay>()->CreateCreature(Species,Level);if(P.Party.Num()<6)P.Party.Add(Creature);else P.Storage.Add(Creature);Observe(P,Species,true,Creature.Variety);return true;
}
bool UNXTFieldGameplay::UseFieldItem(FNXTProfile& P,FNXTBattleView& Battle,const TArray<FString>& Args,FString& Message)
{
 if(Args.IsEmpty())return Reject(Message,TEXT("Choose a field item."));const FString Key=Args[0];auto Item=O(O(Data()->Root,TEXT("items")),Key);
 if(!Item||P.Bag.FindRef(Key)<=0)return Reject(Message,TEXT("You do not own that field item."));
 auto Rule=O(Item,TEXT("mechanics"));const FString Effect=S(Rule,TEXT("effect"));const int32 Sid=N(Item,TEXT("sourceId"));
 if(Effect==TEXT("escape")){if(!B(Rule,TEXT("field")))return Reject(Message,TEXT("This item can only escape a wild battle."));return UseEscapeRope(P,Key,Message);}
 if(S(Item,TEXT("source"))==TEXT("kanto")&&!IsKanto(P.MapId)&&Effect!=TEXT("pokeflute"))return Reject(Message,TEXT("Use this FireRed field item in Kanto."));
 if(Effect==TEXT("fishing"))return Fish(P,Battle,S(Rule,TEXT("rod")),Message);
 if(Effect==TEXT("bicycle"))
 {
  if(!P.bBicycle&&(!B(Map(P.MapId),TEXT("bicycleAllowed"))||P.bSurf))return Reject(Message,TEXT("You cannot ride a Bicycle here."));P.bBicycle=!P.bBicycle;Message=P.bBicycle?TEXT("You got on the Bicycle."):TEXT("You got off the Bicycle.");return true;
 }
 if(Effect==TEXT("itemfinder"))return Hidden(P,true,Message);
 if(Effect==TEXT("encounterflute"))
 {
  auto Rate=A(Rule,TEXT("encounterRate"));if(Rate.Num()!=2)return Reject(Message,TEXT("This flute has no encounter-rate rule."));
  const int32 Num=static_cast<int32>(Rate[0]->AsNumber()),Den=static_cast<int32>(Rate[1]->AsNumber());if(Den!=2||(Num!=1&&Num!=3))return Reject(Message,TEXT("The flute's encounter-rate rule is unavailable."));P.FieldCounters.Add(TEXT("encounterNumerator"),Num);P.FieldCounters.Add(TEXT("encounterDenominator"),Den);Message=TEXT("The flute played. Wild Pokemon will appear ")+(Num<Den?FString(TEXT("less")):FString(TEXT("more")))+TEXT(" often.");return true;
 }
 if((Effect==TEXT("story")&&S(Item,TEXT("source"))!=TEXT("kanto"))||Effect==TEXT("pokeflute"))
 {
  for(const auto& V:A(Map(P.MapId),TEXT("objects")))
  {
   auto Obj=V->AsObject();const FString Story=S(Obj,TEXT("storyEvent"));const int32 Id=N(Obj,TEXT("id"));if(Story.IsEmpty()||!Near(P,P.MapId,Id)||!IsObjectVisible(P,P.MapId,Id))continue;
   for(const auto& Event:A(O(Data()->Root,TEXT("adventure")),TEXT("storyEvents")))if(S(Event->AsObject(),TEXT("id"))==Story&&S(Event->AsObject(),TEXT("requiredItem"))==Key)return BeginStory(P,Battle,Id,Message);
  }
  if(Effect==TEXT("pokeflute")){bool Changed=false;for(auto& C:P.Party)if(C.HP>0&&C.Status==TEXT("sleep")){C.Status.Empty();C.SleepTurns=0;Changed=true;}Message=Changed?TEXT("The Poke Flute woke your sleeping partners."):TEXT("No sleeping partner or nearby Snorlax needs the Poke Flute.");return Changed;}
  return Reject(Message,TEXT("Use this key item beside its story obstacle."));
 }
 if(S(Item,TEXT("source"))!=TEXT("kanto"))return Reject(Message,TEXT("Use this item's dedicated service."));
 if(!IsKanto(P.MapId))return Reject(Message,TEXT("Use this FireRed field item in Kanto."));
 if(Effect==TEXT("fossil"))
 {
  if(!Near(P,TEXT("kanto_12_4"),2))return Reject(Message,TEXT("Bring the fossil to the scientist in the last room of Cinnabar's Pokemon Lab."));
  if(P.FieldCounters.FindRef(TEXT("fossilSpecies"))>0)return Reject(Message,TEXT("Collect your previous revived Pokemon first."));
  for(const auto& V:A(Catalog(),TEXT("fossils")))if(N(V->AsObject(),TEXT("sourceId"))==Sid)
  {const FString Species=S(V->AsObject(),TEXT("species"));if(!Species.StartsWith(TEXT("fr_"))||!O(O(Data()->Root,TEXT("species")),Species))break;P.Bag.FindOrAdd(Key)--;P.FieldCounters.Add(TEXT("fossilSpecies"),FCString::Atoi(*Species.Mid(3)));P.FieldCounters.Add(TEXT("fossilReady"),0);Message=TEXT("The scientist accepted your fossil. Leave this room, then return to collect your revived Pokemon.");return true;}
  return Reject(Message,TEXT("This fossil cannot be revived by the Cinnabar scientist."));
 }
 if(Sid==349||Sid==353||Sid==369||Sid==374)
 {
  J H;for(const auto& V:A(Catalog(),TEXT("handovers")))if(N(V->AsObject(),TEXT("sourceId"))==Sid&&Near(P,S(V->AsObject(),TEXT("map")),N(V->AsObject(),TEXT("npc")))){H=V->AsObject();break;}
  if(!H)return Reject(Message,TEXT("Bring this story item to its named recipient."));if(N(H,TEXT("requiresSourceId"))>0&&P.Bag.FindRef(ItemKey(N(H,TEXT("requiresSourceId"))))<=0)return Reject(Message,TEXT("Complete the earlier delivery first."));
  if(Sid==349){const FString Ball=ItemKey(4);if(Ball.IsEmpty()||P.Bag.FindRef(Ball)>994)return Reject(Message,TEXT("Make room for five Poke Balls first."));P.Bag.FindOrAdd(Ball)+=5;}
  P.Bag.FindOrAdd(Key)--;for(const auto& V:A(H,TEXT("flags")))Flag(P,NativeFlag(static_cast<int32>(V->AsNumber())));
  if(auto Vars=O(H,TEXT("variables")))for(const auto& E:Vars->Values)P.FieldCounters.Add(TEXT("var:")+FString(*E.Key),static_cast<int32>(E.Value->AsNumber()));
  Message=Sid==349?TEXT("Delivered Oak's Parcel and received five Poke Balls."):Sid==353?TEXT("Returned the Gold Teeth to the Warden."):Sid==369?TEXT("The guard shared the Tea. All four Saffron gates are open."):TEXT("Celio accepted the Sapphire and completed the Network Machine repairs.");RefreshProfile(P);return true;
 }
 if(Sid==355)
 {
  const FIntPoint Ahead=P.Tile+Facing(P);for(const auto& V:A(Catalog(),TEXT("doors")))
  {auto D=V->AsObject();if(S(D,TEXT("map"))!=P.MapId||!ContainsPoint(A(D,TEXT("tiles")),Ahead))continue;const FString FlagId=TEXT("door:")+S(D,TEXT("id"));if(Has(P,FlagId))return Reject(Message,TEXT("This door is already open."));Flag(P,FlagId);Flag(P,NativeFlag(N(D,TEXT("sourceFlag"))));Message=TEXT("Bingo! The Card Key opened the door.");return true;}
  return Reject(Message,TEXT("Face a locked Silph Co. door to use the Card Key."));
 }
 if(Sid==352)
 {
  if(!Near(P,TEXT("kanto_7_6"),1))return Reject(Message,TEXT("Show the Bike Voucher to the Cerulean Bike Shop clerk."));const FString Bike=ItemKey(360);if(Bike.IsEmpty()||P.Bag.FindRef(Bike)>0)return Reject(Message,TEXT("You already own a Bicycle, or its item record is unavailable."));P.Bag.FindOrAdd(Key)--;P.Bag.Add(Bike,1);Message=TEXT("Exchanged the Bike Voucher for a Bicycle!");return true;
 }
 if(Effect==TEXT("vsseeker"))
 {
  const int32 Type=N(Map(P.MapId),TEXT("mapType"));if(Type<1||Type>3)return Reject(Message,TEXT("The VS Seeker only works outdoors."));
  const int32 Charge=P.FieldCounters.FindRef(TEXT("vsSeekerCharge"));if(Charge<100){Message=FString::Printf(TEXT("The VS Seeker needs %d more steps."),100-Charge);return false;}
  int32 Count=0;for(auto It=P.Flags.CreateIterator();It;++It)if(It->StartsWith(TEXT("rematch:")))It.RemoveCurrent();auto Trainers=O(O(Data()->Root,TEXT("adventureRom")),TEXT("trainers"));
  if(Trainers)for(const auto& Pair:Trainers->Values){auto T=Pair.Value->AsObject();if(S(T,TEXT("map"))==P.MapId&&Has(P,TEXT("trainer:")+FString(*Pair.Key))&&FMath::Abs(N(T,TEXT("x"))-P.Tile.X)<=7&&FMath::Abs(N(T,TEXT("y"))-P.Tile.Y)<=5){Flag(P,TEXT("rematch:")+FString(*Pair.Key));++Count;}}
  P.FieldCounters.Add(TEXT("vsSeekerCharge"),0);Message=FString::Printf(TEXT("%d nearby defeated trainers responded. Speak to them before leaving this map."),Count);return true;
 }
 if(Sid==356&&P.MapId==TEXT("kanto_1_46"))
 {
  if(Args.Num()<2)return Reject(Message,TEXT("Choose a destination floor."));
  for(const auto& V:A(Catalog(),TEXT("elevators")))if(S(V->AsObject(),TEXT("map"))==P.MapId)for(const auto& D:A(V->AsObject(),TEXT("destinations")))
  {auto Choice=D->AsObject();if(S(Choice,TEXT("id"))!=Args[1])continue;const auto Arrival=Pt(A(Choice,TEXT("arrival")));if(!Walkable(P,Args[1],Arrival,false))return Reject(Message,TEXT("That elevator exit is unavailable."));
   for(int32 I=P.ReturnInsideMaps.Num()-1;I>=0;--I)if(P.ReturnInsideMaps[I]==P.MapId){P.ReturnInsideMaps.RemoveAt(I);if(P.ReturnMaps.IsValidIndex(I))P.ReturnMaps.RemoveAt(I);if(P.ReturnTiles.IsValidIndex(I))P.ReturnTiles.RemoveAt(I);}
   if(P.ReturnMaps.Num()>=32){P.ReturnMaps.RemoveAt(0);P.ReturnInsideMaps.RemoveAt(0);P.ReturnTiles.RemoveAt(0);}P.ReturnInsideMaps.Add(P.MapId);P.ReturnMaps.Add(Args[1]);P.ReturnTiles.Add(Arrival);Message=TEXT("The lift arrived at ")+S(Choice,TEXT("label"))+TEXT(". Step through its door to leave.");return true;}
  return Reject(Message,TEXT("Choose one of this lift's destination floors."));
 }
 if(Sid==260){Message=FString::Printf(TEXT("The Coin Case contains %d coins."),P.Coins);return true;}
 if(Sid==265||Sid==351||Sid==356){Message=S(Item,TEXT("description"));return true;}
 if(Effect==TEXT("case")||Effect==TEXT("journal")){Message=S(Item,TEXT("description"),TEXT("Open the corresponding native menu to use this item."));return true;}
 return Reject(Message,TEXT("This item has no supported use at this location. Nothing was consumed."));
}
bool UNXTFieldGameplay::Service(FNXTProfile& P,const TArray<FString>& Args,FString& Message)
{
 if(Args.Num()<2||P.Bag.FindRef(Args[0])<=0)return Reject(Message,TEXT("Choose an owned service item and action."));const FString Key=Args[0],Action=Args[1],Arg=Args.IsValidIndex(2)?Args[2]:FString();auto Item=O(O(Data()->Root,TEXT("items")),Key);
 if(Key==TEXT("whtapricorn"))
 {
  if(Action!=TEXT("craft")||P.MapId!=TEXT("johto_34_13")||(!Near(P,P.MapId,3)&&!Near(P,P.MapId,5)))return Reject(Message,TEXT("Visit Kurt in his Azalea Town house and stand near him."));if(P.Bag.FindRef(TEXT("fastball"))>=999)return Reject(Message,TEXT("Your Fast Ball stack is full."));P.Bag.FindOrAdd(Key)--;P.Bag.FindOrAdd(TEXT("fastball"))++;Message=TEXT("Kurt made a Fast Ball from your White Apricorn.");return true;
 }
 if(Key==TEXT("pokeblockcas"))
 {
  const int32 Count=P.FieldCounters.FindRef(TEXT("block:beauty"))+P.FieldCounters.FindRef(TEXT("block:smart"));
  if(Action==TEXT("blend"))
  {if(Arg!=TEXT("lumberry")&&Arg!=TEXT("sitrusberry"))return Reject(Message,TEXT("Choose a Lum or Sitrus Berry."));if(P.Bag.FindRef(Arg)<=0||Count>=40)return Reject(Message,TEXT("You need the berry and space in the 40-block case."));P.Bag.FindOrAdd(Arg)--;P.FieldCounters.FindOrAdd(Arg==TEXT("sitrusberry")?TEXT("block:beauty"):TEXT("block:smart"))++;Message=TEXT("Blended a Pokeblock (power 20, feel 10).");return true;}
  if(Action==TEXT("feed")&&Args.Num()>=5)
  {
   if(Arg!=TEXT("beauty")&&Arg!=TEXT("smart"))return Reject(Message,TEXT("Choose a Pokeblock flavor."));const FString Counter=TEXT("block:")+Arg;const int32 Index=FCString::Atoi(*Args[4]);auto& Owned=Args[3]==TEXT("party")?P.Party:P.Storage;
   if(P.FieldCounters.FindRef(Counter)<=0||!Owned.IsValidIndex(Index))return Reject(Message,TEXT("Choose an available block and an owned Pokemon."));auto& C=Owned[Index];if(C.Condition.Num()<6)C.Condition.AddZeroed(6-C.Condition.Num());const int32 Flavor=Arg==TEXT("beauty")?1:3;
   if(C.Condition[5]>=255||(C.Condition[Flavor]>=255&&C.Friendship>=255))return Reject(Message,TEXT("This Pokemon is too full, or the block would have no effect."));C.Condition[Flavor]=FMath::Min(255,C.Condition[Flavor]+20);C.Condition[5]=FMath::Min(255,C.Condition[5]+10);C.Friendship=FMath::Min(255,C.Friendship+10);P.FieldCounters.FindOrAdd(Counter)--;Message=TEXT("Your Pokemon enjoyed the Pokeblock.");return true;
  }return Reject(Message,TEXT("Choose Blend or Feed."));
 }
 if(Key==TEXT("coincase"))
 {
  bool Mart=false;for(const auto& O:A(Map(P.MapId),TEXT("objects")))if(N(O->AsObject(),TEXT("graphics"))==68&&Near(P,P.MapId,N(O->AsObject(),TEXT("id"))))Mart=true;
  if(!Mart)return Reject(Message,TEXT("The NXT coin exchange is available beside Poke Mart clerks."));
  if(Action==TEXT("buycoins")){const int32 Count=FCString::Atoi(*Arg);if(Count<1||Count>9999||P.Coins+Count>9999||P.Money<Count*20)return Reject(Message,TEXT("Choose an affordable coin quantity within the Coin Case limit."));P.Money-=Count*20;P.Coins+=Count;Message=TEXT("Coins purchased.");return true;}
  if(Action==TEXT("prize")){const TMap<FString,int32> Prices={{TEXT("greatball"),60},{TEXT("ultraball"),120},{TEXT("timerball"),100},{TEXT("netball"),100},{TEXT("rarecandy"),500}};const int32* Cost=Prices.Find(Arg);if(!Cost||P.Coins<*Cost||P.Bag.FindRef(Arg)>=999)return Reject(Message,TEXT("Choose an affordable displayed prize and make room in your Bag."));P.Coins-=*Cost;P.Bag.FindOrAdd(Arg)++;Message=TEXT("Exchanged coins for the prize.");return true;}
 }
 const int32 Sid=N(Item,TEXT("sourceId"));if(S(Item,TEXT("source"))!=TEXT("kanto"))return Reject(Message,TEXT("This item has no exchange service."));
 if(Sid==372)
 {
  if(Action!=TEXT("medicine")||!Near(P,TEXT("kanto_7_9"),1))return Reject(Message,TEXT("Visit the Berry Powder man in his Cerulean house."));
  for(const auto& V:A(Catalog(),TEXT("powderPrizes")))if(ItemKey(N(V->AsObject(),TEXT("sourceId")))==Arg)
  {const int32 Cost=N(V->AsObject(),TEXT("powder"));if(P.FieldCounters.FindRef(TEXT("berryPowder"))<Cost||P.Bag.FindRef(Arg)>=999)return Reject(Message,TEXT("You need enough Berry Powder and Bag space. Berry Crush is not available in the source MMO."));P.FieldCounters.FindOrAdd(TEXT("berryPowder"))-=Cost;P.Bag.FindOrAdd(Arg)++;Message=TEXT("Exchanged Berry Powder for medicine.");return true;}
  return Reject(Message,TEXT("Choose a displayed Berry Powder medicine."));
 }
 if(Sid!=260)return Reject(Message,TEXT("Choose the Coin Case or Powder Jar."));
 if(Action==TEXT("buycoins"))
 {
  const int32 Count=FCString::Atoi(*Arg);if(!Near(P,TEXT("kanto_10_14"),2))return Reject(Message,TEXT("Visit the Celadon Game Corner coin counter."));if((Count!=50&&Count!=500)||P.Coins+Count>9999||P.Money<Count*20)return Reject(Message,TEXT("Choose 50 or 500 affordable coins within the Coin Case limit."));P.Money-=Count*20;P.Coins+=Count;Message=TEXT("Coins purchased.");return true;
 }
 if(Action==TEXT("prize")&&Args.Num()>=4)
 {
  const FString Kind=Arg,Reward=Args[3];for(const auto& V:A(Catalog(),TEXT("coinPrizes")))
  {auto Row=V->AsObject();const FString Id=S(Row,TEXT("kind"))==TEXT("pokemon")?TEXT("fr_")+FString::FromInt(N(Row,TEXT("sourceId"))):ItemKey(N(Row,TEXT("sourceId")));if(S(Row,TEXT("kind"))!=Kind||Id!=Reward)continue;
   if(!Near(P,TEXT("kanto_10_15"),N(Row,TEXT("npc"))))return Reject(Message,TEXT("Visit this reward's Celadon prize counter."));const int32 Cost=N(Row,TEXT("coins"));if(P.Coins<Cost)return Reject(Message,TEXT("You do not have enough coins."));
   if(Kind==TEXT("pokemon")){if(!AddCreature(P,Id,N(Row,TEXT("level")),Message))return false;}else{if(P.Bag.FindRef(Id)>=999)return Reject(Message,TEXT("That item stack is full."));P.Bag.FindOrAdd(Id)++;}P.Coins-=Cost;Message=TEXT("Exchanged coins for the selected prize.");RefreshProfile(P);return true;
  }
 }
 return Reject(Message,TEXT("Choose a displayed exchange action."));
}
bool UNXTFieldGameplay::HandleAction(FNXTProfile& P,FNXTBattleView& Battle,const FString& Action,const FString& Arg,FString& Message)
{
 const bool Recognized=Action.StartsWith(TEXT("field_"))||Action==TEXT("surf");if(!Recognized)return false;
 if(!GetWorld()||GetWorld()->GetNetMode()==NM_Client)return Reject(Message,TEXT("Field actions are handled by the host."));
 if(Battle.bActive)return Reject(Message,TEXT("Finish your battle before using a field action."));if(Arg.Len()>256)return Reject(Message,TEXT("The field action is invalid."));
 TArray<FString> Args;Arg.ParseIntoArray(Args,TEXT("|"),false);const FString Param=Args.IsEmpty()?FString():Args[0];
 if(Action==TEXT("field_command_page")){P.FieldCounters.Add(TEXT("commandPage"),FMath::Clamp(FCString::Atoi(*Arg),0,1023));Message=TEXT("Field actions page updated.");return true;}
 if(Action==TEXT("field_reserve_page")){P.FieldCounters.Add(TEXT("reservePage"),FMath::Clamp(FCString::Atoi(*Arg),0,31));Message=TEXT("Held-item reserve page updated.");return true;}
 if(Action==TEXT("field_cut")||Action==TEXT("field_push")||Action==TEXT("field_smash"))return Obstacle(P,Action.Mid(6),FCString::Atoi(*Param),Message);
 if(Action==TEXT("field_story"))return BeginStory(P,Battle,FCString::Atoi(*Param),Message);
 if(Action==TEXT("field_gift"))return Gift(P,Arg,Message);
 if(Action==TEXT("field_claim"))return Claim(P,Arg,Message);
 if(Action==TEXT("field_item"))return UseFieldItem(P,Battle,Args,Message);
 if(Action==TEXT("field_service"))return Service(P,Args,Message);
 if(Action==TEXT("field_hidden"))return Hidden(P,false,Message);
 if(Action==TEXT("field_surf")||Action==TEXT("surf"))
 {if(!Surf(P,Message))return false;FString StepMessage;OnStep(P,Battle,StepMessage);GetGameInstance()->GetSubsystem<UNXTGameplay>()->OnStep(P,Battle,P.bSurf);if(!StepMessage.IsEmpty())Message=StepMessage;return true;}
 if(Action==TEXT("field_switch"))
 {
  const FIntPoint Ahead=P.Tile+Facing(P);for(const auto& V:A(Catalog(),TEXT("mansionSwitches")))
  {auto Row=V->AsObject();if(S(Row,TEXT("map"))==P.MapId&&ContainsPoint(A(Row,TEXT("switches")),Ahead)){const FString F=NativeFlag(N(Row,TEXT("sourceFlag")));if(Has(P,F))P.Flags.Remove(F);else Flag(P,F);Message=TEXT("You pressed the secret switch. Doors in Pokemon Mansion changed!");return true;}}
  return Reject(Message,TEXT("Face a statue's secret switch to use it."));
 }
 if(Action==TEXT("field_safari"))
 {
  if(Arg==TEXT("leave")){if(!IsSafariMap(P.MapId))return Reject(Message,TEXT("You are not in the Safari Zone."));FinishSafari(P);Message=TEXT("You ended the Safari Game and returned to reception.");return true;}
  if(!Near(P,TEXT("kanto_11_0"),1))return Reject(Message,TEXT("Visit the Safari Zone receptionist in Fuchsia City."));
  if(P.SafariSteps>0&&P.SafariBalls>0)return Reject(Message,TEXT("Your Safari Game is already running."));if(P.Money<500)return Reject(Message,TEXT("Safari admission costs 500 money."));
  const FString Previous=P.MapId;P.Money-=500;P.SafariBalls=30;P.SafariSteps=600;P.Bag.Add(TEXT("fr_safariball"),30);P.SafariReturnMap=Previous;P.SafariReturnTile=P.Tile;P.MapId=TEXT("kanto_1_63");P.Tile=FIntPoint(26,29);P.bSurf=false;P.bBicycle=false;P.ReturnMaps.Empty();P.ReturnInsideMaps.Empty();P.ReturnTiles.Empty();AfterTransition(P,Previous);Message=TEXT("Welcome to the Safari Game: 30 Safari Balls and 600 steps.");return true;
 }
 if(Action==TEXT("field_fossil_collect"))
 {
  if(!Near(P,TEXT("kanto_12_4"),2))return Reject(Message,TEXT("Visit the Cinnabar fossil scientist."));const int32 Species=P.FieldCounters.FindRef(TEXT("fossilSpecies"));
  if(Species<=0)return Reject(Message,TEXT("The scientist is not reviving a fossil for you."));if(P.FieldCounters.FindRef(TEXT("fossilReady"))<=0)return Reject(Message,TEXT("The scientist is still working. Leave this room, then return."));
  if(!AddCreature(P,TEXT("fr_")+FString::FromInt(Species),5,Message))return false;P.FieldCounters.Remove(TEXT("fossilSpecies"));P.FieldCounters.Remove(TEXT("fossilReady"));Message=TEXT("Your fossil was revived into a level 5 Pokemon!");return true;
 }
 if(Action==TEXT("field_travel"))
 {
  auto Destination=Map(Arg);if(!Destination)return Reject(Message,TEXT("Choose a published destination."));
  if(!GetDefault<UNXTSettings>()->bAllowAlphaAtlas)
  {
   if(P.Badges.Num()<2)return Reject(Message,TEXT("Earn two badges to unlock waypoint travel."));
   const int32 Type=N(Destination,TEXT("mapType"));if(Type<1||Type>3)return Reject(Message,TEXT("Waypoints are outdoors. Enter buildings through their doors."));
   if(!Has(P,TEXT("visited:")+Arg)&&Arg!=TEXT("kanto_3_0")&&Arg!=TEXT("johto_3_0"))return Reject(Message,TEXT("Visit this place on foot before using it as a waypoint."));
  }
  if(!Relocate(P,Arg,Data()->SpawnTile(Arg),Message))return false;Message=TEXT("Travelled to ")+S(Destination,TEXT("name"))+TEXT(".");return true;
 }
 if(Action==TEXT("field_home"))
 {
  const FString Home=P.Region==TEXT("Johto")?TEXT("johto_3_0"):TEXT("kanto_3_0");if(!Relocate(P,Home,Data()->SpawnTile(Home),Message))return false;Message=TEXT("You returned home.");return true;
 }
 return Reject(Message,TEXT("That field action is unavailable."));
}
bool UNXTFieldGameplay::Interact(FNXTProfile& P,FNXTBattleView& Battle,int32 Id,FString& Message)
{
 if(!Near(P,P.MapId,Id))return false;auto Obj=Object(P.MapId,Id);if(!Obj)return false;
 if(!IsObjectVisible(P,P.MapId,Id)){Message=TEXT("This object has already been cleared for your character.");return true;}
 auto Pickup=O(O(O(Data()->Root,TEXT("adventureRom")),TEXT("itemPickups")),K(P.MapId,Id));
 if(Pickup){if(!Near(P,P.MapId,Id,1))Message=TEXT("Stand beside the item to collect it.");else Collect(P,Pickup,Message);return true;}
 auto Center=O(O(Data()->Root,TEXT("centers")),P.MapId);bool Nurse=false;for(const auto& V:A(Center,TEXT("nurseNpcIds")))Nurse|=static_cast<int32>(V->AsNumber())==Id;
 if(Nurse)
 {
  GetGameInstance()->GetSubsystem<UNXTGameplay>()->HealParty(P);P.LastCenterMap=P.MapId;
  auto ByNpc=O(Center,TEXT("respawnByNpc"));auto Respawn=ByNpc?A(ByNpc,FString::FromInt(Id)):TArray<V>();if(Respawn.Num()!=2)Respawn=A(Center,TEXT("respawn"));
  P.LastCenterTile=Respawn.Num()==2?Pt(Respawn):Data()->SpawnTile(P.MapId);P.LastCenterReturnMaps=P.ReturnMaps;P.LastCenterReturnInsideMaps=P.ReturnInsideMaps;P.LastCenterReturnTiles=P.ReturnTiles;
  Message=TEXT("Your party is fully restored. This Pokemon Center is now your saved return location.");return true;
 }
 const int32 G=N(Obj,TEXT("graphics"));
 if(G==95){Message=TEXT("This small tree can be cleared with the regional Cut licence. Use Cut in the Field menu.");return true;}
 if(G==96||G==97){Message=G==96?TEXT("A breakable rock. The Marsh Badge unlocks Rock Smash in Kanto."):TEXT("A boulder. The Rainbow Badge unlocks Strength in Kanto.");return true;}
 if(!S(Obj,TEXT("storyEvent")).IsEmpty()){Message=TEXT("This obstacle has a personal story encounter. Select its action in the Field menu.");return true;}
 if(P.MapId==TEXT("kanto_11_0")&&Id==1){Message=TEXT("For 500 money, the Safari Game provides 30 Safari Balls and 600 steps. Select Enter Safari in the Field menu.");return true;}
 if(P.MapId==TEXT("johto_34_13")&&(Id==3||Id==5)&&G==30){Message=TEXT("Kurt can turn a White Apricorn into a Fast Ball. Select Craft in the Field menu.");return true;}
 if(P.MapId==TEXT("kanto_12_4")&&Id==2&&P.FieldCounters.FindRef(TEXT("fossilSpecies"))>0){Message=P.FieldCounters.FindRef(TEXT("fossilReady"))>0?TEXT("Your revived Pokemon is ready. Select Collect Fossil in the Field menu."):TEXT("Your fossil is being revived. Leave this room and return.");return true;}
 // Keep ordinary dialogue/trainer interactions in the native gameplay service;
 // gift buttons are attached to the same authoritative nearby NPC context.
 return false;
}
TArray<V> UNXTFieldGameplay::Commands(const FNXTProfile& P)const
{
 TArray<V> Out;auto Add=[&](const FString& Label,const FString& Action,const FString& Arg=FString(),bool Enabled=true,const FString& Reason=FString())
 {if(Out.Num()>=2048||Arg.Len()>256)return;auto C=MakeShared<FJsonObject>();C->SetStringField(TEXT("label"),Label.Left(160));C->SetStringField(TEXT("action"),Action);C->SetStringField(TEXT("arg"),Arg);C->SetBoolField(TEXT("enabled"),Enabled);C->SetStringField(TEXT("reason"),Reason.Left(192));Out.Add(MakeShared<FJsonValueObject>(C));};
 Add(TEXT("Return home"),TEXT("field_home"));Add(TEXT("Search underfoot and ahead"),TEXT("field_hidden"));
 if(!P.bSurf)Add(TEXT("Surf with a Water-type partner"),TEXT("field_surf"));
 if(IsSafariMap(P.MapId))Add(FString::Printf(TEXT("Leave Safari (%d balls / %d steps)"),P.SafariBalls,P.SafariSteps),TEXT("field_safari"),TEXT("leave"));
 for(const auto& V:A(Map(P.MapId),TEXT("objects")))
 {
  auto Obj=V->AsObject();const int32 Id=N(Obj,TEXT("id"));if(!Near(P,P.MapId,Id)||!IsObjectVisible(P,P.MapId,Id))continue;const int32 G=N(Obj,TEXT("graphics"));const FString Arg=FString::FromInt(Id);
  if(G==95)Add(TEXT("Cut small tree"),TEXT("field_cut"),Arg);
  if(G==96&&IsKanto(P.MapId))Add(TEXT("Rock Smash"),TEXT("field_smash"),Arg);
  if(G==97&&IsKanto(P.MapId))Add(TEXT("Push boulder with Strength"),TEXT("field_push"),Arg);
  if(!S(Obj,TEXT("storyEvent")).IsEmpty())Add(TEXT("Use story key item on obstacle"),TEXT("field_story"),Arg);
 }
 for(const auto& V:A(Rules,TEXT("gifts"))){auto G=V->AsObject();if(Near(P,S(G,TEXT("map")),N(G,TEXT("npc")))){const FString Reason=GiftReason(P,G);Add(TEXT("Receive ")+S(G,TEXT("name")),TEXT("field_gift"),S(G,TEXT("id")),Reason.IsEmpty(),Reason);}}
 if(Near(P,TEXT("kanto_11_0"),1))Add(TEXT("Enter Safari — 500 money"),TEXT("field_safari"),TEXT("enter"),P.Money>=500,TEXT("Requires 500 money."));
 if(Near(P,TEXT("kanto_12_4"),2)&&P.FieldCounters.FindRef(TEXT("fossilSpecies"))>0)Add(TEXT("Collect revived fossil"),TEXT("field_fossil_collect"),FString(),P.FieldCounters.FindRef(TEXT("fossilReady"))>0,TEXT("Leave the room, then return."));
 for(const auto& V:A(Catalog(),TEXT("mansionSwitches")))if(S(V->AsObject(),TEXT("map"))==P.MapId&&ContainsPoint(A(V->AsObject(),TEXT("switches")),P.Tile+Facing(P)))Add(TEXT("Press mansion secret switch"),TEXT("field_switch"));
 auto Items=O(Data()->Root,TEXT("items"));TArray<FString> BagKeys;P.Bag.GetKeys(BagKeys);BagKeys.Sort();
 for(const auto& Key:BagKeys)
 {
  if(P.Bag.FindRef(Key)<=0)continue;auto Item=O(Items,Key),Rule=O(Item,TEXT("mechanics"));const FString Effect=S(Rule,TEXT("effect"));const int32 Sid=N(Item,TEXT("sourceId"));
  if((Effect==TEXT("escape")&&B(Rule,TEXT("field")))||Effect==TEXT("bicycle")||Effect==TEXT("fishing")||Effect==TEXT("itemfinder")||Effect==TEXT("encounterflute")||Effect==TEXT("fossil")||Effect==TEXT("story")||Effect==TEXT("pokeflute")||Effect==TEXT("vsseeker")||Sid==355||Sid==352||Sid==349||Sid==353||Sid==369||Sid==374)Add(TEXT("Use ")+S(Item,TEXT("name"),Key),TEXT("field_item"),Key);
  if(Sid==356&&S(Item,TEXT("source"))==TEXT("kanto"))for(const auto& V:A(Catalog(),TEXT("elevators")))if(S(V->AsObject(),TEXT("map"))==P.MapId)for(const auto& D:A(V->AsObject(),TEXT("destinations")))Add(TEXT("Lift to ")+S(D->AsObject(),TEXT("label")),TEXT("field_item"),Key+TEXT("|")+S(D->AsObject(),TEXT("id")));
 }
 const FString Coin=ItemKey(260);if(P.Bag.FindRef(Coin)>0)
 {
  if(Near(P,TEXT("kanto_10_14"),2)){Add(TEXT("Buy 50 coins — 1000 money"),TEXT("field_service"),Coin+TEXT("|buycoins|50"));Add(TEXT("Buy 500 coins — 10000 money"),TEXT("field_service"),Coin+TEXT("|buycoins|500"));}
  for(const auto& V:A(Catalog(),TEXT("coinPrizes")))
  {auto R=V->AsObject();if(!Near(P,TEXT("kanto_10_15"),N(R,TEXT("npc"))))continue;const FString Kind=S(R,TEXT("kind")),Id=Kind==TEXT("pokemon")?TEXT("fr_")+FString::FromInt(N(R,TEXT("sourceId"))):ItemKey(N(R,TEXT("sourceId")));auto Def=O(O(Data()->Root,Kind==TEXT("pokemon")?TEXT("species"):TEXT("items")),Id);Add(S(Def,TEXT("name"),Id)+FString::Printf(TEXT(" — %d coins"),N(R,TEXT("coins"))),TEXT("field_service"),Coin+TEXT("|prize|")+Kind+TEXT("|")+Id);}
 }
 const FString Powder=ItemKey(372);if(P.Bag.FindRef(Powder)>0&&Near(P,TEXT("kanto_7_9"),1))for(const auto& V:A(Catalog(),TEXT("powderPrizes")))
 {auto R=V->AsObject();const FString Id=ItemKey(N(R,TEXT("sourceId")));Add(S(O(Items,Id),TEXT("name"),Id)+FString::Printf(TEXT(" — %d powder"),N(R,TEXT("powder"))),TEXT("field_service"),Powder+TEXT("|medicine|")+Id);}
 if(P.Bag.FindRef(TEXT("whtapricorn"))>0&&P.MapId==TEXT("johto_34_13")&&(Near(P,P.MapId,3)||Near(P,P.MapId,5)))Add(TEXT("Kurt: craft a Fast Ball"),TEXT("field_service"),TEXT("whtapricorn|craft"));
 if(P.Bag.FindRef(TEXT("coincase"))>0)
 {
  bool Mart=false;for(const auto& V:A(Map(P.MapId),TEXT("objects")))if(N(V->AsObject(),TEXT("graphics"))==68&&Near(P,P.MapId,N(V->AsObject(),TEXT("id"))))Mart=true;
  if(Mart){Add(TEXT("NXT exchange: buy 50 coins"),TEXT("field_service"),TEXT("coincase|buycoins|50"));for(const FString& Prize:TArray<FString>{TEXT("greatball"),TEXT("ultraball"),TEXT("timerball"),TEXT("netball"),TEXT("rarecandy")})Add(TEXT("NXT coin prize: ")+S(O(Items,Prize),TEXT("name"),Prize),TEXT("field_service"),TEXT("coincase|prize|")+Prize);}
 }
 if(P.Bag.FindRef(TEXT("pokeblockcas"))>0)
 {
  for(const FString& Berry:TArray<FString>{TEXT("lumberry"),TEXT("sitrusberry")})if(P.Bag.FindRef(Berry)>0)Add(TEXT("Blend ")+S(O(Items,Berry),TEXT("name"),Berry),TEXT("field_service"),TEXT("pokeblockcas|blend|")+Berry);
  for(const FString& Flavor:TArray<FString>{TEXT("beauty"),TEXT("smart")})if(P.FieldCounters.FindRef(TEXT("block:")+Flavor)>0)for(int32 I=0;I<P.Party.Num();++I)Add(TEXT("Feed ")+Flavor+TEXT(" block to ")+S(O(O(Data()->Root,TEXT("species")),P.Party[I].Species),TEXT("name"),P.Party[I].Species),TEXT("field_service"),TEXT("pokeblockcas|feed|")+Flavor+TEXT("|party|")+FString::FromInt(I));
 }
 for(const auto& V:A(O(Data()->Root,TEXT("adventure")),TEXT("goals")))
 {auto G=V->AsObject();const FString Id=S(G,TEXT("id"));if(Has(P,TEXT("claim:")+Id))continue;const int32 Current=GoalCurrent(P,G),Target=N(G,TEXT("target"));Add(S(G,TEXT("title"))+FString::Printf(TEXT(" (%d/%d) — claim"),FMath::Min(Current,Target),Target),TEXT("field_claim"),Id,Current>=Target,TEXT("Finish this journal objective first."));}
 const bool Alpha=GetDefault<UNXTSettings>()->bAllowAlphaAtlas;
 if(Alpha||P.Badges.Num()>=2)
 {
  auto Maps=O(Data()->Root,TEXT("maps"));TArray<FString> Destinations;if(Maps)for(const auto& Entry:Maps->Values)Destinations.Add(FString(*Entry.Key));Destinations.Sort();
  for(const FString& Id:Destinations){auto Destination=Map(Id);const int32 Type=N(Destination,TEXT("mapType"));if(!B(Destination,TEXT("playable"),true)||(!Alpha&&(Type<1||Type>3||(!Has(P,TEXT("visited:")+Id)&&Id!=TEXT("kanto_3_0")&&Id!=TEXT("johto_3_0")))))continue;
   Add(FString(TEXT("Travel: "))+(IsKanto(Id)?TEXT("Kanto — "):TEXT("Johto — "))+S(Destination,TEXT("name"),Id),TEXT("field_travel"),Id);}
 }
 return Out;
}
bool UNXTFieldGameplay::AdminRelocate(FNXTProfile& P,const FString& MapId,FIntPoint Tile,FString& Error)const
{
 if(!GetWorld()||GetWorld()->GetNetMode()==NM_Client){Error=TEXT("Only the host may relocate an account.");return false;}
 return Relocate(P,MapId,Tile,Error,true);
}
J UNXTFieldGameplay::BuildClientStateObject(const FNXTProfile& P,const FString& ReserveSearch,int32 RequestedReservePage,int32 ReserveSort)const
{
 auto Root=MakeShared<FJsonObject>();Root->SetStringField(TEXT("map"),P.MapId);Root->SetNumberField(TEXT("coins"),P.Coins);Root->SetNumberField(TEXT("safariBalls"),P.SafariBalls);Root->SetNumberField(TEXT("safariSteps"),P.SafariSteps);Root->SetNumberField(TEXT("repelSteps"),P.RepelSteps);Root->SetBoolField(TEXT("surf"),P.bSurf);Root->SetBoolField(TEXT("bicycle"),P.bBicycle);
 Root->SetBoolField(TEXT("alphaAtlas"),GetDefault<UNXTSettings>()->bAllowAlphaAtlas);
 Root->SetNumberField(TEXT("blockBeauty"),FMath::Clamp(P.FieldCounters.FindRef(TEXT("block:beauty")),0,40));Root->SetNumberField(TEXT("blockSmart"),FMath::Clamp(P.FieldCounters.FindRef(TEXT("block:smart")),0,40));
 TArray<V> Hidden,Moved;for(const auto& V:A(Map(P.MapId),TEXT("objects")))
 {auto Obj=V->AsObject();const int32 Id=N(Obj,TEXT("id"));if(!IsObjectVisible(P,P.MapId,Id))Hidden.Add(MakeShared<FJsonValueNumber>(Id));const auto Pos=ObjectPosition(P,P.MapId,Obj);if(Pos!=Pt(Obj)){auto R=MakeShared<FJsonObject>();R->SetNumberField(TEXT("id"),Id);R->SetNumberField(TEXT("x"),Pos.X);R->SetNumberField(TEXT("y"),Pos.Y);Moved.Add(MakeShared<FJsonValueObject>(R));}}
 Root->SetArrayField(TEXT("hidden"),Hidden);Root->SetArrayField(TEXT("moved"),Moved);Root->SetArrayField(TEXT("tiles"),TilePatches(P,P.MapId));
 TArray<V> Seen,Caught,Visited;for(const FString& F:P.Flags){if(F.StartsWith(TEXT("seen:"))&&Seen.Num()<877)Seen.Add(MakeShared<FJsonValueString>(F.Mid(5)));else if(F.StartsWith(TEXT("caught:"))&&Caught.Num()<877)Caught.Add(MakeShared<FJsonValueString>(F.Mid(7)));else if(F.StartsWith(TEXT("visited:"))&&Visited.Num()<959)Visited.Add(MakeShared<FJsonValueString>(F.Mid(8)));}
 Root->SetArrayField(TEXT("seenSpecies"),Seen);Root->SetArrayField(TEXT("caughtSpecies"),Caught);Root->SetArrayField(TEXT("visited"),Visited);
 const TArray<FString> Varieties={TEXT("normal"),TEXT("ancient"),TEXT("metallic"),TEXT("shiny"),TEXT("mystic"),TEXT("shadow")};TMap<FString,int32> SeenKinds,CaughtKinds;
 for(const FString& F:P.Flags)
 {
  const bool IsCaught=F.StartsWith(TEXT("caughtvar:"));if(!IsCaught&&!F.StartsWith(TEXT("seenvar:")))continue;FString Species,Kind;
  if(!F.Mid(IsCaught?10:8).Split(TEXT(":"),&Species,&Kind)||!O(O(Data()->Root,TEXT("species")),Species))continue;const int32 Index=Varieties.Find(Kind);if(Index==INDEX_NONE)continue;
  SeenKinds.FindOrAdd(Species)|=1<<Index;if(IsCaught)CaughtKinds.FindOrAdd(Species)|=1<<Index;
 }
 for(const auto& Id:Seen)if(!SeenKinds.Contains(Id->AsString()))SeenKinds.Add(Id->AsString(),1);for(const auto& Id:Caught)if(!CaughtKinds.Contains(Id->AsString()))CaughtKinds.Add(Id->AsString(),1);
 auto SeenVarieties=MakeShared<FJsonObject>(),CaughtVarieties=MakeShared<FJsonObject>();for(const auto& Pair:SeenKinds)SeenVarieties->SetNumberField(Pair.Key,Pair.Value);for(const auto& Pair:CaughtKinds)CaughtVarieties->SetNumberField(Pair.Key,Pair.Value);
 Root->SetObjectField(TEXT("seenVarieties"),SeenVarieties);Root->SetObjectField(TEXT("caughtVarieties"),CaughtVarieties);

 TMap<FString,FString> ReserveLabels;auto Items=O(Data()->Root,TEXT("items"));
 if(Items)for(const auto& Entry:Items->Values){const auto Definition=Entry.Value->AsObject();const FString Key=S(Definition,TEXT("source"))+TEXT(":")+FString::FromInt(N(Definition,TEXT("sourceId")));if(!ReserveLabels.Contains(Key))ReserveLabels.Add(Key,S(Definition,TEXT("name"),Key));}
 TArray<FString> ReserveKeys;for(const auto& Pair:P.HeldReserve)if(Pair.Value>0)
 {
  FString Source,Id;Pair.Key.Split(TEXT(":"),&Source,&Id);if(!ReserveLabels.Contains(Pair.Key))ReserveLabels.Add(Pair.Key,Source+TEXT(" held item #")+Id);
  if(ReserveSearch.IsEmpty()||(ReserveLabels.FindRef(Pair.Key)+TEXT(" ")+Pair.Key).Contains(ReserveSearch,ESearchCase::IgnoreCase))ReserveKeys.Add(Pair.Key);
 }
 ReserveKeys.Sort([&](const FString& A,const FString& B){if(ReserveSort==2&&P.HeldReserve.FindRef(A)!=P.HeldReserve.FindRef(B))return P.HeldReserve.FindRef(A)>P.HeldReserve.FindRef(B);const int32 ByName=ReserveLabels.FindRef(A).Compare(ReserveLabels.FindRef(B),ESearchCase::IgnoreCase);return ByName?ByName<0:A<B;});
 const int32 ReservePages=FMath::Max(1,FMath::DivideAndRoundUp(ReserveKeys.Num(),64)),ReservePage=FMath::Clamp(RequestedReservePage>=0?RequestedReservePage:P.FieldCounters.FindRef(TEXT("reservePage")),0,ReservePages-1);
 TArray<V> Reserve;for(int32 I=ReservePage*64;I<FMath::Min(ReserveKeys.Num(),(ReservePage+1)*64);++I)
 {
  const FString& Key=ReserveKeys[I];const FString Label=ReserveLabels.FindRef(Key);
  auto R=MakeShared<FJsonObject>();R->SetStringField(TEXT("key"),Key);R->SetStringField(TEXT("label"),Label);R->SetNumberField(TEXT("quantity"),P.HeldReserve.FindRef(Key));Reserve.Add(MakeShared<FJsonValueObject>(R));
 }
 Root->SetArrayField(TEXT("heldReserve"),Reserve);Root->SetNumberField(TEXT("reserveTotal"),ReserveKeys.Num());Root->SetNumberField(TEXT("reservePage"),ReservePage);Root->SetNumberField(TEXT("reservePages"),ReservePages);Root->SetNumberField(TEXT("mailCount"),P.MailArchive.Num());
 auto Menu=Commands(P);
 if(ReservePages>1)for(int32 Delta:TArray<int32>{-1,1})if(ReservePage+Delta>=0&&ReservePage+Delta<ReservePages)
 {auto C=MakeShared<FJsonObject>();C->SetStringField(TEXT("label"),Delta<0?TEXT("Previous held-item reserve page"):TEXT("Next held-item reserve page"));C->SetStringField(TEXT("action"),TEXT("field_reserve_page"));C->SetStringField(TEXT("arg"),FString::FromInt(ReservePage+Delta));C->SetBoolField(TEXT("enabled"),true);Menu.Insert(MakeShared<FJsonValueObject>(C),0);}
 // Partition the complete action list; never discard a puzzle action to make
 // room for Pokédex/waypoint progress. Navigation is part of the native menu.
 auto SerializeObject=[](const J& Object){FString Text;FJsonSerializer::Serialize(Object,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));return Text;};
 const int32 BaseBytes=FTCHARToUTF8(*SerializeObject(Root)).Length();
 const int32 Budget=FMath::Max(2048,60000-BaseBytes-2048);
 TArray<TArray<V>> Pages;Pages.Add(TArray<V>());int32 Used=0;
 for(const auto& Command:Menu)
 {
  const int32 Bytes=FTCHARToUTF8(*SerializeObject(Command->AsObject())).Length()+1;
  if(!Pages.Last().IsEmpty()&&(Pages.Last().Num()>=32||Used+Bytes>Budget)){Pages.Add(TArray<V>());Used=0;}
  Pages.Last().Add(Command);Used+=Bytes;
 }
 const int32 Page=FMath::Clamp(P.FieldCounters.FindRef(TEXT("commandPage")),0,Pages.Num()-1);auto Display=Pages[Page];
 for(int32 Delta:TArray<int32>{1,-1})if(Page+Delta>=0&&Page+Delta<Pages.Num())
 {
  auto C=MakeShared<FJsonObject>();C->SetStringField(TEXT("label"),FString::Printf(TEXT("%s field actions — page %d/%d"),Delta<0?TEXT("Previous"):TEXT("Next"),Page+Delta+1,Pages.Num()));
  C->SetStringField(TEXT("action"),TEXT("field_command_page"));C->SetStringField(TEXT("arg"),FString::FromInt(Page+Delta));C->SetBoolField(TEXT("enabled"),true);C->SetStringField(TEXT("reason"),FString());Display.Insert(MakeShared<FJsonValueObject>(C),0);
 }
 Root->SetArrayField(TEXT("commands"),Display);Root->SetNumberField(TEXT("commandPage"),Page);Root->SetNumberField(TEXT("commandPages"),Pages.Num());Root->SetNumberField(TEXT("commandTotal"),Menu.Num());
 return Root;

}
FString UNXTFieldGameplay::BuildClientState(const FNXTProfile& P)const
{
 FString Result;const auto State=BuildClientStateObject(P);if(State)FJsonSerializer::Serialize(State.ToSharedRef(),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Result));return Result;
}
void UNXTFieldGameplay::ResetClientState()
{
 ClientState.Reset();ClientRevision=ClientRevision==MAX_int32?0:ClientRevision+1;
}
void UNXTFieldGameplay::ApplyClientState(const FString& Json)
{
 if(Json.Len()>65536)return;J Parsed;if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Parsed)||!Parsed||!Map(S(Parsed,TEXT("map"))))return;
 // Only visual changes require rebuilding nearby components. Counters, Pokédex
 // and command availability can change on each step without reloading map art.
 auto Visual=[&](const J& R){auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("map"),S(R,TEXT("map")));for(const FString& K:TArray<FString>{TEXT("hidden"),TEXT("moved"),TEXT("tiles")})O->SetArrayField(K,A(R,K));FString S;FJsonSerializer::Serialize(O,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&S));return S;};
 if(!ClientState||Visual(ClientState)!=Visual(Parsed))ClientRevision=ClientRevision==MAX_int32?0:ClientRevision+1;ClientState=Parsed;
}
J UNXTFieldGameplay::GetClientState(const FString& MapId)const{return ClientState&&S(ClientState,TEXT("map"))==MapId?ClientState:nullptr;}
