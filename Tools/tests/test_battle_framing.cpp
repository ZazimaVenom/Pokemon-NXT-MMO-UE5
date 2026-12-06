#include "NXTBattleFraming.h"
#include "NXTBattleMeadow.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
int main()
{
    using namespace NXTBattleMeadow;
    std::vector<bool> Painted(Width*Height);
    Draw([&](int X,int Y,unsigned RGB){
        assert(X>=0&&Y>=0&&X<Width&&Y<Height&&RGB<=0xffffff);
        Painted[Y*Width+X]=true;
    });
    assert(std::all_of(Painted.begin(),Painted.end(),[](bool V){return V;}));
    double L,T,R,B,W,H;
    int Count=0;
    while(std::cin>>L>>T>>R>>B>>W>>H)
    {
        for(bool Player:{false,true})for(bool Mirror:{false,true})
        {
            const auto Place=NXTBattleFraming::Place(Player,Mirror,L,T,R,B,W,H);
            const double Left=Place.X+(Mirror?W-R:L)*Place.W/W;
            const double Right=Place.X+(Mirror?W-L:R)*Place.W/W;
            const double Bottom=Place.Y+B*Place.H/H;
            const double Top=Place.Y+T*Place.H/H;
            assert(std::abs(Bottom-(Player?416.:220.))<1e-6);
            assert(std::abs((Left+Right)/2-(Player?308.:956.))<1e-6);
            assert(Left>=0&&Right<=1280&&Top>=0&&Bottom<=448);
            assert(Player?Top>=171.99:Bottom<=274);
            ++Count;
        }
    }
    assert(Count>0);
    std::cout<<Count<<" sprite anchor and clearance cases passed; "<<Painted.size()<<" meadow pixels verified\n";
}
