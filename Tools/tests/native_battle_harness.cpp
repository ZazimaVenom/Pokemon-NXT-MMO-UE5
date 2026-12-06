// This harness compiles the shipped native battle implementation, without Unreal.
#include "NXTNativeBattle.h"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <stdexcept>
using namespace NXTNative;
struct TestCase {
 std::string id,kind="duel",terrain="plain";
 std::array<std::vector<Creature>,2> teams;
 std::array<std::map<std::string,int>,2> items;
 std::array<std::set<std::string>,2> caughtSpecies;
 std::vector<std::array<Action,2>> actions;
 std::array<std::map<std::string,int>,2> initialNumbers;
 std::array<std::array<int,7>,2> initialStages{};
 int bounded=1; double scalar=.75; bool roomy=false;
};
std::string Quote(const std::string& s){std::ostringstream o;o<<'"';for(unsigned char c:s){switch(c){case '"':o<<"\\\"";break;case '\\':o<<"\\\\";break;case '\n':o<<"\\n";break;case '\r':o<<"\\r";break;case '\t':o<<"\\t";break;default:if(c<32)o<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<int(c)<<std::dec;else o<<char(c);}}o<<'"';return o.str();}
template<class T> void Ints(std::ostream& o,const T& a){o<<'[';bool first=true;for(const auto& n:a){if(!first)o<<',';first=false;o<<n;}o<<']';}
void Slots(std::ostream& o,const std::vector<Slot>& slots){o<<'[';bool first=true;for(const auto& x:slots){if(!first)o<<',';first=false;o<<'['<<x.id<<','<<x.pp<<','<<x.ups<<']';}o<<']';}
void Items(std::ostream& o,const std::map<std::string,int>& items){o<<'{';bool first=true;for(const auto& item:items){if(!first)o<<',';first=false;o<<Quote(item.first)<<':'<<item.second;}o<<'}';}
void Snapshot(std::ostream& o,Battle& b){
 o<<"{\"turn\":"<<b.turn<<",\"ended\":"<<(b.ended?"true":"false")<<",\"winner\":"<<b.winner<<",\"active\":";Ints(o,b.active);
 o<<",\"weather\":"<<Quote(b.weather)<<",\"weatherTurns\":"<<b.weatherTurns<<",\"sides\":[";
 for(int side=0;side<2;++side){if(side)o<<',';const auto& s=b.sides[side];o<<'['<<s.reflect<<','<<s.lightScreen<<','<<s.safeguard<<','<<s.mist<<','<<s.spikes<<']';}
 o<<"],\"rosters\":[";
 for(int side=0;side<2;++side){if(side)o<<',';o<<'[';bool first=true;for(const auto& c:b.rosters[side]){if(!first)o<<',';first=false;o<<"{\"uid\":"<<Quote(c.uid)<<",\"species\":"<<Quote(c.species)<<",\"hp\":"<<c.hp<<",\"status\":"<<Quote(c.status)<<",\"sleep\":"<<c.sleep<<",\"held\":"<<Quote(c.held)<<",\"moves\":";Slots(o,c.moves);o<<",\"effectiveMoves\":";Slots(o,b.Moves(c));o<<",\"stages\":";Ints(o,c.vol.stages);o<<",\"types\":";Ints(o,b.Types(c));o<<",\"ability\":"<<b.Ability(c)<<'}';}o<<']';}
 o<<"],\"usable\":[";Ints(o,b.Usable(0));o<<',';Ints(o,b.Usable(1));o<<"],\"future\":[";
 bool first=true;for(auto& d:b.future){if(!first)o<<',';first=false;o<<'['<<d.turns<<','<<d.target<<','<<d.source<<','<<d.amount<<','<<d.move<<']';}o<<"],\"wishes\":[";first=true;for(auto& d:b.wishes){if(!first)o<<',';first=false;o<<'['<<d.turns<<','<<d.target<<','<<d.amount<<']';}o<<"],\"items\":[";Items(o,b.items[0]);o<<',';Items(o,b.items[1]);o<<"],\"caught\":";
 if(b.caught){const auto& c=*b.caught;o<<"{\"species\":"<<Quote(c.species)<<",\"hp\":"<<c.hp<<",\"status\":"<<Quote(c.status)<<",\"friendship\":"<<c.friendship<<",\"captureBall\":"<<Quote(c.captureBall)<<'}';}else o<<"null";
 o<<",\"multipliers\":{";first=true;for(const auto& item:b.items[0])if(b.db->items.at(item.first).rule.str("effect")=="capture"){if(!first)o<<',';first=false;o<<Quote(item.first)<<':'<<std::setprecision(17)<<b.CaptureMultiplier(0,item.first);}o<<"},\"audioRevision\":"<<b.audioRevision<<",\"audio\":[";first=true;for(const auto& e:b.audioEvents){if(!first)o<<',';first=false;o<<"{\"sequence\":"<<e.sequence<<",\"side\":"<<e.side<<",\"cue\":"<<Quote(e.cue)<<",\"text\":{";bool field=true;for(const auto& p:e.text){if(!field)o<<',';field=false;o<<Quote(p.first)<<':'<<Quote(p.second);}o<<"},\"numbers\":{";field=true;for(const auto& p:e.numbers){if(!field)o<<',';field=false;o<<Quote(p.first)<<':'<<std::setprecision(17)<<p.second;}o<<"}}";}o<<"]}";
}
#include "native_battle_cases.inc"
int main(){
 const Database base=BuildDatabase();const auto cases=BuildCases();
 for(const auto& t:cases){try{Database data=base;if(t.roomy)for(auto& p:data.species)p.second.base[0]=255;Battle b;b.rng.bounded=[&](int n){return t.bounded%n;};b.rng.scalar=[&](){return t.scalar;};b.Start(data,t.teams,t.kind,t.terrain,1);b.items=t.items;for(int side=0;side<2;++side)b.caughtSpecies[side].insert(t.caughtSpecies[side].begin(),t.caughtSpecies[side].end());
 for(int side=0;side<2;++side){for(auto& p:t.initialNumbers[side])b.Mon(side).vol.set(p.first,p.second);}
 std::ostringstream states;states<<'[';Snapshot(states,b);std::vector<std::string> errors;
 for(std::size_t turn=0;turn<t.actions.size()&&!b.ended;++turn){std::string error;bool good=true;for(int side=0;side<2;++side){if(!b.Choose(side,t.actions[turn][side],error)){errors.push_back("choose:"+std::to_string(turn)+":"+std::to_string(side));good=false;break;}}if(!good)break;if(!b.Resolve(error)){errors.push_back("resolve:"+std::to_string(turn));break;}states<<',';Snapshot(states,b);}
 states<<']';std::cout<<"{\"id\":"<<Quote(t.id)<<",\"states\":"<<states.str()<<",\"errors\":[";for(std::size_t i=0;i<errors.size();++i){if(i)std::cout<<',';std::cout<<Quote(errors[i]);}std::cout<<"]}"<<std::endl;
 }catch(const std::exception& e){std::cout<<"{\"id\":"<<Quote(t.id)<<",\"exception\":"<<Quote(e.what())<<'}'<<std::endl;}}
}
