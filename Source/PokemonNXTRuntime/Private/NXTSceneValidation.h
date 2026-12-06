#pragma once
#include <array>
#include <cstdint>

// Scene-only screenshot evidence for the development live acceptance runner.
// This detects the reported empty scene; it does not judge artistic correctness.
namespace NXTSceneValidation
{
struct FProbe
{
 std::int64_t Pixels=0, Lit=0, Colorful=0;
 std::array<bool,4096> Colors{};
 int UniqueColors=0;
 void Add(unsigned R,unsigned G,unsigned B)
 {
  ++Pixels;
  const unsigned Max=R>G?(R>B?R:B):(G>B?G:B);
  const unsigned Min=R<G?(R<B?R:B):(G<B?G:B);
  if(Max>32)++Lit;
  if(Max>48&&Max-Min>24)++Colorful;
  const unsigned Bucket=((R>>4)<<8)|((G>>4)<<4)|(B>>4);
  if(!Colors[Bucket]){Colors[Bucket]=true;++UniqueColors;}
 }
 double LitFraction()const{return Pixels?static_cast<double>(Lit)/Pixels:0.;}
 double ColorfulFraction()const{return Pixels?static_cast<double>(Colorful)/Pixels:0.;}
 bool HasWorld()const
 {return Pixels>=4096&&LitFraction()>=.20&&ColorfulFraction()>=.05&&UniqueColors>=8;}
};
}
