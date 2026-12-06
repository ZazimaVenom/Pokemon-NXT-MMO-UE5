#include "NXTColorTexture.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTColorTextureTest,"PokemonNXT.Setup.ColorTextures",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTColorTextureTest::RunTest(const FString& Parameters)
{
 UTexture2D* Image=NewObject<UTexture2D>(GetTransientPackage(),NAME_None,RF_Transient);
 Image->CompressionSettings=TC_Normalmap;
 Image->LODGroup=TEXTUREGROUP_WorldNormalMap;
 Image->bFlipGreenChannel=true;
 Image->CompressionNoAlpha=true;
 Image->AdjustMinAlpha=-1.f;
 Image->SRGB=false;
 Image->VirtualTextureStreaming=true;
 TestFalse(TEXT("An auto-detected normal map requires repair"),NXTColorTexture::Matches(*Image));
 NXTColorTexture::Apply(*Image);
 TestTrue(TEXT("The corrected asset will be skipped on subsequent runs"),NXTColorTexture::Matches(*Image));
 TestTrue(TEXT("Color and transparency survive the conversion"),Image->CompressionSettings==TC_EditorIcon&&Image->SRGB&&!Image->bFlipGreenChannel&&!Image->CompressionNoAlpha&&Image->AdjustMinAlpha==0.f&&Image->AdjustMaxAlpha==1.f);
 TestTrue(TEXT("All image users share a point-sampled standard texture"),Image->Filter==TF_Nearest&&Image->MipGenSettings==TMGS_NoMipmaps&&!Image->VirtualTextureStreaming);
 Image->SRGB=false;
 TestFalse(TEXT("A stale linear texture requires repair even with RGBA compression"),NXTColorTexture::Matches(*Image));
 Image->SRGB=true;
 Image->Filter=TF_Bilinear;
 TestFalse(TEXT("A filtered sprite also requires repair"),NXTColorTexture::Matches(*Image));
 return true;
}
#endif
