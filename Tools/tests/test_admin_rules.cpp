#include "NXTAdminRules.h"
#include <cassert>
#include <iostream>
#include <set>
int main()
{
 using namespace NXTAdminRules;int checks=0;auto Check=[&](bool C){assert(C);++checks;};
 std::set<std::string> Names,Aliases;int Count=0;
 for(const auto& C:Commands){++Count;Check(Names.insert(C.Name).second);Check(Find(C.Name)==&C);std::string A=C.Aliases;size_t Start=0;while(Start<A.size()){const auto End=A.find('|',Start);const auto Alias=A.substr(Start,End-Start);Check(Aliases.insert(Alias).second);Check(Find(Alias)==&C);if(End==std::string::npos)break;Start=End+1;}}
 Check(Count==81);Check(Aliases.size()==21);for(const auto& A:Aliases)Check(!Names.count(A));
 Check(std::string(Find("/TP")->Name)=="teleport");Check(std::string(Find("SPAWNWILD")->Name)=="testbattle");Check(Find("not-a-command")==nullptr);
 std::vector<std::string> Tokens;std::string Error;
 Check(Parse("givepokemon Alice \"Mr. Mime\" 25 shiny",Tokens,Error)&&Tokens==std::vector<std::string>({"givepokemon","Alice","Mr. Mime","25","shiny"}));
 Check(Parse("warn Alice 'Use trade chat, please.'",Tokens,Error)&&Tokens[2]=="Use trade chat, please.");
 Check(Parse("warn Alice \"quoted \\\"text\\\"\"",Tokens,Error)&&Tokens[2]=="quoted \"text\"");
 Check(Parse("help\titems",Tokens,Error)&&Tokens.size()==2);Check(Parse("  ",Tokens,Error)&&Tokens.empty());
 Check(Parse("warn Alice ''",Tokens,Error)&&Tokens[2].empty());
 Check(!Parse("warn Alice \"unfinished",Tokens,Error));Check(!Parse("help\\",Tokens,Error));
 Check(!Parse("help\nshutdown",Tokens,Error));Check(!Parse("warn a \033[2J",Tokens,Error));
 Check(!Parse(std::string(4097,'a'),Tokens,Error));
 std::string TooMany="help";for(int I=0;I<21;++I)TooMany+=" a";Check(!Parse(TooMany,Tokens,Error));
 std::int64_t N=0;for(int I=0;I<=999;++I)Check(Number(std::to_string(I),0,999,N)&&N==I);
 for(const auto& Bad:{"","+1","1.0","1e2"," 1","1 ","99999999999999999","-","--1","nan","0x10"})Check(!Number(Bad,0,999,N));
 Check(!Number("-1",0,999,N));Check(!Number("1000",0,999,N));Check(Number("-1",-1,999,N)&&N==-1);
 bool B=false;Check(Boolean("TRUE",B)&&B);Check(Boolean("False",B)&&!B);Check(!Boolean("1",B));
 Check(Duration("permanent",N)&&N==0);Check(Duration("10m",N)&&N==600);Check(Duration("2H",N)&&N==7200);Check(Duration("7d",N)&&N==604800);Check(Duration("365d",N)&&N==31536000);
 for(const auto& Bad:{"366d","0s","1y","-1s","1.5h","permanentx","999999d"})Check(!Duration(Bad,N));
 Check(Find("resetpassword")->Confirm);Check(Find("createaccount")->Developer&&Find("createaccount")->Confirm);Check(!Find("help")->Confirm);Check(Find("cancelshutdown")&&!Find("cancelshutdown")->Confirm);
 std::cout<<checks<<" native admin parser/registry/bounds checks passed\n";
}
