#include <array>
#include <cassert>
#include <cstring>
#include <type_traits>
#include <string_view>
namespace UI { constexpr int NamespaceValue=37; }
#if TEST_RESTORE
#define UI PreservedCallerUI
#endif
#define THIRD_PARTY_INCLUDES_START
#define THIRD_PARTY_INCLUDES_END
#include "NXTOpenSSL.h"
#if TEST_RESTORE
#define STRINGIFY_IMPL(Value) #Value
#define STRINGIFY(Value) STRINGIFY_IMPL(Value)
static_assert(std::string_view(STRINGIFY(UI))=="PreservedCallerUI");
#undef UI
#else
#ifdef UI
#error UI macro escaped the OpenSSL wrapper
#endif
#endif
static_assert(UI::NamespaceValue==37);
static_assert(std::is_same<UI_ST,struct ui_st>::value);
int main()
{
 constexpr std::array<unsigned char,32> Expected={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
 std::array<unsigned char,32> Bytes{};unsigned int Size=0;
 assert(EVP_Digest("abc",3,Bytes.data(),&Size,EVP_sha256(),nullptr)==1);
 assert(Size==Bytes.size());assert(Bytes==Expected);
 return 0;
}
