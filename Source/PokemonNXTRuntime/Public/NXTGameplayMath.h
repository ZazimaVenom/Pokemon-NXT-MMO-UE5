#pragma once
// Pure C++ arithmetic port from the supplied Pokemon NXT 0.6.12-alpha baseline.
// No Unreal headers: this exact code is compiled by Tools/test_gameplay_math.py.
#include <algorithm>
#include <cstdint>
#include <limits>

namespace NXTMath
{
inline int GrowthExperience(int level, int growth)
{
    if (level <= 1) return 0;
    const std::int64_t n = std::min(level, 100);
    const std::int64_t cube = n*n*n;
    std::int64_t value = cube;
    switch (growth)
    {
    case 1:
        if (n <= 50) value = cube*(100-n)/50;
        else if (n <= 68) value = cube*(150-n)/100;
        else if (n <= 98) value = cube*((1911-10*n)/3)/500;
        else value = cube*(160-n)/100;
        break;
    case 2:
        if (n <= 15) value = cube*((n+1)/3+24)/50;
        else if (n <= 36) value = cube*(n+14)/50;
        else value = cube*(n/2+32)/50;
        break;
    case 3: value = 6*cube/5-15*n*n+100*n-140; break;
    case 4: value = 4*cube/5; break;
    case 5: value = 5*cube/4; break;
    default: break;
    }
    return static_cast<int>(std::max<std::int64_t>(0,value));
}

inline double TypeMultiplier(int attackType, int defenseType)
{
    // Values are half-units: immune=0, resisted=1, neutral=2, effective=4.
    // ROM indices: Normal..Steel (0..8), Mystery (9), Fire..Fairy (10..18).
    static const unsigned char HalfUnits[19][19] = {
        {2,2,2,2,2,1,2,0,1,2,2,2,2,2,2,2,2,2,2},
        {4,2,1,1,2,4,1,0,4,2,2,2,2,2,1,4,2,4,1},
        {2,4,2,2,2,1,4,2,1,2,2,2,4,1,2,2,2,2,2},
        {2,2,2,1,1,1,2,1,0,2,2,2,4,2,2,2,2,2,4},
        {2,2,0,4,2,4,1,2,4,2,4,2,1,4,2,2,2,2,2},
        {2,1,4,2,1,2,4,2,1,2,4,2,2,2,2,4,2,2,2},
        {2,1,1,1,2,2,2,1,1,2,1,2,4,2,4,2,2,4,1},
        {0,2,2,2,2,2,2,4,1,2,2,2,2,2,4,2,2,1,2},
        {2,2,2,2,2,4,2,2,1,2,1,1,2,1,2,4,2,2,4},
        {2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2},
        {2,2,2,2,2,1,4,2,4,2,1,1,4,2,2,4,1,2,2},
        {2,2,2,2,4,4,2,2,2,2,4,1,1,2,2,2,1,2,2},
        {2,2,1,1,4,4,1,2,1,2,1,4,1,2,2,2,1,2,2},
        {2,2,4,2,0,2,2,2,2,2,2,4,1,1,2,2,1,2,2},
        {2,4,2,4,2,2,2,2,1,2,2,2,2,2,1,2,2,0,2},
        {2,2,4,2,4,2,2,2,1,2,1,1,4,2,2,1,4,2,2},
        {2,2,2,2,2,2,2,2,1,2,2,2,2,2,2,2,4,2,0},
        {2,1,2,2,2,2,2,4,1,2,2,2,2,2,4,2,2,1,1},
        {2,4,2,1,2,2,2,2,1,2,1,2,2,2,2,2,4,4,2},
    };
    if (attackType < 0 || attackType >= 19 || defenseType < 0 || defenseType >= 19) return 1.0;
    return HalfUnits[attackType][defenseType] / 2.0;
}

inline int Stat(int base, int level, int iv, int ev, int nature, int statIndex, bool shedinja = false)
{
    if (statIndex < 0 || statIndex > 5) return 0;
    base = std::max(1,std::min(base,255));
    level = std::max(1,std::min(level,100));
    iv = std::max(0,std::min(iv,31));
    ev = std::max(0,std::min(ev,255));
    nature = std::max(0,std::min(nature,24));
    const int raw = (2*base+iv+ev/4)*level/100;
    if (statIndex == 0) return shedinja ? 1 : raw+level+10;
    int value = raw+5;
    const int boost=nature/5, drop=nature%5;
    if (boost != drop)
    {
        if (statIndex == boost+1) value=value*110/100;
        else if (statIndex == drop+1) value=value*90/100;
    }
    return value;
}

inline int BaseDamage(int level, int power, int attack, int defense)
{
    // The baseline floors after each integer division; caller applies STAB,
    // effectiveness, critical, weather, status and random damage modifiers.
    const std::int64_t n = std::max(1,std::min(level,100));
    const std::int64_t p = std::max(1,std::min(power,65535));
    const std::int64_t a = std::max(1,std::min(attack,1000000));
    const std::int64_t d = std::max(1,std::min(defense,1000000));
    const std::int64_t result = ((2*n/5+2)*p*a/d/50)+2;
    return static_cast<int>(std::min<std::int64_t>(result,std::numeric_limits<int>::max()));
}
}
