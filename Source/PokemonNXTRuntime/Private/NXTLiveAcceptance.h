#pragma once

// This driver is unavailable in Shipping and is dormant without explicit test flags.
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
namespace NXTLiveAcceptance
{
 void Start();
 void Stop();
}
#endif
