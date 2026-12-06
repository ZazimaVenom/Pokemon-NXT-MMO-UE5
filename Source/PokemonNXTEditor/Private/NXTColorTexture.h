#pragma once

#include "Engine/Texture2D.h"

namespace NXTColorTexture
{
// All PNGs in the NXT manifest are artwork. Normal-map detection may already
// have run in a factory or Interchange pipeline by the time setup sees them.
// UserInterface2D (RGBA) preserves small palette changes and hard alpha edges
// that would pick up visible 4x4 block artifacts with BC1/BC3 compression.
inline bool Matches(const UTexture2D& T)
{
 return T.CompressionSettings==TC_EditorIcon && T.SRGB && !T.bFlipGreenChannel
  && !T.CompressionNoAlpha && T.AdjustMinAlpha==0.f && T.AdjustMaxAlpha==1.f
  && !T.VirtualTextureStreaming && !T.bUseLegacyGamma
  && T.LODGroup==TEXTUREGROUP_Pixels2D && T.Filter==TF_Nearest
  && T.MipGenSettings==TMGS_NoMipmaps && T.AddressX==TA_Clamp && T.AddressY==TA_Clamp;
}
inline void Apply(UTexture2D& T)
{
 T.CompressionSettings=TC_EditorIcon;
 T.bFlipGreenChannel=false;
 T.CompressionNoAlpha=false;
 T.AdjustMinAlpha=0.f;
 T.AdjustMaxAlpha=1.f;
 T.VirtualTextureStreaming=false;
 T.bUseLegacyGamma=false;
 T.SRGB=true;
 T.LODGroup=TEXTUREGROUP_Pixels2D;
 T.Filter=TF_Nearest;
 T.MipGenSettings=TMGS_NoMipmaps;
 T.AddressX=TA_Clamp;
 T.AddressY=TA_Clamp;
}
}
