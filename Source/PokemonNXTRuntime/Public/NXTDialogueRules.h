#pragma once
#include <array>
#include <string>
#include <cstddef>

// The standalone renderer substitutes one token at a time. Replacement text is
// never reparsed, so a trainer name cannot introduce another dialogue token.
namespace NXTDialogueRules
{
struct Context
{
 std::string Player;
 std::string Region;
 std::array<std::string,6> PartyNames;
 bool TradeContext=false;
};
inline bool EntryAllowed(const std::string& MapId,const std::string& SourceRegion)
{
 const auto Split=MapId.find('_');if(Split==std::string::npos)return false;
 const auto Region=MapId.substr(0,Split);
 return (Region=="kanto"||Region=="johto")&&SourceRegion==Region;
}
inline std::string PartyName(const Context& C,std::size_t Index)
{return Index<C.PartyNames.size()&&!C.PartyNames[Index].empty()?C.PartyNames[Index]:"Pokémon";}
inline std::string Replacement(const std::string& Token,const Context& C)
{
 if(Token=="PLAYER")return C.Player;
 if(Token=="VERSION")return C.Region=="kanto"?"FireRed":"Ultra Shiny Gold Sigma";
 if(Token=="KUN")return {};
 if(Token=="RIVAL")return "Rival";
 if(Token=="EVIL_TEAM"||Token=="EVIL_TEAM2")return "Team Rocket";
 if(Token=="EVIL_LEADER"||Token=="EVIL_LEADER2")return "Giovanni";
 if(Token=="LEGENDARY"||Token=="LEGENDARY2")return "legendary Pokémon";
 if(Token=="NUMBER")return "number";
 if(Token=="STR_VAR_1")return C.TradeContext?"Pokémon":"Trainer";
 if(Token=="STR_VAR_2"||Token=="STR_VAR_3")return "Pokémon";
 if(Token=="LEAD_SPECIES"||Token=="PARTY_MON")return PartyName(C,0);
 if(Token.size()==11&&Token.compare(0,10,"PARTY_MON_")==0&&Token[10]>='1'&&Token[10]<='6')return PartyName(C,std::size_t(Token[10]-'1'));
 return "…";
}
inline bool TokenCharacter(char C){return (C>='A'&&C<='Z')||(C>='0'&&C<='9')||C=='_';}
inline bool Render(const std::string& Message,const Context& C,std::string& Out,std::size_t MaximumBytes=32768)
{
 Out.clear();if(Message.size()>32768||(C.Region!="kanto"&&C.Region!="johto"))return false;
 for(std::size_t I=0;I<Message.size();)
 {
  std::size_t End=I+1;
  if(Message[I]=='{')
  {
   while(End<Message.size()&&TokenCharacter(Message[End]))++End;
   if(End>I+1&&End<Message.size()&&Message[End]=='}')
   {
    const auto Text=Replacement(Message.substr(I+1,End-I-1),C);
    if(Text.size()>MaximumBytes-Out.size()){Out.clear();return false;}
    Out+=Text;I=End+1;continue;
   }
  }
  if(Out.size()>=MaximumBytes){Out.clear();return false;}
  Out+=Message[I++];
 }
 return true;
}
}
