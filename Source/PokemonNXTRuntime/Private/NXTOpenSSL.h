#pragma once

// Unreal declares namespace UI, while OpenSSL declares the unrelated UI typedef.
// Rename only that OpenSSL token while parsing every OpenSSL header used here.
// UI_ST is still the same opaque struct ui_st; crypto ABI and calls are unchanged.
// Preserve the caller's macro state and do not let the alias escape this header.
THIRD_PARTY_INCLUDES_START
#pragma push_macro("UI")
#undef UI
#define UI UI_ST
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/rand.h>
#include <openssl/hmac.h>
#include <openssl/crypto.h>
#pragma pop_macro("UI")
THIRD_PARTY_INCLUDES_END
