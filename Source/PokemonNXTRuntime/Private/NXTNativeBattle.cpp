#include "NXTNativeBattle.h"
#include "NXTGameplayMath.h"
#include <algorithm>
#include <cmath>
#include <tuple>

namespace NXTNative
{
namespace
{
 template<class T> bool Has(const std::vector<T>& a,const T& x){return std::find(a.begin(),a.end(),x)!=a.end();}
 bool In(int x,std::initializer_list<int> a){return std::find(a.begin(),a.end(),x)!=a.end();}
 int Clamp(int n,int a,int b){return std::max(a,std::min(b,n));}
 double Stage(int n){n=Clamp(n,-6,6);return n>=0?(2.+n)/2.:2./(2.-n);}
 double AccuracyStage(int n){static const double r[]={.33,.36,.43,.5,.6,.75,1,1.33,1.66,2,2.33,2.66,3};return r[Clamp(n,-6,6)+6];}
 struct AudioActorScope {int& actor;int old;AudioActorScope(int& a,int s):actor(a),old(a){actor=s;}~AudioActorScope(){actor=old;}};
 bool FoeStatus(int e){return (e>=18&&e<=24)||(e>=58&&e<=64)||In(e,{1,28,33,49,66,67,82,84,86,90,91,94,100,106,107,113,118,120,143,165,166,167,168,175,177,178,187,191,199,205});}
 bool Sound(int id){return In(id,{45,46,47,48,103,173,195,215,253,304,319,320,336});}
 bool FoeSound(int id){return In(id,{45,46,47,48,103,173,253,304,319,320});}
 bool MimicBanned(int id){return In(id,{102,118,165,166});}
 bool CalledBanned(int id){return MimicBanned(id)||In(id,{68,168,182,194,197,203,214,243,264,266,270,271,289,343});}
 int StatOrder(int index){static const int p[]={1,2,3,4,5,0,6};return p[Clamp(index,0,6)];}
 double Match(int type,const std::vector<int>& types){double r=1;std::set<int> seen;for(int t:types)if(seen.insert(t).second)r*=NXTMath::TypeMultiplier(type,t);return r;}
}
const Move& Battle::MoveAt(int id)const{return db->moves.at(id);}
const Species& Battle::SpeciesAt(const Creature& c)const{return db->species.at(c.species);}
const Rule& Battle::Held(const Creature& c)const{static const Rule empty;auto i=db->items.find(c.held);return i==db->items.end()?empty:i->second.held;}
const Rule& Battle::ItemRule(const std::string& k)const{static const Rule empty;auto i=db->items.find(k);return i==db->items.end()?empty:i->second.rule;}
int Battle::HeldCode(const Creature& c)const{auto i=db->items.find(c.held);return i==db->items.end()?0:i->second.legacy;}
int Battle::PPMax(const Slot& s)const{auto i=db->moves.find(s.id);if(i==db->moves.end())return 0;return i->second.pp+i->second.pp*Clamp(s.ups,0,3)/5;}
void Battle::Log(const std::string& s){logs.push_back(s.substr(0,512));if(logs.size()>22)logs.erase(logs.begin(),logs.begin()+static_cast<std::ptrdiff_t>(logs.size()-22));}
void Battle::Audio(const std::string& cue,int side,std::map<std::string,std::string> text,std::map<std::string,double> numbers)
{
 if(audioEvents.size()>=128)return;AudioEvent event;event.sequence=static_cast<int>(audioEvents.size());event.side=side;event.cue=cue;event.text=std::move(text);event.numbers=std::move(numbers);
 if(side>=0&&side<2){const int monSide=cue.rfind("capture_",0)==0?1-side:side;if(!rosters[monSide].empty()){const auto& c=Mon(monSide);auto species=event.text.find("species");if(species!=event.text.end()&&species->second==c.species){event.text["uid"]=c.uid;event.text["variety"]=c.variety;event.numbers["shiny"]=c.variety=="shiny"?1:0;}}}audioEvents.push_back(std::move(event));
}
void Battle::ResetAudio(){audioRevision=audioRevision==2147483647?0:audioRevision+1;audioEvents.clear();}
bool Battle::Fail(int side){Log("But it failed!");Audio("no_effect",side==-2?audioActor:side);return false;}
std::array<int,6> Battle::Stats(const Creature& c)const{std::array<int,6> v{};const auto& sp=SpeciesAt(c);for(int i=0;i<6;++i)v[i]=NXTMath::Stat(sp.base[i],c.level,c.iv[i],c.ev[i],c.nature,i,sp.name=="Shedinja");return v;}
int Battle::MaxHP(const Creature& c)const{return Stats(c)[0];}
int Battle::Ability(const Creature& c)const{auto i=c.vol.numbers.find("ability");if(i!=c.vol.numbers.end())return i->second;auto a=SpeciesAt(c).abilities;int slot=c.abilitySlot>=0?c.abilitySlot:static_cast<int>(c.personality&1);return a[1]&&(slot&1)?a[1]:a[0];}
std::vector<int> Battle::Types(const Creature& c)const{auto t=tera.find(c.uid);if(t!=tera.end())return {t->second};if(!c.vol.types.empty())return c.vol.types;if(Ability(c)==59&&SpeciesAt(c).name=="Castform"){auto w=Weather();return {w=="sun"?10:w=="rain"?11:w=="hail"?15:0};}return SpeciesAt(c).types;}
std::string Battle::Weather()const{for(int s=0;s<2;++s)if(Mon(s).hp>0&&In(Ability(Mon(s)),{13,76}))return "";return weather;}
void Battle::Start(const Database& d,const std::array<std::vector<Creature>,2>& teams,const std::string& k,const std::string& t,std::uint32_t seed)
{
 auto bounded=rng.bounded;auto scalar=rng.scalar;*this=Battle();db=&d;rosters=teams;kind=k;terrain=t;rng.engine.seed(seed);rng.bounded=bounded;rng.scalar=scalar;
 for(int s=0;s<2;++s){if(rosters[s].empty()||rosters[s].size()>6){ended=true;Log("Battle teams must contain 1 to 6 creatures.");return;}bool found=false;for(std::size_t i=0;i<rosters[s].size();++i){auto& c=rosters[s][i];if(!d.species.count(c.species)||c.uid.empty()||c.level<1||c.level>100||c.moves.size()>4){ended=true;Log("Invalid creature.");return;}for(auto& m:c.moves)if(!d.moves.count(m.id)){ended=true;Log("Unknown move.");return;}c.vol=Volatile();caughtSpecies[s].insert(c.species);if(!found&&c.hp>0){active[s]=static_cast<int>(i);found=true;}}if(!found){ended=true;Log("Battle team has no healthy creature.");return;}}
 safari=kind=="wild"&&terrain=="safari";const auto& sp=SpeciesAt(Mon(1));safariCatch=sp.catchRate*100/1275;safariEscape=std::max(2,sp.safariFleeRate*100/1275);
 Log(kind=="wild"?SpeciesAt(Mon(1)).name+" appeared!":"The battle began.");Audio("battle_start",-1,{{"kind",kind}});if(safari)Audio("sendout",1,{{"species",Mon(1).species}});if(!safari){Entry(1,true);Entry(0,true);}RecordParticipants();
}
void Battle::RecordParticipants(){if(safari)return;for(int s=0;s<2;++s)if(Mon(s).hp>0&&(Held(Mon(s)).number("prizeMoney")||Held(Mon(s)).ratios.count("prizeMoney")))prizeMultipliers[s]=2;if(kind!="duel"&&Mon(0).hp>0&&Mon(1).hp>0)participants[Mon(1).uid].insert(Mon(0).uid);}
void Battle::Entry(int s,bool initial,const std::optional<Volatile>& baton)
{
 auto& c=Mon(s);c.vol=baton?*baton:Volatile();c.vol.set("enteredTurn",initial?turn:turn+1);RecordParticipants();Audio("sendout",s,{{"species",c.species}});if(c.variety=="shiny")Audio("shiny",s,{{"species",c.species}});
 if(!initial&&sides[s].spikes&&!Has(Types(c),2)&&Ability(c)!=26){int den=sides[s].spikes==1?8:sides[s].spikes==2?6:4;LoseHP(s,std::max(1,MaxHP(c)/den),"spikes");}EntryAbility(s);ConsumeItem(s);
}
void Battle::EntryAbility(int s){auto& c=Mon(s);auto& e=Mon(1-s);switch(Ability(c)){case 2:weather="rain";weatherTurns=0;break;case 22:if(e.hp>0)ChangeStage(1-s,1,-1,s);break;case 45:weather="sand";weatherTurns=0;break;case 70:weather="sun";weatherTurns=0;break;case 36:if(e.hp>0&&Ability(e))c.vol.set("ability",Ability(e));break;default:break;}}
void Battle::Switch(int s,int index,const std::optional<Volatile>& baton){if(index<0||index>=static_cast<int>(rosters[s].size())||rosters[s][index].hp<=0)return;auto& old=Mon(s);if(Ability(old)==30){old.status.clear();old.sleep=0;}active[s]=index;Log("Go, "+SpeciesAt(Mon(s)).name+"!");Entry(s,false,baton);}
std::vector<int> Battle::Usable(int s)const
{
 const auto& c=Mon(s);const auto& v=c.vol;const auto& enemy=Mon(1-s);std::vector<int> out;const auto& moves=Moves(c);
 for(std::size_t i=0;i<moves.size();++i){auto q=moves[i];auto m=db->moves.find(q.id);if(m==db->moves.end())continue;int forced=v.get("forcedMove");if(forced&&q.id==forced&&v.get("multiTurnPP")==q.id){out.push_back(static_cast<int>(i));continue;}if(q.pp<=0||(forced&&q.id!=forced)||(v.get("disabledMove")==q.id&&v.get("disableTurns")>0)||(v.get("encoreMove")&&v.get("encoreTurns")>0&&q.id!=v.get("encoreMove"))||(v.get("torment")&&v.get("lastMove")==q.id)||(v.get("tauntTurns")>0&&m->second.power==0)||(Held(c).number("choice")&&v.get("choiceMove")&&q.id!=v.get("choiceMove")))continue;bool blocked=false;if(enemy.vol.get("imprison"))for(auto f:Moves(enemy))if(f.id==q.id)blocked=true;if(!blocked)out.push_back(static_cast<int>(i));}return out;
}
bool Battle::Choose(int s,const Action& a,std::string& error)
{
 error.clear();if(s<0||s>1||ended||choices[s]){error="Battle action is unavailable.";return false;}auto fail=[&](const char* m){error=m;return false;};
 if(safari&&s==0&&a.kind!="capture"&&a.kind!="bait"&&a.kind!="rock"&&a.kind!="run"&&a.kind!="forfeit")return fail("Choose a Safari action.");
 if(a.kind=="attack"){auto u=Usable(s);if(!Has(u,a.slot)&&!(a.slot==-1&&u.empty()))return fail("That move is unavailable or has no PP.");if(a.tera&&(kind=="duel"||items[s]["teraorb"]<=0||teraUsed[s]))return fail("Terastallization is unavailable.");}
 else if(a.kind=="switch"){if(Trapped(s)||a.index<0||a.index>=static_cast<int>(rosters[s].size())||a.index==active[s]||rosters[s][a.index].hp<=0)return fail("That Pokemon cannot switch.");}
 else if(a.kind=="capture"||a.kind=="item"){if(kind=="duel"||!db->items.count(a.item)||!items[s].count(a.item)||items[s].at(a.item)<=0)return fail("That item is unavailable.");if(a.kind=="capture"){if(kind!="wild"||ItemRule(a.item).str("effect")!="capture")return fail("Only wild Pokemon can be captured.");if(ItemRule(a.item).number("safariOnly")&&!safari)return fail("Safari Balls require Safari play.");if(safari&&!ItemRule(a.item).number("safariOnly"))return fail("Use a Safari Ball.");}else if(!ApplyItem(s,a.item,a.index,a.slot,error,true))return false;}
 else if(a.kind=="run"){if(kind=="trainer"||(!safari&&Trapped(s)&&Ability(Mon(s))!=50&&!Held(Mon(s)).number("alwaysRun")))return fail("You cannot escape.");}
 else if(a.kind=="bait"||a.kind=="rock"){if(!safari||s!=0)return fail("Safari action unavailable.");}
 else if(a.kind!="forfeit"&&a.kind!="pass"&&a.kind!="safari_flee"&&a.kind!="safari_watch")return fail("Unknown battle action.");choices[s]=a;return true;
}
int Battle::Stat(int s,int index,bool ca,bool cd)const
{
 const auto& c=Mon(s);auto base=Stats(c);int n=c.vol.stages[index];if(ca&&n<0)n=0;if(cd&&n>0)n=0;double val=(c.vol.overrideStats&&index>0?c.vol.stats[index]:base[index])*Stage(n);int a=Ability(c),item=HeldCode(c);auto name=SpeciesAt(c).name;
 if(index==1){if(c.status=="burn"&&a!=62)val*=.5;if(In(a,{37,74}))val*=2;if(a==55)val*=1.5;if(a==62&&!c.status.empty())val*=1.5;if(item==186)val*=1.5;if(item==224&&(name=="Cubone"||name=="Marowak"))val*=2;}
 if(index==2){if(a==63&&!c.status.empty())val*=1.5;if(item==223&&name=="Ditto"&&!c.vol.get("transformed"))val*=2;}
 if(index==3){if(c.status=="paralysis")val*=.25;if(a==33&&Weather()=="rain")val*=2;if(a==34&&Weather()=="sun")val*=2;}
 if(index==4){if(item==202&&name=="Pikachu")val*=2;if(item==192&&name=="Clamperl")val*=2;if(item==191&&(name=="Latios"||name=="Latias"))val*=1.5;}
 if(index==5){if(item==193&&name=="Clamperl")val*=2;if(item==191&&(name=="Latios"||name=="Latias"))val*=1.5;}auto r=Held(c).ratio("stats:"+std::to_string(index));return std::max(1,static_cast<int>(val*r[0]/std::max(1,r[1])));
}
bool Battle::Resolve(std::string& error)
{
 error.clear();if(ended||!choices[0]||!choices[1]){error="Waiting for both actions.";return false;}if(safari){ResolveSafari();return true;}
 protectedIds.clear();logs.clear();experience.clear();damageRecords.clear();damaged.clear();acted.clear();RecordParticipants();ResetAudio();
 for(int s=0;s<2;++s)if(choices[s]->tera){auto& c=Mon(s);teraOriginal[c.uid]=SpeciesAt(c).types;tera[c.uid]=teraOriginal[c.uid][0];teraUsed[s]=true;Audio("stat_change",s,{{"species",c.species},{"stat","tera"}});}
 auto priority=[&](int s){const auto& a=*choices[s];int p=a.kind=="forfeit"?11:a.kind=="run"?10:a.kind=="switch"?6:(a.kind=="capture"||a.kind=="item"||a.kind=="pass")?5:0;if(a.kind=="attack"){const auto& m=MoveAt(a.slot<0?165:Moves(Mon(s))[a.slot].id);p=m.priority;if(m.effect==128&&choices[1-s]->kind=="switch")p=7;}int quick=HeldCode(Mon(s))==183&&rng.real()<.2;return std::make_tuple(p,quick,Stat(s,3),rng.real());};
 auto p0=priority(0),p1=priority(1);std::array<int,2> order=p0>=p1?std::array<int,2>{0,1}:std::array<int,2>{1,0};
 for(int s:order){if(ended)break;auto& c=Mon(s);if(c.hp<=0)continue;auto a=*choices[s];std::string uid=c.uid;if(a.kind=="run"||a.kind=="forfeit"){if(a.kind=="forfeit"||kind=="duel"){ended=true;winner=1-s;Audio("escape",s);break;}TryRun(s);continue;}if(a.kind=="switch"){Switch(s,a.index);acted.insert(uid);continue;}if(a.kind=="item"){std::string e;ApplyItem(s,a.item,a.index,a.slot,e);continue;}if(a.kind=="capture"){Capture(s,a.item);continue;}if(a.kind=="pass")continue;if(Mon(1-s).hp<=0)continue;Attack(s,a);acted.insert(uid);}
 if(!ended)EndTurn();CollectExperience();ResolveFaints();bool alive0=false,alive1=false;for(auto& c:rosters[0])alive0|=c.hp>0;for(auto& c:rosters[1])alive1|=c.hp>0;if(!alive0&&!alive1){ended=true;winner=kind=="duel"?-1:1;}if(ended)Audio("battle_end");RecordParticipants();choices={};++turn;return true;
}

bool Battle::PreMove(int s,const Move& m)
{
 auto& c=Mon(s);auto& v=c.vol;if(v.pop("flinch")){Log("Flinched!");return false;}if(v.pop("recharge")){Log("Must recharge!");return false;}if(Ability(c)==54){int loaf=v.get("truantLoaf");v.set("truantLoaf",!loaf);if(loaf)return false;}
 if(c.status=="sleep"){c.sleep=std::max(0,c.sleep-(Ability(c)==48?2:1));if(c.sleep<=0){c.status.clear();Audio("status_clear",s,{{"species",c.species},{"status","sleep"}});}else if(!In(m.effect,{92,97})){Audio("status",s,{{"species",c.species},{"status","sleep"}});return false;}}
 if(c.status=="freeze"){if(m.effect==125||rng.real()<.2){c.status.clear();Audio("status_clear",s,{{"species",c.species},{"status","freeze"}});}else return false;}if(c.status=="paralysis"&&rng.real()<.25){Audio("status",s,{{"species",c.species},{"status","paralysis"}});return false;}
 if(v.get("confusionTurns")>0){int n=v.get("confusionTurns")-1;v.set("confusionTurns",n);if(n>0&&rng.real()<.5){double raw=((2*c.level/5+2)*40.*Stat(s,1)/std::max(1,Stat(s,2))/50.)+2;Damage(s,s,std::max(1,static_cast<int>(raw*rng.between(85,100)/100.)),nullptr,false,false,false,1.,"confusion");return false;}}
 if(!v.str("attractSource").empty()&&Mon(1-s).uid!=v.str("attractSource"))v.clear("attractSource");if(!v.str("attractSource").empty()&&rng.real()<.5)return false;if(m.effect==170&&damaged.count(c.uid))return Fail(s);return true;
}
void Battle::Attack(int s,const Action& a)
{
 auto& c=Mon(s);auto& v=c.vol;int slot=a.slot,id=slot<0?165:Moves(c).at(slot).id;if(v.get("forcedMove")&&v.get("forcedMove")!=id){id=v.get("forcedMove");slot=-1;for(std::size_t i=0;i<Moves(c).size();++i)if(Moves(c)[i].id==id)slot=static_cast<int>(i);}const auto& m=MoveAt(id);if(!PreMove(s,m))return;
 if(!In(m.effect,{111,116}))v.set("protectChain",0);if(m.effect!=81)v.clear("rage");if(m.effect!=98)v.clear("destinyBond");if(m.effect!=194)v.clear("grudge");if(m.effect!=119)v.clear("furyCutter");
 if(slot>=0&&v.get("multiTurnPP")!=id){int cost=m.target!=16&&Ability(Mon(1-s))==46?2:1;auto& q=Moves(c)[slot];q.pp=std::max(0,q.pp-cost);if(Held(c).number("choice")&&!v.get("choiceMove"))v.set("choiceMove",id);}
 Log(SpeciesAt(c).name+" used "+m.name+"!");Audio("move",s,{{"species",c.species}},{{"move",id},{"moveType",m.type}});lastMove[s]=id;lastMoveTarget[s]=Mon(1-s).uid;v.set("lastMove",id);Execute(s,id,a);ConsumeItem(s);ConsumeItem(1-s);
}
bool Battle::Accuracy(int s,const Move& m)
{
 auto& c=Mon(s);auto& e=Mon(1-s);auto& v=e.vol;if(v.str("lockOnSource")==c.uid&&v.get("lockOnTurns")>0)return true;if(In(m.effect,{17,78}))return true;double a=m.accuracy;if(m.effect==152){auto w=Weather();if(w=="rain")return true;if(w=="sun")a=50;}if(!a)return true;int evasion=v.get("foresight")?0:v.stages[6];a*=AccuracyStage(c.vol.stages[0]-evasion);auto ar=Held(c).ratio("accuracy"),er=Held(e).ratio("evasion");a=a*ar[0]/std::max(1,ar[1])*er[0]/std::max(1,er[1]);if(Ability(c)==14)a*=1.3;if(Ability(c)==55&&m.category==0)a*=.8;if(Ability(e)==8&&Weather()=="sand")a*=.8;if(HeldCode(e)==179)a*=.9;return rng.range(100)<Clamp(static_cast<int>(a),1,100);
}
bool Battle::Protected(int s,const Move& m){if(protectedIds.count(Mon(s).uid)&&(m.flags&2)){Log("Protected itself!");Audio("protected",s,{{"species",Mon(s).species}});return true;}return false;}
bool Battle::SemiBlocked(int s,const Move& m){auto& e=Mon(1-s);auto& v=e.vol;auto semi=v.str("semi");if(semi.empty())return false;if(v.str("lockOnSource")==Mon(s).uid&&v.get("lockOnTurns")>0)return false;bool allowed=(semi=="fly"&&(m.name=="Thunder"||m.name=="Gust"||m.name=="Twister"||m.name=="Sky Uppercut"))||(semi=="dig"&&(m.name=="Earthquake"||m.name=="Magnitude"))||(semi=="dive"&&(m.name=="Surf"||m.name=="Whirlpool"));if(!allowed){Log("The attack missed!");Audio("miss",s);}return !allowed;}
bool Battle::Critical(int s,const Move& m){auto& c=Mon(s);if(In(Ability(Mon(1-s)),{4,75}))return false;int n=In(m.effect,{39,43,75,200,209})?1:0;if(c.vol.get("focusEnergy"))n+=2;int item=HeldCode(c);if(item==198)++n;if(item==222&&SpeciesAt(c).name=="Chansey")n+=2;if(item==225&&SpeciesAt(c).name.find("Farfetch")!=std::string::npos)n+=2;static const int den[]={16,8,4,3,2};return rng.range(den[std::min(4,n)])==0;}
double Battle::TypeMultiplier(int source,int target,int typ,const Move& m){(void)source;(void)m;auto& c=Mon(target);auto types=Types(c);if(c.vol.get("foresight")&&In(typ,{0,1})&&Has(types,7)){types.erase(std::remove(types.begin(),types.end(),7),types.end());if(types.empty())types.push_back(0);}double v=Match(typ,types);int a=Ability(c);if(typ==4&&a==26)return 0;if((typ==13&&a==10)||(typ==11&&a==11)){Heal(target,std::max(1,MaxHP(c)/4),true);return 0;}if(typ==10&&a==18){c.vol.set("flashFire");return 0;}return v;}
Battle::DamageResult Battle::Calculate(int s,const Move& m,int power,int typ)
{
 auto& c=Mon(s);auto& e=Mon(1-s);DamageResult r;r.physical=m.category==0;r.critical=Critical(s,m);int atk=Stat(s,r.physical?1:4,r.critical),def=Stat(1-s,r.physical?2:5,false,r.critical);if(m.effect==7)def=std::max(1,def/2);const auto& h=Held(c);if(h.number("boostType",-1)==typ){auto ratio=h.ratio("boost");power=power*ratio[0]/std::max(1,ratio[1]);}auto w=Weather();if(w=="sun")power=typ==10?power*3/2:typ==11?power/2:power;else if(w=="rain")power=typ==11?power*3/2:typ==10?power/2:power;
 for(int q=0;q<2;++q){if(Mon(q).vol.get("mudSport")&&typ==13){power=std::max(1,power/2);break;}}for(int q=0;q<2;++q){if(Mon(q).vol.get("waterSport")&&typ==10){power=std::max(1,power/2);break;}}
 if(Ability(c)==18&&c.vol.get("flashFire")&&typ==10)power=power*3/2;if(Ability(e)==47&&In(typ,{10,15}))power=std::max(1,power/2);int a=Ability(c);if(In(a,{65,66,67,68})&&c.hp*3<=MaxHP(c)){int t=a==65?12:a==66?10:a==67?11:6;if(t==typ)power=power*3/2;}if(c.vol.get("chargeElectric")>0&&typ==13)power*=2;
 r.multiplier=TypeMultiplier(s,1-s,typ,m);if(Ability(e)==25&&r.multiplier<=1&&m.power>0)r.multiplier=0;int raw=NXTMath::BaseDamage(c.level,std::max(1,power),atk,def);if(!r.critical){if(r.physical&&sides[1-s].reflect>0)raw=std::max(1,raw/2);if(!r.physical&&sides[1-s].lightScreen>0)raw=std::max(1,raw/2);}double stab=Has(Types(c),typ)?1.5:1.;auto ti=tera.find(c.uid);if(ti!=tera.end()){bool original=Has(teraOriginal[c.uid],typ);stab=typ==ti->second&&original?2.:(typ==ti->second||original)?1.5:1.;}r.amount=r.multiplier?std::max(1,static_cast<int>(raw*stab*r.multiplier*(r.critical?2:1)*rng.between(85,100)/100.)):0;return r;
}
int Battle::Damage(int source,int target,int amount,const Move* m,bool physical,bool direct,bool critical,double effectiveness,const std::string& reason)
{
 auto& c=Mon(target);auto& v=c.vol;if(direct&&source!=target&&v.get("substituteHp")>0){int hit=std::min(amount,v.get("substituteHp"));v.set("substituteHp",v.get("substituteHp")-hit);if(v.get("substituteHp")<=0)v.clear("substituteHp");return hit;}int actual=std::min(c.hp,std::max(0,amount));if(actual<=0)return 0;if(actual>=c.hp&&HeldCode(c)==196&&rng.real()<.1)actual=c.hp-1;if(v.get("endure")&&actual>=c.hp)actual=c.hp-1;c.hp=std::max(0,c.hp-actual);if(m&&m->type==10&&c.status=="freeze"){c.status.clear();c.sleep=0;Audio("status_clear",target,{{"species",c.species},{"status","freeze"}});}
 if(source!=target&&direct){DamageRecord r{actual,source,m?m->id:0,physical};auto prior=damageRecords.find(c.uid);if(prior!=damageRecords.end()&&prior->second.source==source&&prior->second.physical==physical&&prior->second.move==r.move)r.damage+=prior->second.damage;damageRecords[c.uid]=r;damaged.insert(c.uid);if(v.get("bideTurns"))v.set("bideDamage",v.get("bideDamage")+actual);if(v.get("rage")&&c.hp>0)ChangeStage(target,1,1,target);}
 if(m){Audio("hit",target,{{"species",c.species}},{{"effectiveness",effectiveness},{"critical",critical?1.:0.},{"damage",actual}});Log(SpeciesAt(c).name+" lost "+std::to_string(actual)+" HP.");if(c.hp>0&&Ability(c)==16&&!Has(Types(c),m->type))v.types={m->type};}else Audio("damage",target,{{"species",c.species},{"reason",reason}},{{"amount",actual}});return actual;
}
int Battle::LoseHP(int s,int amount,const std::string& reason){auto& c=Mon(s);int d=std::min(c.hp,std::max(1,amount));c.hp-=d;Log(SpeciesAt(c).name+" is hurt by "+reason+".");Audio("damage",s,{{"species",c.species},{"reason",reason}},{{"amount",d}});return d;}
bool Battle::Heal(int s,int amount,bool quiet){auto& c=Mon(s);int old=c.hp;c.hp=std::min(MaxHP(c),c.hp+std::max(1,amount));if(c.hp==old)return quiet?false:Fail(s);if(!quiet)Log("Recovered HP.");Audio("recover",s,{{"species",c.species}},{{"amount",c.hp-old}});return true;}
void Battle::Fixed(int s,int target,int amount,const Move& m){if(!Accuracy(s,m)){Log("The attack missed!");Audio("miss",s);return;}if(Protected(target,m)||SemiBlocked(s,m))return;double mult=TypeMultiplier(s,target,m.type,m);if(Ability(Mon(target))==25&&mult<=1)mult=0;if(!mult){Log("It had no effect.");Audio("no_effect",target);return;}Damage(s,target,std::max(1,amount),&m,m.category==0);}
bool Battle::Secondary(int s,const Move& m){if(Ability(Mon(1-s))==19)return false;double chance=m.chance/100.;if(Ability(Mon(s))==32)chance=std::min(1.,chance*2);return chance>0&&rng.real()<chance;}
void Battle::SecondaryStatus(int s,const std::string& status,const Move& m){if(Secondary(s,m))Status(1-s,status,s);}
bool Battle::Status(int s,const std::string& status,int source,bool ignore,bool rest)
{
 auto& c=Mon(s);auto& v=c.vol;auto types=Types(c);int a=Ability(c);if(!c.status.empty()||(v.get("substituteHp")>0&&source>=0&&source!=s))return false;if(!ignore&&source>=0&&source!=s&&sides[s].safeguard>0)return false;
 if((status=="poison"||status=="toxic")&&(Has(types,3)||Has(types,8)||a==17))return false;if(status=="burn"&&(Has(types,10)||a==41))return false;if(status=="freeze"&&(Has(types,15)||a==40))return false;if(status=="sleep"&&(In(a,{15,72})||Mon(0).vol.get("uproarTurns")>0||Mon(1).vol.get("uproarTurns")>0))return false;if(status=="paralysis"&&a==7)return false;c.status=status;c.sleep=rest?2:status=="sleep"?rng.between(2,5):0;if(status=="toxic")v.set("toxicCounter",1);Log(SpeciesAt(c).name+" became "+status+".");Audio("status",s,{{"species",c.species},{"status",status}});ConsumeItem(s);if(source>=0&&source!=s&&a==28&&(status=="poison"||status=="toxic"||status=="burn"||status=="paralysis"))Status(source,status,s,true);return true;
}
bool Battle::Confuse(int s,int source,bool ignore){auto& c=Mon(s);auto& v=c.vol;if(Ability(c)==20||v.get("confusionTurns")>0||(v.get("substituteHp")>0&&source>=0&&source!=s))return false;if(!ignore&&source>=0&&source!=s&&sides[s].safeguard>0)return false;v.set("confusionTurns",rng.between(2,5));Log("Became confused!");ConsumeItem(s);return true;}
bool Battle::Flinch(int s){auto& c=Mon(s);if(Ability(c)==39||acted.count(c.uid))return false;c.vol.set("flinch");return true;}
bool Battle::ChangeStage(int s,int index,int delta,int source,bool self)
{
 auto& c=Mon(s);int a=Ability(c);if(delta<0&&source>=0&&source!=s&&!self){if(sides[s].mist>0||sides[s].guardSpec>0||In(a,{29,73})||(index==0&&a==51)||(index==1&&a==52)||c.vol.get("substituteHp")>0)return Fail(source);}int& value=c.vol.stages[index];int old=value;value=Clamp(old+delta,-6,6);if(old==value){if(source>=0)Fail(source);return false;}static const char* names[]={"accuracy","attack","defense","speed","specialAttack","specialDefense","evasion"};Audio(delta>0?"stat_up":"stat_down",s,{{"species",c.species},{"stat",names[index]}});if(delta<0&&HeldCode(c)==180){bool negative=false;for(int t:c.vol.stages)negative|=t<0;if(negative){RemoveItem(c,true);for(int& t:c.vol.stages)if(t<0)t=0;}}return true;
}
std::string Battle::RemoveItem(Creature& c,bool recyclable){std::string old=c.held;if(!old.empty()&&recyclable)c.vol.lastItem=old;c.held.clear();return old;}

void Battle::Called(int s,int id,int depth){if(!db->moves.count(id)){Fail();return;}Log("Called "+MoveAt(id).name+"!");Audio("move",s,{{"species",Mon(s).species}},{{"move",id},{"moveType",MoveAt(id).type}});Action a;Execute(s,id,a,depth+1);}
void Battle::Execute(int s,int id,const Action& action,int depth)
{
 AudioActorScope scope(audioActor,s);if(depth>8){Fail();return;}const auto& m=MoveAt(id);int e=m.effect;auto& c=Mon(s);auto& enemy=Mon(1-s);auto& v=c.vol;auto& ev=enemy.vol;
 if(In(e,{96,110,131,141,163})){Fail();return;}if(FoeSound(id)&&Ability(enemy)==43){Log("It had no effect.");Audio("no_effect",1-s);return;}
 if((m.flags&8)&&ev.pop("snatch")){Called(1-s,id,depth);return;}
 bool foe=m.power==0&&FoeStatus(e);if(foe&&(m.flags&4)&&ev.pop("magicCoat")){Called(1-s,id,depth);return;}if(foe&&!Accuracy(s,m)){Log("The attack missed!");Audio("miss",s);return;}if(foe&&Protected(1-s,m))return;
 auto statusMove=[&](const std::string& status){if(status=="paralysis"&&m.type==13&&TypeMultiplier(s,1-s,13,m)==0){Log("It had no effect.");Audio("no_effect",1-s);return;}if(!Status(1-s,status,s))Fail();};
 if(In(e,{172,176})){Fail();return;}if(e==1){statusMove("sleep");return;}
 if(e==9){int call=lastMove[1-s];if(!db->moves.count(call)||call==id||!(MoveAt(call).flags&16)){Fail();return;}Called(s,call,depth);return;}
 if(e==83){std::vector<int> pool;for(auto& q:db->moves)if(q.first<1024&&!CalledBanned(q.first)&&!In(q.second.effect,{83,95}))pool.push_back(q.first);if(pool.empty()){Fail();return;}Called(s,pool[rng.range(static_cast<int>(pool.size()))],depth);return;}
 if(e==97){if(c.status!="sleep"){Fail();return;}std::vector<int> pool;for(auto q:Moves(c))if(q.id&&q.id!=id&&!In(MoveAt(q.id).effect,{9,26,39,75,83,97,145,151,155,159,170,180}))pool.push_back(q.id);if(pool.empty()){Fail();return;}Called(s,pool[rng.range(static_cast<int>(pool.size()))],depth);return;}
 if(e==180){std::vector<int> pool;for(auto& q:rosters[s])if(q.uid!=c.uid)for(auto move:Moves(q))if(move.id&&!CalledBanned(move.id)&&!In(move.id,{119,274}))pool.push_back(move.id);if(pool.empty()){Fail();return;}Called(s,pool[rng.range(static_cast<int>(pool.size()))],depth);return;}
 if(e==173){static const std::map<std::string,int> table={{"grass",78},{"long_grass",75},{"sand",89},{"underwater",56},{"water",57},{"pond",61},{"mountain",157},{"cave",247},{"building",129},{"plain",129}};auto i=table.find(terrain);Called(s,i==table.end()?129:i->second,depth);return;}
 if(In(e,{39,75,145,151,155}))
 {
  if(v.get("charge")!=id){if(!(e==151&&Weather()=="sun")){v.set("charge",id);v.set("forcedMove",id);v.set("multiTurnPP",id);if(e==155)v.set("semi",id==91?std::string("dig"):id==291?std::string("dive"):std::string("fly"));if(e==145)ChangeStage(s,2,1,s);Log("Preparing its attack!");return;}}
  v.clear("charge");v.clear("semi");v.clear("forcedMove");v.clear("multiTurnPP");
 }
 if(e==26){if(!v.get("bideTurns")){v.set("bideTurns",2);v.set("bideDamage",0);v.set("forcedMove",id);v.set("multiTurnPP",id);return;}int n=v.get("bideTurns")-1;v.set("bideTurns",n);if(n>0)return;int d=v.pop("bideDamage");v.clear("forcedMove");v.clear("multiTurnPP");v.clear("bideTurns");if(d<=0){Fail();return;}Fixed(s,1-s,d*2,m);return;}
 if(e==27&&!v.get("rampageTurns")){v.set("rampageTurns",rng.between(2,3));v.set("forcedMove",id);v.set("multiTurnPP",id);}if(e==159&&!v.get("uproarTurns")){v.set("uproarTurns",rng.between(2,5));v.set("forcedMove",id);v.set("multiTurnPP",id);}if(e==117&&!v.get("rolloutCount")){v.set("rolloutCount",1);v.set("forcedMove",id);v.set("multiTurnPP",id);}
 if(e>=10&&e<=16){ChangeStage(s,StatOrder(e-10),1,s);return;}if(e>=18&&e<=24){ChangeStage(1-s,StatOrder(e-18),-1,s);return;}if(e>=50&&e<=56){ChangeStage(s,StatOrder(e-50),2,s);return;}if(e>=58&&e<=64){ChangeStage(1-s,StatOrder(e-58),-2,s);return;}
 auto screen=[&](int& field){if(field>0)Fail();else field=5;};
 auto weatherHeal=[&](){auto w=Weather();int den=w=="sun"?3:(w=="rain"||w=="sand"||w=="hail")?4:2;Heal(s,std::max(1,MaxHP(c)*(w=="sun"?2:1)/den));};
 auto conversion=[&](bool second){std::vector<int> types;if(second){int last=lastSuccessfulMove[1-s];if(!db->moves.count(last)){Fail();return;}for(int t=0;t<18;++t){double match=Match(MoveAt(last).type,{t});if(match>0&&match<1)types.push_back(t);}}else for(auto q:Moves(c))if(!Has(Types(c),MoveAt(q.id).type))types.push_back(MoveAt(q.id).type);if(types.empty()){Fail();return;}v.types={types[rng.range(static_cast<int>(types.size()))]};};
 switch(e)
 {
 case 25:for(auto& team:rosters)for(auto& q:team)q.vol.stages={};return;
 case 28:ForceSwitch(1-s,s,m);return;
 case 30:conversion(false);return;
 case 32:case 157:Heal(s,std::max(1,MaxHP(c)/2));return;
 case 33:statusMove("toxic");return;
 case 35:screen(sides[s].lightScreen);return;
 case 37:if(c.hp>=MaxHP(c)||!Status(s,"sleep",s,true,true)){Fail();return;}c.hp=MaxHP(c);Audio("recover",s,{{"species",c.species}},{{"amount",MaxHP(c)}});return;
 case 38:OHKO(s,m);return;
 case 46:screen(sides[s].mist);return;
 case 47:if(v.get("focusEnergy")){Fail();return;}v.set("focusEnergy");return;
 case 49:Confuse(1-s,s);return;
 case 57:if(v.get("transformed")||ev.get("transformed")||ev.get("substituteHp")){Fail();return;}v.set("transformed");v.types=Types(enemy);v.set("ability",Ability(enemy));v.species=ev.species.empty()?enemy.species:ev.species;v.stats=Stats(enemy);v.overrideStats=true;v.stages=ev.stages;v.moves=Moves(enemy);v.overrideMoves=true;for(auto& q:v.moves){q.pp=5;q.ups=0;}return;
 case 65:screen(sides[s].reflect);return;
 case 66:statusMove("poison");return;
 case 67:statusMove("paralysis");return;
 case 79:{int cost=std::max(1,MaxHP(c)/4);if(v.get("substituteHp")||c.hp<=cost){Fail();return;}c.hp-=cost;v.set("substituteHp",cost);v.clear("wrapTurns");v.clear("trappedBy");v.clear("wrappedBy");return;}
 case 82:{int last=lastMove[1-s];if(v.get("transformed")||!last||MimicBanned(last)||!db->moves.count(last)){Fail();return;}for(auto q:Moves(c))if(q.id==last){Fail();return;}auto copy=Moves(c);auto it=std::find_if(copy.begin(),copy.end(),[&](const Slot& q){return q.id==id;});if(it==copy.end()){Fail();return;}it->id=last;it->pp=std::min(5,MoveAt(last).pp);it->ups=0;v.moves=copy;v.overrideMoves=true;return;}
 case 84:if(Has(Types(enemy),12)||!ev.str("leechSeedSource").empty()||ev.get("substituteHp")){Fail();return;}ev.set("leechSeedSource",c.uid);return;
 case 85:Log("But nothing happened!");return;
 case 86:{int last=lastMove[1-s];auto& list=Moves(enemy);auto it=std::find_if(list.begin(),list.end(),[&](const Slot& q){return q.id==last;});if(!last||it==list.end()||it->pp<=0||ev.get("disableTurns")){Fail();return;}ev.set("disabledMove",last);ev.set("disableTurns",rng.between(2,5));return;}
 case 90:{int last=lastMove[1-s];bool found=false;for(auto q:Moves(enemy))found|=q.id==last&&q.pp>0;if(!last||In(last,{119,165,227})||ev.get("encoreTurns")||!found){Fail();return;}ev.set("encoreMove",last);ev.set("encoreTurns",rng.between(3,6));return;}
 case 91:{int avg=(c.hp+enemy.hp)/2;c.hp=std::min(MaxHP(c),avg);enemy.hp=std::min(MaxHP(enemy),avg);return;}
 case 93:conversion(true);return;
 case 94:ev.set("lockOnSource",c.uid);ev.set("lockOnTurns",2);return;
 case 95:{int last=lastMove[1-s];if(v.get("transformed")||!last||In(last,{165,166})||!db->moves.count(last)){Fail();return;}for(auto q:c.moves)if(q.id==last){Fail();return;}auto it=std::find_if(c.moves.begin(),c.moves.end(),[&](const Slot& q){return q.id==lastMove[s];});if(it==c.moves.end()){Fail();return;}it->id=last;it->pp=MoveAt(last).pp;it->ups=0;return;}
 case 98:v.set("destinyBond");return;
 case 100:{int last=lastMove[1-s];auto& list=Moves(enemy);auto it=std::find_if(list.begin(),list.end(),[&](const Slot& q){return q.id==last;});if(it==list.end()||it->pp<=1){Fail();return;}it->pp=std::max(0,it->pp-rng.between(2,5));return;}
 case 102:{bool changed=false;for(auto& q:rosters[s])if(!q.status.empty()&&!(id==215&&Ability(q)==43)){q.status.clear();q.sleep=0;changed=true;}if(!changed)Fail();return;}
 case 106:ev.set("trappedBy",c.uid);return;
 case 107:if(enemy.status!="sleep"){Fail();return;}ev.set("nightmare");return;
 case 108:v.set("minimized");ChangeStage(s,6,1,s);return;
 case 109:if(Has(Types(c),7)){int cost=std::max(1,MaxHP(c)/2);if(c.hp<=cost){Fail();return;}c.hp-=cost;ev.set("curseSource",c.uid);}else{ChangeStage(s,3,-1,s,true);ChangeStage(s,1,1,s);ChangeStage(s,2,1,s);}return;
 case 111:Protect(s,false);return;
 case 112:if(sides[1-s].spikes>=3){Fail();return;}++sides[1-s].spikes;return;
 case 113:ev.set("foresight");return;
 case 114:{bool heard=false;for(int q=0;q<2;++q)if(Ability(Mon(q))!=43){Mon(q).vol.set("perish",4);heard=true;}if(!heard)Fail();return;}
 case 115:WeatherSet("sand");return;
 case 116:Protect(s,true);return;
 case 118:ChangeStage(1-s,1,2,s);Confuse(1-s,s);return;
 case 120:Attract(s,1-s);return;
 case 124:screen(sides[s].safeguard);return;
 case 127:{int target=-1;for(std::size_t i=0;i<rosters[s].size();++i)if(static_cast<int>(i)!=active[s]&&rosters[s][i].hp>0){if(target<0)target=static_cast<int>(i);if(rosters[s][i].uid==action.uid){target=static_cast<int>(i);break;}}if(target<0){Fail();return;}Volatile baton;baton.stages=v.stages;for(auto k:{"confusionTurns","focusEnergy","substituteHp","ingrain","perish"})if(v.get(k))baton.set(k,v.get(k));for(auto k:{"leechSeedSource","attractSource"})if(!v.str(k).empty())baton.set(k,v.str(k));Switch(s,target,baton);return;}
 case 132:case 133:case 134:weatherHeal();return;
 case 136:WeatherSet("rain");return;
 case 137:WeatherSet("sun");return;
 case 142:{int cost=MaxHP(c)/2;if(c.hp<=cost||v.stages[1]>=6){Fail();return;}c.hp-=cost;v.stages[1]=6;return;}
 case 143:v.stages=ev.stages;return;
 case 153:if(kind=="wild"){ended=true;winner=-1;Audio("escape",s);}else Fail();return;
 case 156:v.set("defenseCurl");ChangeStage(s,2,1,s);return;
 case 160:if(v.get("stockpile")>=3){Fail();return;}v.set("stockpile",v.get("stockpile")+1);return;
 case 162:{int n=v.pop("stockpile");if(n<=0){Fail();return;}Heal(s,std::max(1,n==1?MaxHP(c)/4:n==2?MaxHP(c)/2:MaxHP(c)));return;}
 case 164:WeatherSet("hail");return;
 case 165:ev.set("torment");return;
 case 166:ChangeStage(1-s,4,1,s);Confuse(1-s,s);return;
 case 167:statusMove("burn");return;
 case 168:if(ev.stages[1]<=-6&&ev.stages[4]<=-6){Fail();return;}ChangeStage(1-s,1,-2,s);ChangeStage(1-s,4,-2,s);c.hp=0;return;
 case 174:v.set("chargeElectric",2);return;
 case 175:ev.set("tauntTurns",2);return;
 case 177:if(Ability(c)==60||Ability(enemy)==60||Held(c).number("mail")||Held(enemy).number("mail")||(c.held.empty()&&enemy.held.empty())){Fail();return;}std::swap(c.held,enemy.held);return;
 case 178:{int other=Ability(enemy);if(!other||other==25){Fail();return;}v.set("ability",other);return;}
 case 179:for(const auto& w:wishes)if(w.target==s){Fail();return;}wishes.push_back({2,s,s,std::max(1,MaxHP(c)/2),0});return;
 case 181:if(v.get("ingrain")){Fail();return;}v.set("ingrain");return;
 case 183:if(acted.count(enemy.uid)){Fail();return;}v.set("magicCoat");return;
 case 184:if(!c.held.empty()||v.lastItem.empty()){Fail();return;}c.held=v.lastItem;v.lastItem.clear();return;
 case 187:if(!enemy.status.empty()||ev.get("yawn")||ev.get("substituteHp")||In(Ability(enemy),{15,72})||Mon(0).vol.get("uproarTurns")>0||Mon(1).vol.get("uproarTurns")>0){Fail();return;}ev.set("yawn",2);return;
 case 191:{int aa=Ability(c),bb=Ability(enemy);if((!aa&&!bb)||aa==25||bb==25){Fail();return;}v.set("ability",bb);ev.set("ability",aa);return;}
 case 192:{bool shared=false;for(auto a:Moves(c))for(auto b:Moves(enemy))shared|=a.id==b.id;if(v.get("imprison")||!shared){Fail();return;}v.set("imprison");return;}
 case 193:if(c.status!="poison"&&c.status!="toxic"&&c.status!="burn"&&c.status!="paralysis"){Fail();return;}c.status.clear();c.sleep=0;return;
 case 194:if(v.get("grudge")){Fail();return;}v.set("grudge");return;
 case 195:if(acted.count(enemy.uid)){Fail();return;}v.set("snatch");return;
 case 199:Confuse(1-s,s);return;
 case 201:v.set("mudSport");return;
 case 205:ChangeStage(1-s,1,-1,s);ChangeStage(1-s,2,-1,s);return;
 case 206:ChangeStage(s,2,1,s);ChangeStage(s,5,1,s);return;
 case 208:ChangeStage(s,1,1,s);ChangeStage(s,2,1,s);return;
 case 210:v.set("waterSport");return;
 case 211:ChangeStage(s,4,1,s);ChangeStage(s,5,1,s);return;
 case 212:ChangeStage(s,1,1,s);ChangeStage(s,3,1,s);return;
 case 213:{static const std::map<std::string,int> types={{"grass",12},{"long_grass",12},{"sand",4},{"underwater",11},{"water",11},{"pond",11},{"mountain",5},{"cave",5},{"building",0},{"plain",0}};auto it=types.find(terrain);v.types={it==types.end()?0:it->second};return;}
 default:Damaging(s,id,m,depth);return;
 }
}

std::optional<std::pair<int,int>> Battle::PowerType(int s,const Move& m)
{
 auto& c=Mon(s);auto& e=Mon(1-s);auto& v=c.vol;int effect=m.effect,type=m.type,power=std::max(1,m.power);
 switch(effect)
 {
 case 99:{int r=48*c.hp/std::max(1,MaxHP(c));power=r<=1?200:r<=4?150:r<=9?100:r<=16?80:r<=32?40:20;break;}
 case 117:power=m.power*(1<<std::max(0,v.get("rolloutCount",1)-1))*(v.get("defenseCurl")?2:1);break;
 case 119:power=std::min(160,m.power*(1<<Clamp(v.get("furyCutter"),0,5)));break;
 case 121:power=std::max(1,Clamp(c.friendship,0,255)*10/25);break;
 case 122:{int r=rng.range(256);if(r>=204){if(e.hp>=MaxHP(e))Fail();else Heal(1-s,std::max(1,MaxHP(e)/4));return std::nullopt;}power=r<102?40:r<178?80:120;break;}
 case 123:power=std::max(1,(255-Clamp(c.friendship,0,255))*10/25);break;
 case 126:{int r=rng.range(100),mag=r<5?4:r<15?5:r<35?6:r<65?7:r<85?8:r<95?9:10;static const int p[]={10,30,50,70,90,110,150};power=p[mag-4];Log("Magnitude "+std::to_string(mag)+"!");break;}
 case 135:{int bits=0,second=0;for(int i=0;i<6;++i){bits|=(c.iv[i]&1)<<i;second|=((c.iv[i]>>1)&1)<<i;}int raw=bits*15/63+1;type=raw>=9?raw+1:raw;power=second*40/63+30;break;}
 case 161:if(!v.get("stockpile")){Fail();return std::nullopt;}power=100*v.pop("stockpile");break;
 case 169:if(c.status=="poison"||c.status=="toxic"||c.status=="burn"||c.status=="paralysis")power*=2;break;
 case 171:if(e.status=="paralysis")power*=2;break;
 case 185:if(damaged.count(c.uid))power*=2;break;
 case 190:power=std::max(1,150*c.hp/std::max(1,MaxHP(c)));break;
 case 196:{int weight=SpeciesAt(e).weight;power=weight<100?20:weight<250?40:weight<500?60:weight<1000?80:weight<2000?100:120;break;}
 case 203:{auto w=Weather();if(!w.empty()){power*=2;type=w=="sun"?10:w=="rain"?11:w=="sand"?5:15;}break;}
 default:break;
 }
 if(effect==151&&(Weather()=="rain"||Weather()=="sand"||Weather()=="hail"))power=std::max(1,power/2);if(In(effect,{146,149})&&e.vol.str("semi")=="fly")power*=2;if(In(effect,{147,126})&&e.vol.str("semi")=="dig")power*=2;if((m.name=="Surf"||m.name=="Whirlpool")&&e.vol.str("semi")=="dive")power*=2;if(effect==150&&e.vol.get("minimized"))power*=2;if(effect==128&&choices[1-s]&&choices[1-s]->kind=="switch")power*=2;return std::make_pair(type,power);
}
void Battle::Damaging(int s,int id,const Move& m,int depth)
{
 (void)depth;int effect=m.effect;auto& c=Mon(s);auto& e=Mon(1-s);auto& v=c.vol;auto& ev=e.vol;
 // Explicit damaging dispatch: no unknown effect is silently treated as HIT.
 if(!In(effect,{0,2,3,4,5,6,7,8,26,27,29,31,34,36,38,39,40,41,42,43,44,45,48,68,69,70,71,72,73,74,75,76,77,78,80,81,87,88,89,92,99,101,103,104,105,117,119,121,122,123,125,126,128,129,130,135,138,139,140,144,145,146,147,148,149,150,151,152,154,155,158,159,161,169,170,171,182,185,186,188,189,190,196,197,198,200,202,203,204,207,209,17})){Fail();return;}
 if(effect==158&&v.get("enteredTurn")!=turn){Fail();return;}if(effect==7){if(Ability(Mon(0))==6||Ability(Mon(1))==6){Fail();return;}c.hp=0;Audio("damage",s,{{"species",c.species},{"reason","selfdestruct"}});}
 if(effect==186){sides[1-s].reflect=0;sides[1-s].lightScreen=0;}if(effect==148){if(!Accuracy(s,m)){Log("The attack missed!");Audio("miss",s);return;}int raw=NXTMath::BaseDamage(c.level,std::max(1,m.power),Stat(s,4),Stat(1-s,5));future.push_back({3,1-s,s,std::max(1,raw*rng.between(85,100)/100),id});return;}
 if(Sound(id)&&Ability(e)==43){Log("It had no effect.");Audio("no_effect",1-s);return;}if((effect==8&&e.status!="sleep")||(effect==92&&c.status!="sleep")){Fail();return;}
 if(In(effect,{89,144})){auto rec=damageRecords.find(c.uid);if(rec==damageRecords.end()||rec->second.source!=1-s||rec->second.physical!=(effect==89)){Fail();return;}Fixed(s,1-s,rec->second.damage*2,m);return;}
 if(effect==87){Fixed(s,1-s,c.level,m);return;}if(effect==88){int r;do{r=rng.range(16);}while(r>10);Fixed(s,1-s,std::max(1,c.level*(50+r*10)/100),m);return;}if(effect==40){Fixed(s,1-s,std::max(1,e.hp/2),m);return;}if(effect==41||effect==130){Fixed(s,1-s,effect==41?40:20,m);return;}if(effect==189){if(e.hp<=c.hp){Fail();return;}Fixed(s,1-s,e.hp-c.hp,m);return;}if(effect==38){OHKO(s,m);return;}
 int hits=1;if(effect==29){int r=rng.range(8);hits=r<3?2:r<6?3:r==6?4:5;}else if(In(effect,{44,77}))hits=2;else if(effect==104)hits=3;else if(effect==154){BeatUp(s,m);return;}
 if(effect!=104&&!Accuracy(s,m))
 {
  if(effect==45){auto p=PowerType(s,m);auto d=Calculate(s,m,p?p->second:m.power,p?p->first:m.type);if(d.multiplier)LoseHP(s,std::max(1,d.amount/2),"crash");Audio("miss",s);}if(effect==117){v.clear("rolloutCount");v.clear("forcedMove");v.clear("multiTurnPP");}if(effect==27)AdvanceRepeat(s,"rampageTurns",true);if(effect==159)AdvanceRepeat(s,"uproarTurns");if(effect==119)v.clear("furyCutter");return;
 }
 if(Protected(1-s,m)||SemiBlocked(s,m))return;auto p=PowerType(s,m);if(!p)return;int type=p->first,power=p->second,total=0,landed=0;
 for(int h=0;h<hits;++h){if(e.hp<=0)break;if(effect==104&&!Accuracy(s,m))break;auto d=Calculate(s,m,effect==104?power*(h+1):power,type);if(d.multiplier==0){if(!landed){Log("It had no effect.");Audio("no_effect",1-s);}break;}if(effect==101)d.amount=std::min(d.amount,std::max(0,e.hp-1));if(d.amount<=0)break;Move resolved=m;resolved.type=type;int dealt=Damage(s,1-s,d.amount,&resolved,d.physical,true,d.critical,d.multiplier);total+=dealt;++landed;if(dealt<=0)break;}
 if(landed>1)Log("Hit "+std::to_string(landed)+" times!");if(total<=0)return;lastSuccessfulMove[s]=id;
 if(In(effect,{3,8})){if(Ability(e)==64)LoseHP(s,std::max(1,total/2),"liquid_ooze");else Heal(s,std::max(1,total/2),true);}if(effect==34)payday+=c.level*5;if(effect==42){ev.set("wrapTurns",rng.between(2,5));ev.set("wrappedBy",c.uid);ev.set("trappedBy",c.uid);}if((effect==48||effect==198)&&Ability(c)!=69)LoseHP(s,std::max(1,total/(effect==48?4:3)),"recoil");if(effect==80)v.set("recharge");if(effect==81)v.set("rage");
 if(effect==117){v.set("rolloutCount",v.get("rolloutCount",1)+1);if(v.get("rolloutCount")>5){v.clear("rolloutCount");v.clear("forcedMove");v.clear("multiTurnPP");}}if(effect==119)v.set("furyCutter",std::min(5,v.get("furyCutter")+1));else v.clear("furyCutter");
 if(effect==105&&c.held.empty()&&!e.held.empty()&&Ability(e)!=60&&!Held(e).number("mail"))c.held=RemoveItem(e);if(effect==129){sides[s].spikes=0;v.clear("leechSeedSource");v.clear("wrapTurns");v.clear("trappedBy");}if(effect==171&&e.status=="paralysis"){e.status.clear();Audio("status_clear",1-s,{{"species",e.species},{"status","paralysis"}});}if(effect==188&&!e.held.empty()&&Ability(e)!=60)RemoveItem(e);if(effect==204)ChangeStage(s,4,-2,s,true);if(effect==182){ChangeStage(s,1,-1,s,true);ChangeStage(s,2,-1,s,true);}
 if(effect==125&&e.hp>0)SecondaryStatus(s,"burn",m);if(effect==202&&e.hp>0&&Secondary(s,m))Status(1-s,"toxic",s);
 if(e.hp>0){if(effect==2)SecondaryStatus(s,"poison",m);if(effect==4)SecondaryStatus(s,"burn",m);if(effect==5)SecondaryStatus(s,"freeze",m);if(effect==6)SecondaryStatus(s,"paralysis",m);if(effect==36&&Secondary(s,m)){static const std::string names[]={"burn","freeze","paralysis"};Status(1-s,names[rng.range(3)],s);}if(In(effect,{31,75,92,146,150})&&Secondary(s,m))Flinch(1-s);if(effect==158)Flinch(1-s);if(effect==76&&Secondary(s,m))Confuse(1-s,s);if(effect==77&&Secondary(s,m))Status(1-s,"poison",s);if(effect>=68&&effect<=74&&Secondary(s,m))ChangeStage(1-s,StatOrder(effect-68),-1,s);}
 if(effect==138&&Secondary(s,m))ChangeStage(s,2,1,s);if(effect==139&&Secondary(s,m))ChangeStage(s,1,1,s);if(effect==140&&Secondary(s,m))for(int stat=1;stat<=5;++stat)ChangeStage(s,stat,1,s);if(effect==152&&e.hp>0)SecondaryStatus(s,"paralysis",m);if(effect==200&&e.hp>0)SecondaryStatus(s,"burn",m);if(effect==209&&e.hp>0)SecondaryStatus(s,"poison",m);if(effect==197&&e.hp>0)SecretPower(s,m);
 if(effect==27)AdvanceRepeat(s,"rampageTurns",true);if(effect==159)AdvanceRepeat(s,"uproarTurns");if(HeldCode(c)==219&&c.hp>0)Heal(s,std::max(1,total/8),true);Contact(s,m);
}
void Battle::AdvanceRepeat(int s,const std::string& key,bool confuse){auto& v=Mon(s).vol;if(v.get(key)<=0)return;int n=v.get(key)-1;v.set(key,n);if(n<=0){v.clear(key);v.clear("forcedMove");v.clear("multiTurnPP");if(confuse)Confuse(s,s,true);}}
void Battle::Protect(int s,bool endure){auto& c=Mon(s);int chain=c.vol.get("protectChain"),den=1<<std::min(3,chain);if(chain&&rng.range(den)!=0){c.vol.set("protectChain",0);Fail();return;}c.vol.set("protectChain",chain+1);if(endure)c.vol.set("endure");else{protectedIds.insert(c.uid);Audio("protected",s,{{"species",c.species}});}}
void Battle::WeatherSet(const std::string& k){if(weather==k&&weatherTurns>0){Fail();return;}weather=k;weatherTurns=5;}
bool Battle::Trapped(int s){auto& c=Mon(s);auto& v=c.vol;auto& e=Mon(1-s);if(!v.str("trappedBy").empty()&&v.str("trappedBy")!=e.uid){v.clear("trappedBy");v.clear("wrapTurns");v.clear("wrappedBy");}if(!v.str("trappedBy").empty()||v.get("ingrain"))return true;int a=Ability(e);return a==23||(a==42&&Has(Types(c),8))||(a==71&&!Has(Types(c),2)&&Ability(c)!=26);}
void Battle::ForceSwitch(int target,int source,const Move& m){(void)m;auto& c=Mon(source);auto& e=Mon(target);if(Ability(e)==21||e.vol.get("ingrain")){Fail();return;}if(kind=="wild"){if(c.level<e.level){int roll=rng.range(256);if(((roll*(c.level+e.level))>>8)+1<=e.level/4){Fail();return;}}ended=true;winner=-1;Audio("escape",source);return;}std::vector<int> choicesOut;for(std::size_t i=0;i<rosters[target].size();++i)if(static_cast<int>(i)!=active[target]&&rosters[target][i].hp>0)choicesOut.push_back(static_cast<int>(i));if(choicesOut.empty()){Fail();return;}Switch(target,choicesOut[rng.range(static_cast<int>(choicesOut.size()))]);}
void Battle::Attract(int source,int target){auto& c=Mon(source);auto& e=Mon(target);if(Ability(e)==12){Fail(source);return;}auto gender=[&](const Creature& q){int ratio=SpeciesAt(q).genderRatio;if(ratio==255)return 0;if(ratio==254)return 2;if(ratio==0)return 1;return (q.personality&255)<static_cast<unsigned>(ratio)?2:1;};int a=gender(c),b=gender(e);if(!a||!b||a==b){Fail(source);return;}e.vol.set("attractSource",c.uid);ConsumeItem(target);}
void Battle::OHKO(int s,const Move& m){auto& c=Mon(s);auto& e=Mon(1-s);if(Protected(1-s,m)||SemiBlocked(s,m))return;double mult=TypeMultiplier(s,1-s,m.type,m);if(Ability(e)==25&&mult<=1)mult=0;if(!mult){Log("It had no effect.");Audio("no_effect",1-s);return;}if(Ability(e)==5||c.level<e.level){Fail();return;}bool locked=e.vol.str("lockOnSource")==c.uid&&e.vol.get("lockOnTurns")>0;int chance=m.accuracy+c.level-e.level;if(!locked&&rng.range(100)+1>=chance){Log("The attack missed!");Audio("miss",s);return;}Damage(s,1-s,e.hp,&m,m.category==0);}
void Battle::BeatUp(int s,const Move& m){auto& e=Mon(1-s);std::vector<const Creature*> team;for(auto& c:rosters[s])if(c.hp>0&&c.status.empty())team.push_back(&c);if(team.empty()){Fail();return;}if(!Accuracy(s,m)||Protected(1-s,m))return;double mult=TypeMultiplier(s,1-s,m.type,m);if(!mult){Audio("no_effect",1-s);return;}int def=std::max(1,SpeciesAt(e).base[2]);for(auto* c:team){int raw=NXTMath::BaseDamage(c->level,10,SpeciesAt(*c).base[1],def);Damage(s,1-s,std::max(1,static_cast<int>(raw*mult*rng.between(85,100)/100.)),&m,true,true,false,mult);if(e.hp<=0)break;}}
void Battle::SecretPower(int s,const Move& m){if(!Secondary(s,m))return;if(terrain=="grass")Status(1-s,"poison",s);else if(terrain=="long_grass")Status(1-s,"sleep",s);else if(terrain=="sand")ChangeStage(1-s,0,-1,s);else if(terrain=="underwater")ChangeStage(1-s,2,-1,s);else if(terrain=="water")ChangeStage(1-s,1,-1,s);else if(terrain=="pond")ChangeStage(1-s,3,-1,s);else if(terrain=="mountain")Confuse(1-s,s);else if(terrain=="cave")Flinch(1-s);else Status(1-s,"paralysis",s);}

void Battle::ConsumeItem(int s)
{
 auto& c=Mon(s);auto& v=c.vol;int item=HeldCode(c),hp=c.hp,max=MaxHP(c);if(!item||hp<=0)return;
 if(item==141&&(!c.status.empty()||v.get("confusionTurns"))){c.status.clear();c.sleep=0;v.clear("confusionTurns");RemoveItem(c,true);return;}
 bool cure=(item==133&&c.status=="paralysis")||(item==134&&c.status=="sleep")||(item==135&&(c.status=="poison"||c.status=="toxic"))||(item==136&&c.status=="burn")||(item==137&&c.status=="freeze");if(cure){c.status.clear();c.sleep=0;RemoveItem(c,true);return;}
 if(item==140&&v.get("confusionTurns")){v.clear("confusionTurns");RemoveItem(c,true);return;}if(item==185&&!v.str("attractSource").empty()){v.clear("attractSource");RemoveItem(c,true);return;}if(item==138){for(auto& q:Moves(c))if(q.pp==0){q.pp=std::min(PPMax(q),10);RemoveItem(c,true);return;}}
 int heal=0;if(hp*2<=max){if(item==44)heal=20;else if(item==139)heal=10;else if(item==142)heal=30;}if(heal){RemoveItem(c,true);Heal(s,heal,true);return;}
 if(hp*2<=max&&item>=143&&item<=147){RemoveItem(c,true);Heal(s,std::max(1,max/8),true);static const int disliked[]={0,3,2,4,1};if(c.nature/5!=c.nature%5&&c.nature%5==disliked[item-143])Confuse(s);return;}
 if(hp*4<=max){int boost=item==168?1:item==169?2:item==170?3:item==171?4:item==172?5:0;if(boost&&v.stages[boost]<6){RemoveItem(c,true);ChangeStage(s,boost,1,s);return;}if(item==173&&!v.get("focusEnergy")){RemoveItem(c,true);v.set("focusEnergy");return;}if(item==174){std::vector<int> pool;for(int i=1;i<=5;++i)if(v.stages[i]<6)pool.push_back(i);if(!pool.empty()){RemoveItem(c,true);ChangeStage(s,pool[rng.range(static_cast<int>(pool.size()))],2,s);}}}
}
void Battle::Contact(int s,const Move& m){if(!(m.flags&1))return;auto& c=Mon(s);auto& e=Mon(1-s);if(c.hp<=0||e.hp<=0)return;int a=Ability(e);if(a==24)LoseHP(s,std::max(1,MaxHP(c)/16),"rough_skin");else if(In(a,{9,38,49,27,56})&&rng.real()<.3){if(a==9)Status(s,"paralysis",1-s);else if(a==38)Status(s,"poison",1-s);else if(a==49)Status(s,"burn",1-s);else if(a==27){static const std::string st[]={"sleep","poison","paralysis"};Status(s,st[rng.range(3)],1-s);}else Attract(1-s,s);}if(HeldCode(c)==187&&(m.flags&32)&&rng.real()<.1)Flinch(1-s);}
void Battle::EndTurn()
{
 for(auto i=future.begin();i!=future.end();){--i->turns;if(i->turns<=0){const auto& m=MoveAt(i->move);Damage(i->source,i->target,i->amount,&m,false);i=future.erase(i);}else ++i;}for(auto i=wishes.begin();i!=wishes.end();){--i->turns;if(i->turns<=0){Heal(i->target,i->amount,true);i=wishes.erase(i);}else ++i;}
 bool uproar=Mon(0).vol.get("uproarTurns")>0||Mon(1).vol.get("uproarTurns")>0;if(uproar)for(int s=0;s<2;++s){auto& c=Mon(s);if(c.hp>0&&c.status=="sleep"&&Ability(c)!=43){c.status.clear();c.sleep=0;Audio("status_clear",s,{{"species",c.species},{"status","sleep"}});}}
 for(int s=0;s<2;++s)
 {
  auto& c=Mon(s);auto& v=c.vol;if(c.hp<=0)continue;if(c.status=="poison"||c.status=="burn")LoseHP(s,std::max(1,MaxHP(c)/8),c.status);else if(c.status=="toxic"){int n=std::max(1,v.get("toxicCounter",1));LoseHP(s,std::max(1,MaxHP(c)*n/16),"toxic");v.set("toxicCounter",std::min(15,n+1));}
  if(c.hp>0&&!v.str("leechSeedSource").empty()){int amount=std::min(c.hp,std::max(1,MaxHP(c)/8));LoseHP(s,amount,"leech_seed");if(Mon(1-s).hp>0){if(Ability(c)==64)LoseHP(1-s,amount,"liquid_ooze");else Heal(1-s,amount,true);}}
  if(c.hp>0&&!v.str("curseSource").empty())LoseHP(s,std::max(1,MaxHP(c)/4),"curse");if(v.get("nightmare")&&c.status!="sleep")v.clear("nightmare");if(c.hp>0&&v.get("nightmare")&&c.status=="sleep")LoseHP(s,std::max(1,MaxHP(c)/4),"nightmare");
  if(c.hp>0&&v.get("wrapTurns")>0){LoseHP(s,std::max(1,MaxHP(c)/16),"binding");v.set("wrapTurns",v.get("wrapTurns")-1);if(v.get("wrapTurns")<=0){v.clear("wrapTurns");v.clear("trappedBy");v.clear("wrappedBy");}}
  if(c.hp>0&&v.get("ingrain"))Heal(s,std::max(1,MaxHP(c)/16),true);if(c.hp>0&&HeldCode(c)==200)Heal(s,std::max(1,MaxHP(c)/16),true);if(c.hp>0&&Ability(c)==3)ChangeStage(s,3,1,s);if(c.hp>0&&Ability(c)==61&&!c.status.empty()&&rng.range(3)==0){c.status.clear();c.sleep=0;}
  if(v.get("yawn")){v.set("yawn",v.get("yawn")-1);if(v.get("yawn")<=0){v.clear("yawn");Status(s,"sleep",1-s);}}if(v.get("perish")){v.set("perish",v.get("perish")-1);if(v.get("perish")<=0)c.hp=0;}
  for(auto key:{"disableTurns","encoreTurns","tauntTurns","lockOnTurns","chargeElectric"})if(v.get(key)>0){v.set(key,v.get(key)-1);if(v.get(key)<=0){v.clear(key);if(std::string(key)=="disableTurns")v.clear("disabledMove");else if(std::string(key)=="encoreTurns")v.clear("encoreMove");else if(std::string(key)=="lockOnTurns")v.clear("lockOnSource");}}
  v.clear("endure");v.clear("magicCoat");v.clear("snatch");ConsumeItem(s);
 }
 for(auto& side:sides){if(side.reflect>0)--side.reflect;if(side.lightScreen>0)--side.lightScreen;if(side.safeguard>0)--side.safeguard;if(side.mist>0)--side.mist;if(side.guardSpec>0)--side.guardSpec;}
 auto w=Weather();for(int s=0;s<2;++s){auto& c=Mon(s);if(c.hp<=0)continue;auto types=Types(c);if(w=="sand"&&!Has(types,4)&&!Has(types,5)&&!Has(types,8)&&!In(Ability(c),{8,45}))LoseHP(s,std::max(1,MaxHP(c)/16),"sandstorm");else if(w=="hail"&&!Has(types,15))LoseHP(s,std::max(1,MaxHP(c)/16),"hail");if(w=="rain"&&Ability(c)==44)Heal(s,std::max(1,MaxHP(c)/16),true);}if(weatherTurns>0&&--weatherTurns==0)weather.clear();
}
void Battle::CollectExperience(){if(kind=="duel")return;auto& e=Mon(1);if(e.hp<=0&&experienceAwarded.insert(e.uid).second){ExperienceEvent event;event.species=e.species;event.level=e.level;auto it=participants.find(e.uid);if(it!=participants.end())event.participants.assign(it->second.begin(),it->second.end());experience.push_back(event);}}
void Battle::ResolveFaints()
{
 for(int s=0;s<2;++s){auto& c=Mon(s);if(c.hp>0)continue;auto rec=damageRecords.find(c.uid);if(rec!=damageRecords.end()){auto& attacker=Mon(rec->second.source);if(c.vol.get("destinyBond")&&attacker.hp>0)attacker.hp=0;if(c.vol.get("grudge"))for(auto& q:Moves(attacker))if(q.id==rec->second.move){q.pp=0;break;}}}
 for(int s=0;s<2;++s){auto& c=Mon(s);if(c.hp>0)continue;Log(SpeciesAt(c).name+" fainted!");Audio("faint",s,{{"species",c.species}});int next=-1;for(std::size_t i=0;i<rosters[s].size();++i)if(rosters[s][i].hp>0){next=static_cast<int>(i);break;}if(next<0){ended=true;winner=1-s;}else Switch(s,next);}
}
bool Battle::TryRun(int s){++runAttempts;auto& c=Mon(s);bool success=Held(c).number("alwaysRun")||Ability(c)==50||Stat(s,3)>Stat(1-s,3);if(!success){int odds=std::min(255,Stat(s,3)*128/std::max(1,Stat(1-s,3))+30*runAttempts);success=rng.range(256)<odds;}if(success){ended=true;winner=-1;Log("Got away safely!");Audio("escape",s);}else Log("Couldn't escape!");return success;}
double Battle::CaptureMultiplier(int s,const std::string& key)const
{
 const auto& r=ItemRule(key);auto name=r.str("ballRule",key);const auto& e=Mon(1-s);if(name=="timerball")return std::min(4.,(10+std::max(0,turn-1))/10.);if(name=="netball")return Has(Types(e),6)||Has(Types(e),11)?3.:1.;if(name=="diveball")return terrain=="underwater"?3.5:1.;if(name=="nestball")return std::max(1.,(40-e.level)/10.);if(name=="repeatball"){if(caughtSpecies[s].count(e.species))return 3.;int dex=SpeciesAt(e).nationalDex;if(dex>=0)for(const auto& caughtKey:caughtSpecies[s]){auto p=db->species.find(caughtKey);if(p!=db->species.end()&&p->second.nationalDex==dex)return 3.;}return 1.;}if(name=="fastball")return SpeciesAt(e).base[3]>=100?4.:1.;return r.number("capture",1.);
}
void Battle::Capture(int s,const std::string& key)
{
 auto& e=Mon(1-s);--items[s][key];Audio("capture_throw",s,{{"item",key},{"species",e.species}});int hp=MaxHP(e),rate=safari?safariCatch*1275/100:SpeciesAt(e).catchRate;int tenths=static_cast<int>(std::round(CaptureMultiplier(s,key)*10));int odds=((rate*tenths/10)*(3*hp-2*e.hp))/std::max(1,3*hp);if(e.status=="sleep"||e.status=="freeze")odds*=2;else if(!e.status.empty())odds=odds*15/10;int shakes=0;if(ItemRule(key).str("ballRule")=="masterball"||odds>254)shakes=4;else if(odds>0){int inner=static_cast<int>(std::sqrt(16711680/odds)),outer=static_cast<int>(std::sqrt(inner)),threshold=1048560/std::max(1,outer);while(shakes<4&&rng.range(65536)<threshold)++shakes;}if(shakes==4){caught=e;caught->captureBall=key;caught->friendship=SpeciesAt(e).friendship;ended=true;winner=s;Log("Gotcha! "+SpeciesAt(e).name+" was caught!");Audio("capture_success",s,{{"species",e.species}});}else{Log("Broke free after "+std::to_string(shakes)+" shakes!");Audio("capture_fail",s,{{"species",e.species}},{{"shakes",shakes}});}
}
void Battle::ResolveSafari()
{
 logs.clear();experience.clear();ResetAudio();const auto a=*choices[0];if(a.kind=="run"||a.kind=="forfeit"){ended=true;winner=-1;Audio("escape",0);}else if(a.kind=="capture")Capture(0,a.item);else if(a.kind=="bait"){safariBait=std::min(6,safariBait+rng.range(5)+2);safariRock=0;safariCatch=std::max(3,safariCatch/2);}else if(a.kind=="rock"){safariRock=std::min(6,safariRock+rng.range(5)+2);safariBait=0;safariCatch=std::min(20,safariCatch*2);}if(!ended){if(choices[1]->kind=="safari_flee"){ended=true;winner=-1;Audio("escape",1);}else if(items[0]["fr_safariball"]<=0){ended=true;winner=-1;}else if(safariRock){--safariRock;if(!safariRock)safariCatch=SpeciesAt(Mon(1)).catchRate*100/1275;}else if(safariBait)--safariBait;}if(ended)Audio("battle_end");choices={};++turn;
}

bool Battle::ApplyItem(int s,const std::string& key,int index,int slot,std::string& error,bool preview)
{
 error.clear();auto reject=[&](const char* message){error=message;return false;};auto owned=items[s].find(key);if(owned==items[s].end()||owned->second<=0||!db->items.count(key))return reject("You do not own that item.");const auto& rule=ItemRule(key);auto effect=rule.str("effect");if(!rule.number("battle")||effect=="capture"||effect=="tera")return reject("This item cannot be used with that battle action.");if(index<0)index=active[s];if(index>=static_cast<int>(rosters[s].size()))return reject("Invalid party target.");auto& target=rosters[s][index];
 auto friendship=[&](Creature& c,int amount){if(amount>0&&HeldCode(c)==184)amount=amount*3/2;if(amount>0&&(c.captureBall=="luxuryball"||ItemRule(c.captureBall).str("ballRule")=="luxuryball"))++amount;c.friendship=Clamp(c.friendship+amount,0,255);};
 if(effect=="escape"){if(kind!="wild")return reject("You cannot escape a trainer battle.");if(!preview){ended=true;winner=-1;Audio("escape",s);}}
 else if(effect=="xstat"||effect=="direhit"||effect=="guardspec")
 {
  if(index!=active[s])return reject("Select the active Pokemon.");int stat=static_cast<int>(rule.number("stat"));if(effect=="xstat"&&(stat<0||stat>6||target.vol.stages[stat]>=6))return reject("That stat is already at maximum.");if(effect=="direhit"&&target.vol.get("focusEnergy"))return reject("Critical focus is already active.");if(effect=="guardspec"&&sides[s].mist>0)return reject("Guard Spec is already active.");if(!preview){if(effect=="xstat")ChangeStage(s,stat,1,s);else if(effect=="direhit")target.vol.set("focusEnergy");else sides[s].mist=5;friendship(target,target.friendship<200?1:0);}
 }
 else if(effect=="pokeflute")
 {
  bool found=false;for(auto& roster:rosters)for(auto& c:roster)if(c.hp>0&&c.status=="sleep"&&Ability(c)!=43){found=true;if(!preview){c.status.clear();c.sleep=0;c.vol.clear("nightmare");}}if(!found)return reject("No Pokemon can be awakened.");
 }
 else
 {
  Creature out=target;bool changed=false;int maximum=MaxHP(out);
  if(effect=="medicine")
  {
   if(out.hp<=0)return reject("Use a revival item first.");int heal=static_cast<int>(rule.number("heal"));if(heal){int old=out.hp;out.hp=std::min(maximum,out.hp+heal);changed|=old!=out.hp;}auto it=rule.lists.find("cure");std::vector<std::string> cures=it==rule.lists.end()?std::vector<std::string>():it->second;
   if(!out.status.empty()&&(Has(cures,std::string("all"))||Has(cures,out.status))){out.status.clear();out.sleep=0;out.vol.clear("toxicCounter");out.vol.clear("nightmare");changed=true;}
   if(Has(cures,std::string("all"))||Has(cures,std::string("confusion"))){changed|=out.vol.get("confusionTurns")>0;out.vol.clear("confusionTurns");}if(Has(cures,std::string("infatuation"))){changed|=!out.vol.str("attractSource").empty();out.vol.clear("attractSource");}
  }
  else if(effect=="revive"){if(out.hp!=0)return reject("Select a fainted Pokemon.");out.hp=std::max(1,static_cast<int>(maximum*rule.number("fraction",.5)));out.status.clear();out.sleep=0;changed=true;}
  else if(effect=="pp")
  {
   if(out.vol.get("transformed"))return reject("Switch out of Transform before restoring original PP.");bool all=rule.number("allMoves")!=0;if(!all&&(slot<0||slot>=static_cast<int>(out.moves.size())))return reject("Select a move slot.");for(std::size_t i=0;i<out.moves.size();++i)if(all||static_cast<int>(i)==slot){auto& q=out.moves[i];int old=q.pp;q.pp=std::min(PPMax(q),q.pp+static_cast<int>(rule.number("pp")));changed|=q.pp!=old;}
  }
  else return reject("This item is not available in battle.");
  if(!changed)return reject("That item would have no effect.");auto bitter=rule.ratios.find("bitter");if(bitter!=rule.ratios.end())friendship(out,out.friendship>=200?bitter->second[1]:bitter->second[0]);if(!preview)target=out;
 }
 if(!preview){if(!rule.number("reusable"))--items[s][key];Log("Used "+db->items.at(key).name+".");Audio("recover",s,{{"species",effect=="pokeflute"?Mon(s).species:target.species},{"item",key}});}return true;
}
bool Battle::SupportsEffect(int effect)
{
 // This list is the published 198-effect corpus. Each value routes to an explicit
 // support branch or an explicit damaging family above; doubles-only effects fail
 // as they do in the supplied singles baseline.
 static const std::set<int> implemented={0,1,2,3,4,5,6,7,8,9,10,11,13,16,17,18,19,20,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,49,50,51,52,53,54,57,58,59,60,62,65,66,67,68,69,70,71,72,73,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,97,98,99,100,101,102,103,104,105,106,107,108,109,111,112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,130,132,133,134,135,136,137,138,139,140,142,143,144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,160,161,162,164,165,166,167,168,169,170,171,172,173,174,175,176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,208,209,210,211,212,213};
 return implemented.count(effect)>0;
}
}
