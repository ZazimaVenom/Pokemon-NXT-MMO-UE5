#pragma once

class ANXTPlayerController;
class UCameraComponent;

// Game-thread only. A game viewport can be shared by several local controllers.
namespace NXTPixelPresentation
{
 void ConfigureCamera(UCameraComponent& Camera);
 void Acquire(ANXTPlayerController& Controller);
 void Release(ANXTPlayerController& Controller);
 void Shutdown();
}
