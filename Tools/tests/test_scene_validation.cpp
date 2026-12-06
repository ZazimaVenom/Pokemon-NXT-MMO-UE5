#include "NXTSceneValidation.h"
#include <cassert>
#include <iostream>
int main()
{
 using namespace NXTSceneValidation;
 FProbe Empty;assert(!Empty.HasWorld());
 FProbe Black;for(int I=0;I<65536;++I)Black.Add(0,0,0);assert(!Black.HasWorld());
 FProbe Sky;for(int I=0;I<65536;++I)Sky.Add(80,120,220);assert(!Sky.HasWorld());
 FProbe Checker;for(int I=0;I<65536;++I){const unsigned C=(I%2)?192:64;Checker.Add(C,C,C);}assert(!Checker.HasWorld());
 FProbe TinySprite;for(int I=0;I<65536;++I){if(I<512)TinySprite.Add(200,I%160,20);else TinySprite.Add(0,0,0);}assert(!TinySprite.HasWorld());
 FProbe Terrain;for(int I=0;I<65536;++I)Terrain.Add(48+(I%8)*24,80+((I/8)%6)*24,32+((I/48)%4)*24);assert(Terrain.HasWorld());
 FProbe EdgeOnly;for(int I=0;I<65536;++I){if(I<10000)EdgeOnly.Add(48+(I%8)*24,160,32);else EdgeOnly.Add(0,0,0);}assert(!EdgeOnly.HasWorld());
 FProbe Small;for(int I=0;I<1024;++I)Small.Add(48+(I%8)*24,160,32);assert(!Small.HasWorld());
 assert(Terrain.LitFraction()==1.0&&Terrain.ColorfulFraction()>.05&&Terrain.UniqueColors>=8);
 std::cout<<"9 scene-only black/uniform/placeholder/tiny-avatar/terrain pixel checks passed\n";
}
