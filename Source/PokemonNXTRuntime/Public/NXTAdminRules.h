#pragma once
// Registry and parser shared by the production native console and portable tests.
#include <string>
#include <vector>
#include <cstdint>
#include <limits>
namespace NXTAdminRules
{
struct Command { const char* Name; const char* Usage; const char* Summary; const char* Category; const char* Aliases; bool Developer; bool Confirm; };
inline const Command Commands[] = {
 {"help","[command|category]","Filtered command help and exact syntax.","Console","commands",false,false},
 {"confirm","<token>","Execute one unexpired, unchanged destructive preview.","Console","",false,false},
 {"cancel","[token]","Discard a pending destructive preview, or all previews.","Console","",false,false},
 {"serverinfo","","Version, pack, uptime, sessions, battles, trades and tick timing.","Information","status",false,false},
 {"who","[page]","Online account IDs, names and maps; 50 per page.","Information","players",false,false},
 {"online","","Current online player count.","Information","",false,false},
 {"version","","Gameplay version, content pack and console protocol.","Information","",false,false},
 {"uptime","","Elapsed time for this world process.","Information","",false,false},
 {"time","","Actual server-local clock and current Crystal encounter period.","Information","",false,false},
 {"playerinfo","<player>","Account/character summary without credentials.","Players","profile|stats",false,false},
 {"where","<player>","Authoritative saved/current location.","Players","location",false,false},
 {"team","<player>","Party slots, stable Pok\u00e9mon IDs, varieties, levels and HP.","Players","pokemon",false,false},
 {"collection","<player> [page]","Owned Pok\u00e9mon IDs, including PC storage; 50 per page.","Players","",false,false},
 {"pokemoninfo","<player> <uid|party:N>","Detailed owned Pok\u00e9mon, growth and moves.","Players","",false,false},
 {"bag","<player>","Current inventory with stable item IDs.","Players","",false,false},
 {"money","<player>","Current currency balance.","Players","balance",false,false},
 {"species","[query] [page]","Find exact species keys and available varieties.","Catalog","",false,false},
 {"items","[query] [page]","Find item keys and names.","Catalog","",false,false},
 {"moves","[query] [page]","Find move IDs and names.","Catalog","",false,false},
 {"maps","[query] [page]","Find playable map IDs, region and safe spawn.","Catalog","",false,false},
 {"iteminfo","<item>","Inspect an existing item definition.","Catalog","",false,false},
 {"givepokemon","<player> <species> [level=5] [variety=normal]","Grant a new unique Pok\u00e9mon; overflow remains in PC storage.","Pokemon","gp",false,false},
 {"removepokemon","<player> <uid|party:N>","Remove one owned Pok\u00e9mon, preserving a viable party.","Pokemon","rp",false,true},
 {"heal","<player>","Restore party HP, status and PP.","Pokemon","",false,false},
 {"healall","","Atomically heal all online idle parties; busy players are listed/skipped.","Pokemon","",false,true},
 {"evolve","<player> <uid|party:N> [target]","Apply an eligible authored evolution, consuming its item when required.","Pokemon","",false,false},
 {"setlevel","<player> <uid|party:N> <1..100>","Set exact level/threshold XP; preserve identity and chosen moves.","Pokemon","",false,true},
 {"setexp","<player> <uid|party:N> <total>","Set bounded species-curve total XP and corresponding level.","Pokemon","",false,true},
 {"learn","<player> <uid|party:N> <move> <slot:1..4>","Teach an earned native move into an explicit slot.","Pokemon","",false,false},
 {"forget","<player> <uid|party:N> <slot:1..4>","Forget one chosen move; empty moves use existing Struggle.","Pokemon","",false,true},
 {"setnature","<player> <uid|party:N> <nature>","Set a supported nature by name or 0..24 ID.","Pokemon","",false,true},
 {"setivs","<player> <uid|party:N> <HP ATK DEF SPA SPD SPE>","Set six IVs (0..31); recalculate stats without healing damage.","Pokemon","",false,true},
 {"setvariety","<player> <uid|party:N> <variety>","Set Normal/Ancient/Metallic/Shiny/Mystic/Shadow with verified art.","Pokemon","",false,true},
 {"setshiny","<player> <uid|party:N> <true|false>","Compatibility form: true=Shiny, false=Normal.","Pokemon","",false,true},
 {"giveitem","<player> <item> <1..999>","Add to an existing supported inventory stack.","Inventory","gi",false,false},
 {"removeitem","<player> <item> <1..999>","Remove an exact quantity, never silently clamp.","Inventory","",false,true},
 {"setitem","<player> <item> <0..999>","Set an exact supported item stack.","Inventory","",false,true},
 {"clearinventory","<player>","Clear bag items only; not Pok\u00e9mon, badges or money.","Inventory","",false,true},
 {"givemoney","<player> <amount>","Add currency within the existing 999,999,999 cap.","Economy","",false,false},
 {"removemoney","<player> <amount>","Remove currency only when the balance covers it.","Economy","",false,true},
 {"setmoney","<player> <0..999999999>","Set an exact balance.","Economy","",false,true},
 {"economy","","Aggregate account and currency totals, including live balances.","Economy","",false,false},
 {"teleport","<player> <map> [x y]","Move to a verified walkable tile; never bypass object collision.","World","tp|teleportplayer|setlocation",false,false},
 {"goto","<player> <destination-player>","Move an explicit player to a safe tile near another player.","World","bring",false,false},
 {"unstuck","<player>","Return a character to its safe home spawn; no badge grants.","World","",false,false},
 {"tradecancel","<player>","Cancel an active trade/invitation without transferring assets.","Trading","",false,false},
 {"tradehistory","<player> [limit:1..100]","Inspect committed trades for an account.","Trading","",false,false},
 {"blocktrade","<player> <true|false>","Persistently block/unblock trading; cancel an active offer on block.","Trading","",false,true},
 {"warn","<player> <reason>","Record a durable warning; notify an online player privately.","Moderation","",false,false},
 {"warnings","<player> [limit:1..100]","Read recorded local-console warnings.","Moderation","",false,false},
 {"kick","<player> [reason]","Disconnect the selected online session; never a replacement session.","Moderation","",false,true},
 {"ban","<player> <permanent|10m|2h|7d> <reason>","Persist a timed or permanent login ban and disconnect.","Moderation","",false,true},
 {"unban","<player>","Remove the account ban without clearing an independent lock.","Moderation","",false,true},
 {"lockaccount","<player> <reason>","Persist a login lock independent of bans; disconnect if online.","Accounts","",false,true},
 {"unlockaccount","<player>","Remove only the independent account lock.","Accounts","",false,true},
 {"resetpassword","<player>","Generate a fresh strong password, show once here, then disconnect.","Accounts","",false,true},
 {"freeze","<player>","Persist an idle-player gameplay freeze; chat/login remain available.","Moderation","",false,true},
 {"unfreeze","<player>","Remove the gameplay freeze.","Moderation","",false,false},
 {"history","<player> [limit:1..100]","Read the transactional administrative audit for an account.","Moderation","",false,false},
 {"connections","","Local-only session IDs, names and directly connected peer addresses.","Diagnostics","",false,false},
 {"ipinfo","<player>","Local-only current transport peer; no fabricated historical IP.","Diagnostics","",false,false},
 {"save","[player]","Checkpoint one account, or every online account when omitted.","Maintenance","",false,false},
 {"saveall","","Checkpoint every online character atomically.","Maintenance","dbsave",false,false},
 {"reloadconfig","","Reload only console policy and registration_enabled; reject other edits.","Maintenance","reload",false,true},
 {"gc","","Request Unreal garbage collection and report collected objects.","Diagnostics","",false,false},
 {"memory","","Report actual process memory where supported and native allocation observations.","Diagnostics","",false,false},
 {"threads","","List current process thread names/IDs.","Diagnostics","",false,false},
 {"logs","[lines:1..100]","Read recent local console audit events, with bounded output.","Diagnostics","",false,false},
 {"shutdown","[seconds:0..3600]","Schedule a clean save/disconnect/lease-release shutdown.","Maintenance","stop|quit",false,true},
 {"restart","[seconds:0..3600]","Cleanly stop and ask the supplied launcher to restart (exit 75).","Maintenance","",false,true},
 {"cancelshutdown","","Cancel a scheduled shutdown/restart before it begins.","Maintenance","",false,false},
 {"createaccount","<username> <Kanto|Johto> <starter>","Create an ordinary test account; show generated password once locally.","Developer","",true,true},
 {"clonepokemon","<player> <uid|party:N>","Copy one Pok\u00e9mon for testing with a new unique ownership ID.","Developer","",true,false},
 {"testbattle","<player> <species> [level=5] [variety=normal]","Start a cloned AI test duel: no real rewards/capture/items or gym wins.","Developer","battle|spawnwild",true,false},
 {"win","<player>","Finish only a console-created test duel as a win.","Developer","",true,false},
 {"lose","<player>","Finish only a console-created test duel as a loss.","Developer","",true,false},
 {"endbattle","<player>","Cancel only a console-created test duel.","Developer","",true,false},
 {"sethp","<player> <uid|party:N> <hp>","Set a test Pok\u00e9mon HP within its real stat bounds.","Developer","",true,true},
 {"setstatus","<player> <uid|party:N> <none|burn|poison|toxic|paralysis|sleep>","Set only statuses the battle engine implements.","Developer","",true,true},
 {"addmove","<player> <uid|party:N> <move> <slot:1..4>","Teach any existing move into an explicit slot for testing.","Developer","",true,true},
 {"clearmoves","<player> <uid|party:N>","Clear moves for testing; the existing Struggle fallback remains.","Developer","",true,true},
};
inline std::string Lower(std::string S){for(char& C:S)if(C>='A'&&C<='Z')C=char(C-'A'+'a');return S;}
inline const Command* Find(std::string Name)
{
 Name=Lower(Name);if(!Name.empty()&&Name[0]=='/')Name.erase(0,1);
 for(const auto& C:Commands){if(Name==C.Name)return &C;std::string A=C.Aliases;std::size_t Start=0;
  while(Start<A.size()){auto End=A.find('|',Start);if(Name==A.substr(Start,End-Start))return &C;if(End==std::string::npos)break;Start=End+1;}}
 return nullptr;
}
inline bool Parse(const std::string& Line,std::vector<std::string>& Out,std::string& Error)
{
 Out.clear();Error.clear();if(Line.size()>4096){Error="Command exceeds its bounded input size.";return false;}
 std::string Word;char Quote=0;bool Escaped=false,HasWord=false;
 for(unsigned char Byte:Line){char C=char(Byte);if((Byte<32&&C!='\t')||Byte==127){Error="Enter one command without control characters.";return false;}
  if(Escaped){Word+=C;Escaped=false;HasWord=true;continue;}
  if(C=='\\'&&Quote!='\''){Escaped=true;HasWord=true;continue;}
  if(Quote){if(C==Quote)Quote=0;else Word+=C;HasWord=true;continue;}
  if(C=='\''||C=='"'){Quote=C;HasWord=true;continue;}
  if(C==' '||C=='\t'){if(HasWord){Out.push_back(Word);Word.clear();HasWord=false;if(Out.size()>21){Error="Too many command arguments.";return false;}}}
  else{Word+=C;HasWord=true;}
 }
 if(Quote||Escaped){Error="Unclosed quote or trailing escape.";return false;}
 if(HasWord)Out.push_back(Word);
 if(Out.size()>21){Error="Too many command arguments.";return false;}return true;
}
inline bool Number(const std::string& S,std::int64_t Min,std::int64_t Max,std::int64_t& Out)
{
 if(S.empty()||S.size()>16)return false;
 std::size_t I=0;bool Negative=S[0]=='-';if(Negative)I=1;if(I==S.size())return false;
 std::int64_t N=0;for(;I<S.size();++I){char C=S[I];if(C<'0'||C>'9')return false;if(N>(std::numeric_limits<std::int64_t>::max()-(C-'0'))/10)return false;N=N*10+C-'0';}
 Out=Negative?-N:N;return Out>=Min&&Out<=Max;
}
inline bool Boolean(const std::string& S,bool& Out){const auto V=Lower(S);if(V!="true"&&V!="false")return false;Out=V=="true";return true;}
inline bool Duration(const std::string& S,std::int64_t& Out)
{
 if(Lower(S)=="permanent"){Out=0;return true;}if(S.size()<2)return false;const char Unit=Lower(S).back();const int Scale=Unit=='s'?1:Unit=='m'?60:Unit=='h'?3600:Unit=='d'?86400:0;
 std::int64_t N=0;if(!Scale||!Number(S.substr(0,S.size()-1),1,999999,N)||N>31536000/Scale)return false;Out=N*Scale;return true;
}
}
