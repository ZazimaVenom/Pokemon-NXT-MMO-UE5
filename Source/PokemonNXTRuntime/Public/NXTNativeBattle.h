#pragma once
// Portable native translation of the supplied NXT combat rules. No Unreal dependencies.
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include <random>
namespace NXTNative
{
struct Move { int id=0,effect=0,power=0,type=0,accuracy=100,pp=1,chance=0,target=0,priority=0,flags=0,category=0,sourceId=0; std::string name,source; };
struct Species { std::string name; std::array<int,6> base{{1,1,1,1,1,1}}; std::vector<int> types{0}; std::array<int,2> abilities{{0,0}}; int catchRate=45,baseExperience=50,growth=0,genderRatio=255,friendship=70,weight=1000,safariFleeRate=0,nationalDex=-1; };
struct Rule
{
 std::map<std::string,double> numbers;
 std::map<std::string,std::string> text;
 std::map<std::string,std::array<int,2>> ratios;
 std::map<std::string,std::vector<std::string>> lists;
 double number(const std::string& k,double d=0) const {auto i=numbers.find(k);return i==numbers.end()?d:i->second;}
 std::string str(const std::string& k,const std::string& d="") const {auto i=text.find(k);return i==text.end()?d:i->second;}
 std::array<int,2> ratio(const std::string& k) const {auto i=ratios.find(k);return i==ratios.end()?std::array<int,2>{{1,1}}:i->second;}
};
struct Item { std::string key,name; int legacy=0; Rule rule,held; };
struct Slot { int id=0,pp=0,ups=0; };
struct Volatile
{
 std::map<std::string,int> numbers;
 std::map<std::string,std::string> strings;
 std::array<int,7> stages{};
 std::vector<int> types;
 std::vector<Slot> moves;
 std::array<int,6> stats{};
 bool overrideMoves=false,overrideStats=false;
 std::string species,lastItem;
 int get(const std::string& k,int d=0) const {auto i=numbers.find(k);return i==numbers.end()?d:i->second;}
 std::string str(const std::string& k) const {auto i=strings.find(k);return i==strings.end()?"":i->second;}
 int pop(const std::string& k) {int r=get(k);numbers.erase(k);return r;}
 void clear(const std::string& k) {numbers.erase(k);strings.erase(k);}
 void set(const std::string& k,int v=1){numbers[k]=v;}
 void set(const std::string& k,const std::string& v){strings[k]=v;}
};
struct Creature
{
 std::string uid,species,variety="normal",status,held,captureBall;
 int level=5,hp=20,sleep=0,friendship=70,nature=0,abilitySlot=-1;
 std::uint32_t personality=0;
 std::array<int,6> iv{},ev{};
 std::vector<Slot> moves;
 Volatile vol;
};
struct Database {std::map<int,Move> moves;std::map<std::string,Species> species;std::map<std::string,Item> items;};
struct Random
{
 std::mt19937 engine{1};
 // Tests may inject the same bounded draws/scalars into the original Python engine.
 std::function<int(int)> bounded;
 std::function<double()> scalar;
 int range(int n){return n<=1?0:bounded?((bounded(n)%n+n)%n):static_cast<int>(std::uniform_int_distribution<unsigned>(0,static_cast<unsigned>(n-1))(engine));}
 int between(int a,int b){return a+range(b-a+1);}
 double real(){return scalar?scalar():std::generate_canonical<double,53>(engine);}
};
struct Action {std::string kind="attack",item,uid;int slot=-1,index=-1;bool tera=false;};
struct Side {int reflect=0,lightScreen=0,safeguard=0,mist=0,spikes=0,guardSpec=0;};
struct DamageRecord {int damage=0,source=0,move=0;bool physical=false;};
struct Delayed {int turns=0,target=0,source=0,amount=0,move=0;};
struct AudioEvent {int sequence=0,side=-1;std::string cue;std::map<std::string,std::string> text;std::map<std::string,double> numbers;};
struct ExperienceEvent {std::string species;int level=0;std::vector<std::string> participants;};
class Battle
{
public:
 const Database* db=nullptr;
 std::array<std::vector<Creature>,2> rosters;
 std::array<std::map<std::string,int>,2> items;
 std::array<std::set<std::string>,2> caughtSpecies;
 std::array<int,2> active{{0,0}},lastMove{{0,0}},lastSuccessfulMove{{0,0}};
 std::array<std::string,2> lastMoveTarget;
 std::array<Side,2> sides;
 std::array<std::optional<Action>,2> choices;
 std::vector<std::string> logs;
 int audioRevision=0;
 std::vector<AudioEvent> audioEvents;
 std::vector<ExperienceEvent> experience;
 std::map<std::string,std::set<std::string>> participants;
 std::set<std::string> experienceAwarded,protectedIds,damaged,acted;
 std::map<std::string,DamageRecord> damageRecords;
 std::vector<Delayed> future,wishes;
 std::string kind="wild",terrain="plain",weather,battleId,audioSource="kanto";
 int weatherTurns=0,turn=1,winner=-1,payday=0,runAttempts=0,safariCatch=0,safariEscape=2,safariBait=0,safariRock=0;
 bool ended=false,safari=false;
 std::optional<Creature> caught;
 std::array<bool,2> teraUsed{{false,false}};
 std::map<std::string,int> tera;
 std::map<std::string,std::vector<int>> teraOriginal;
 std::array<int,2> prizeMultipliers{{1,1}};
 Random rng;
 void Audio(const std::string& cue,int side=-1,std::map<std::string,std::string> text={},std::map<std::string,double> numbers={});
 void ResetAudio();
 void Start(const Database& data,const std::array<std::vector<Creature>,2>& teams,const std::string& battleKind="wild",const std::string& terrainName="plain",std::uint32_t seed=1);
 bool Choose(int side,const Action& action,std::string& error);
 bool Resolve(std::string& error);
 Creature& Mon(int side){return rosters.at(side).at(active.at(side));}
 const Creature& Mon(int side) const{return rosters.at(side).at(active.at(side));}
 std::vector<int> Usable(int side) const;
 std::vector<Slot>& Moves(Creature& c){return c.vol.overrideMoves?c.vol.moves:c.moves;}
 const std::vector<Slot>& Moves(const Creature& c) const{return c.vol.overrideMoves?c.vol.moves:c.moves;}
 int MaxHP(const Creature& c) const;
 std::array<int,6> Stats(const Creature& c) const;
 int Ability(const Creature& c) const;
 std::vector<int> Types(const Creature& c) const;
 std::string Weather() const;
 int Stat(int side,int index,bool criticalAttacker=false,bool criticalDefender=false) const;
 bool Trapped(int side);
 bool ApplyItem(int side,const std::string& item,int partyIndex,int moveIndex,std::string& error,bool preview=false);
 double CaptureMultiplier(int side,const std::string& item) const;
 static bool SupportsEffect(int effect);
private:
 const Move& MoveAt(int id) const;
 const Species& SpeciesAt(const Creature& c) const;
 const Rule& Held(const Creature& c) const;
 const Rule& ItemRule(const std::string& key) const;
 int HeldCode(const Creature& c) const;
 int PPMax(const Slot& slot) const;
 void Log(const std::string& s);
 int audioActor=-1;
 bool Fail(int side=-2);
 void RecordParticipants();
 void Entry(int side,bool initial=false,const std::optional<Volatile>& baton=std::nullopt);
 void EntryAbility(int side);
 void Switch(int side,int index,const std::optional<Volatile>& baton=std::nullopt);
 void ForceSwitch(int target,int source,const Move& move);
 bool PreMove(int side,const Move& move);
 void Attack(int side,const Action& action);
 void Execute(int side,int id,const Action& action,int depth=0);
 void Called(int side,int id,int depth);
 void Damaging(int side,int id,const Move& move,int depth);
 std::optional<std::pair<int,int>> PowerType(int side,const Move& move);
 struct DamageResult {int amount=0;bool critical=false,physical=false;double multiplier=1.;};
 DamageResult Calculate(int side,const Move& move,int power,int type);
 double TypeMultiplier(int attacker,int target,int type,const Move& move);
 bool Critical(int side,const Move& move);
 bool Accuracy(int side,const Move& move);
 bool SemiBlocked(int side,const Move& move);
 bool Protected(int side,const Move& move);
 int Damage(int source,int target,int amount,const Move* move=nullptr,bool physical=false,bool direct=true,bool critical=false,double effectiveness=1.,const std::string& reason="effect");
 int LoseHP(int side,int amount,const std::string& reason);
 bool Heal(int side,int amount,bool quiet=false);
 void Fixed(int source,int target,int amount,const Move& move);
 bool Status(int side,const std::string& status,int source=-1,bool ignoreSafeguard=false,bool rest=false);
 bool Confuse(int side,int source=-1,bool ignoreSafeguard=false);
 bool Flinch(int side);
 bool ChangeStage(int side,int index,int delta,int source=-1,bool selfInflicted=false);
 bool Secondary(int side,const Move& move);
 void SecondaryStatus(int side,const std::string& status,const Move& move);
 void ConsumeItem(int side);
 std::string RemoveItem(Creature& c,bool recyclable=false);
 void Contact(int side,const Move& move);
 void Attract(int source,int target);
 void Protect(int side,bool endure);
 void WeatherSet(const std::string& kind);
 void OHKO(int side,const Move& move);
 void EndTurn();
 void ResolveFaints();
 void CollectExperience();
 void AdvanceRepeat(int side,const std::string& key,bool confuse=false);
 void SecretPower(int side,const Move& move);
 void BeatUp(int side,const Move& move);
 bool TryRun(int side);
 void Capture(int side,const std::string& item);
 void ResolveSafari();
};
}
