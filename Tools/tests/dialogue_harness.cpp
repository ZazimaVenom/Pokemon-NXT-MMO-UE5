#include "NXTDialogueRules.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>
static std::string Decode(const std::string& Text)
{
 assert(Text.size()%2==0);std::string Out;
 for(std::size_t I=0;I<Text.size();I+=2)Out+=char(std::stoi(Text.substr(I,2),nullptr,16));
 return Out;
}
int main(int Count,char** Args)
{
 assert(Count==2);std::ifstream Input(Args[1]);assert(Input);std::string Line;std::size_t Cases=0;
 while(std::getline(Input,Line))
 {
  std::stringstream Stream(Line);std::vector<std::string> F;std::string Part;
  while(std::getline(Stream,Part,'\t'))F.push_back(Part);
  assert(F.size()==13);NXTDialogueRules::Context C;const auto Map=Decode(F[0]),Source=Decode(F[1]);C.Region=Map.substr(0,Map.find('_'));C.Player=Decode(F[2]);C.TradeContext=F[3]=="1";
  for(std::size_t I=0;I<6;++I)C.PartyNames[I]=Decode(F[4+I]);
  std::string Out;const bool Allowed=NXTDialogueRules::EntryAllowed(Map,Source);
  const bool Success=Allowed&&NXTDialogueRules::Render(Decode(F[10]),C,Out);
  if(Success!=(F[11]=="1")||(Success&&Out!=Decode(F[12])))
  {std::cerr<<"Dialogue mismatch at fixture "<<Cases<<"\n";return 1;}
  ++Cases;
 }
 NXTDialogueRules::Context C;C.Region="kanto";C.Player="{RIVAL}";std::string Out;
 assert(NXTDialogueRules::Render("{PLAYER}",C,Out)&&Out=="{RIVAL}");++Cases;
 assert(!NXTDialogueRules::Render(std::string(32769,'x'),C,Out)&&Out.empty());++Cases;
 assert(!NXTDialogueRules::Render("{VERSION}",C,Out,1)&&Out.empty());++Cases;
 assert(!NXTDialogueRules::Render("x",C,Out,0)&&Out.empty());++Cases;
 assert(NXTDialogueRules::Render("",C,Out,0)&&Out.empty());++Cases;
 C.Region="untrusted";assert(!NXTDialogueRules::Render("text",C,Out));++Cases;
 assert(!NXTDialogueRules::EntryAllowed("kanto","kanto"));++Cases;
 assert(!NXTDialogueRules::EntryAllowed("kanto_1_1","johto"));++Cases;
 std::cout<<"{\"checks\":"<<Cases<<"}";
}
