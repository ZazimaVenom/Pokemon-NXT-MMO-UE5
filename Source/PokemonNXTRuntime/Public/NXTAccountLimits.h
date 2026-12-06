#pragma once
#include <cstdint>
namespace NXTAccountLimits
{
constexpr std::int64_t AccountBytes=8LL*1024*1024;
constexpr std::int64_t TradeIntentBytes=17LL*1024*1024;
constexpr std::int64_t AdminIntentBytes=32LL*1024*1024;
static_assert(TradeIntentBytes>2*AccountBytes,"The two-owner journal needs framing headroom.");
}
