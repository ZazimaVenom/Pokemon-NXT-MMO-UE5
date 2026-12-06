#pragma once

// Original 320 x 112 battle field. Paint once into the transient RGB texture.
// Keep the horizon and the two clearings aligned with the sprite foot anchors.
namespace NXTBattleMeadow
{
constexpr int Width = 320;
constexpr int Height = 112;

template<class Pixel>
void Draw(Pixel Set)
{
    using Ink = unsigned;
    auto Dot = [&](int X, int Y, Ink C)
    {
        if (X >= 0 && X < Width && Y >= 0 && Y < Height) Set(X,Y,C);
    };
    auto Line = [&](int L, int R, int Y, Ink C)
    {
        if (Y < 0 || Y >= Height) return;
        if (L < 0) L = 0;
        if (R >= Width) R = Width - 1;
        for (int X=L; X<=R; ++X) Set(X,Y,C);
    };
    auto Oval = [&](int X, int Y, int W, int H, Ink C)
    {
        // Integer ellipse, mirrored scanlines. All dimensions are in art pixels.
        int Half = W;
        for (int I=0; I<=H; ++I)
        {
            while (Half>0 && Half*Half*H*H + I*I*W*W > W*W*H*H) --Half;
            Line(X-Half,X+Half,Y+I,C);
            if (I) Line(X-Half,X+Half,Y-I,C);
        }
    };
    unsigned Seed = 0x25d9e923u;
    auto Pick = [&](int Count)
    {
        Seed = Seed * 1664525u + 1013904223u;
        return int((Seed >> 8) % unsigned(Count));
    };

    // Banded summer sky, high cirrus and three banks of sunlit cumulus.
    constexpr Ink Sky[] = {0x68b8eb,0x74c4ee,0x80d0ef,0x8ddbf0,0xa0e4f0,0xb6ebef,0xc8f2ed,0xd4f5e9};
    for (int Y=0; Y<40; ++Y) Line(0,Width-1,Y,Sky[Y/5]);
    for (int I=0; I<26; ++I)
    {
        const int X=Pick(Width), Y=Pick(19);
        Line(X,X+4+Pick(20),Y,Sky[Y/5+1]);
    }
    auto Cloud = [&](int X, int Y)
    {
        for (int Pass=2; Pass>=0; --Pass)
        {
            const Ink C = Pass==2 ? 0xa9ddef : Pass==1 ? 0xd8f5f6 : 0xfffdf0;
            const int B=Y+Pass*2;
            Oval(X-14,B-2,11,3,C); Oval(X-7,B-5,8,6,C);
            Oval(X+3,B-6,10,9,C); Oval(X+13,B-3,8,5,C);
            Oval(X+7,B-9,6,5,C); Oval(X-20,B-1,6,3,C);
            Oval(X+19,B,12,2,C); Line(X-31,X+29,B,C);
        }
        Line(X-35,X-28,Y-2,0xfffdf0); Line(X+12,X+37,Y+4,0xe1f8f0);
    };
    Cloud(21,19); Cloud(107,24); Cloud(193,18); Cloud(307,15);

    // Layered peaks. Offset the ridge on each row to give the lit faces
    // a craggy outline, keeping contrast low behind the battle sprites.
    auto Peak = [&](int X, int Top, int Slope, Ink Light, Ink Shade, bool Snow)
    {
        int Left=0, Right=0, Ridge=0;
        for (int I=0; I<39-Top; ++I)
        {
            Left += (Slope+Pick(5))/3;
            Right += (Slope+Pick(6))/3;
            Ridge += Pick(3)-1;
            const int Mid=X+I/2+Ridge;
            Line(X-Left,Mid,Top+I,Light);
            Line(Mid+1,X+Right,Top+I,Shade);
            if (Snow && I<10)
            {
                for (int Off=-Left; Off<=Right; ++Off)
                {
                    const int Fold=(Off+32)%9;
                    if (I < 4+(Fold<5?Fold:9-Fold))
                        Dot(X+Off,Top+I,X+Off<=Mid?0xf1fbf6:0xbbe3ed);
                }
            }
        }
    };
    Peak(17,18,6,0xa1dae2,0x90c9de,false);
    Peak(105,14,6,0xa1dae2,0x90c9de,false);
    Peak(133,18,6,0xa1dae2,0x90c9de,false);
    Peak(248,13,7,0xa1dae2,0x90c9de,false);
    Peak(316,17,6,0xa1dae2,0x90c9de,false);
    Peak(64,6,4,0x86c8dc,0x6fafd0,true);
    Peak(149,10,4,0x83c9d7,0x62afc6,true);
    Peak(170,18,3,0x79c4ce,0x5eaac0,false);
    Peak(274,13,4,0x83c9d7,0x62afc6,true);
    for (int I=0; I<23; ++I)
    {
        const int X=Pick(Width), Y=23+Pick(11);
        Line(X,X+4+Pick(20),Y,0xa1d9dd);
    }

    // Distant overlapping hills, firs and the near line of broadleaf trees.
    for (int X=-20; X<Width+20; X+=30)
    {
        const int H=8+Pick(8);
        Oval(X,41,34,H,0x63bcad);
        Oval(X+12,42,30,H-3,0x4fa79e);
    }
    for (int X=0; X<Width; X+=2+Pick(4))
    {
        const int Top=25+Pick(10), H=38-Top;
        for (int I=0; I<=H; ++I)
        {
            const int W=(I+2)/4+(I%4==3?1:0);
            Line(X-W,X,Top+I,0x54af92);
            Line(X,X+W,Top+I,0x3d9388);
        }
    }
    for (int X=-4; X<Width+10; X+=6+Pick(7))
    {
        const int Y=33+Pick(5), R=4+Pick(4);
        Oval(X,Y+2,R+2,R,0x327f73);
        Oval(X-1,Y,R+1,R,0x42a26e);
        Oval(X-3,Y-1,R-2,R-1,0x70bf6b);
        Oval(X+2,Y-2,R-2,R-3,0x65b968);
        Line(X-4,X-2,Y-R+1,0xa6d872);
        Dot(X-5,Y-R+2,0x95d36a);
        Line(X+1,X+3,Y-R+2,0x87cd65);
        Line(X-1,X+1,Y+3,0x389570);
        Dot(X+3,Y,0x4baa6b);
        Dot(X+4,Y+1,0x4baa6b);
    }

    // Preserve a few taller silhouettes at the edges of the clearing.
    auto Fir = [&](int X, int Y, int Scale)
    {
        for (int Tier=0; Tier<3; ++Tier)
        {
            const int W=3+Scale+Tier, B=Y+(Scale+3)*Tier;
            for (int I=0; I<=W+2; ++I)
            {
                const int Half=I*W/(W+2);
                Line(X-Half,X+Half,B+I,0x308b74);
                if (I<W+2) Line(X-Half,X+Half/3,B+I,0x4baa74);
                if (I<W) Line(X-Half,X-Half/2,B+I,0x71c16b);
            }
        }
    };
    Fir(3,19,2); Fir(13,23,1); Fir(118,24,1);
    Fir(196,24,1); Fir(303,22,1); Fir(314,18,2);

    // Short grass in bands of increasing width toward the viewer.
    constexpr Ink Lawn[] = {0xbde879,0xa2dc73,0x90d574,0x83ce73,0x73c672,0x69bc70,0x60b36c};
    for (int Y=39; Y<Height; ++Y)
    {
        const int Band=Y<41?0:Y<45?1:Y<51?2:Y<60?3:Y<74?4:Y<93?5:6;
        Line(0,Width-1,Y,Lawn[Band]);
        for (int I=0; I<4; ++I)
        {
            const int X=Pick(Width);
            Line(X,X+Pick(15)+3,Y,Lawn[Band>0?Band-1:0]);
        }
    }
    for (int X=0; X<Width; X+=2+Pick(6))
    {
        const int W=Pick(3);
        Line(X,X+W,38,0xbde879); Dot(X-1,39,0xa2dc73);
    }
    auto Tuft = [&](int X, int Y, int S, Ink Light, Ink Shadow)
    {
        Line(X-S-1,X+S+1,Y,Shadow);
        for (int I=0; I<S; ++I)
        {
            Dot(X-I-1,Y-I-1,Light); Dot(X+I+1,Y-I-1,Light);
            Dot(X,Y-I-2,Light);
        }
    };
    for (int I=0; I<270; ++I)
    {
        const int X=Pick(Width), Y=40+Pick(Height-40);
        if (I%3) Line(X,X+Pick(6)+1,Y,Y<56?0xb2e77a:0x8ad770);
        else Tuft(X,Y,Y>76?2:1,Y<58?0xcbea7a:0x99dc69,Y<55?0x6abb64:0x47a362);
    }
    auto Flowers = [&](int X, int Y, int Count)
    {
        for (int I=0; I<Count; ++I)
        {
            const int U=X+Pick(15), V=Y+Pick(6);
            Tuft(U,V+2,1,0x94d957,0x389363);
            const Ink Petals=I%3==0?0xff8e70:0xfffee1;
            Dot(U,V-1,Petals); Line(U-1,U+1,V,Petals);
            Dot(U,V,0xffcf46);
        }
    };
    Flowers(4,54,5); Flowers(100,46,4); Flowers(169,60,6);
    Flowers(292,52,4); Flowers(265,84,6); Flowers(26,74,6); Flowers(142,88,5);

    // Wide, stepped turf islands and warm elliptical contact shadows.
    auto Clearing = [&](int X, int Y, int W, int H)
    {
        Oval(X,Y+4,W+2,H,0x459e60);
        Oval(X,Y+2,W+1,H+1,0x56ad55);
        Oval(X,Y+1,W,H+1,0x80c54e);
        Oval(X,Y,W,H,0xb7e568);
        Oval(X,Y-1,W-4,H-1,0xe2ef8d);
        Oval(X,Y,W-8,H-2,0xcbe970);
        Oval(X,Y,W-17,H-4,0xb7de65);
        Oval(X,Y+1,W/2,H/3,0x93c455);
        for (int I=0; I<2; ++I)
        {
            const int Sign=I?1:-1;
            for (int J=0; J<7; ++J)
            {
                const int L=X+Sign*(W/2+Pick(W/4));
                const int B=Y+Pick(H)-H/2;
                Line(L-2,L+2,B,0xe0ee87);
            }
            Tuft(X+Sign*(W-5),Y+2,2,0xe7f78a,0x96cc51);
            Tuft(X+Sign*(W-12),Y+H/2+1,1,0xe7f78a,0x96cc51);
            Tuft(X+Sign*(W-19),Y-H/2,1,0xe7f78a,0x96cc51);
        }
    };
    Clearing(239,54,54,10);
    Clearing(77,103,78,16);
}
}
