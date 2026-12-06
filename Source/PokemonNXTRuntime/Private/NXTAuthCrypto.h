#pragma once
#include "CoreMinimal.h"

// Uses UE's bundled OpenSSL. No network or HTTP code lives in this module.
namespace NXTAuthCrypto
{
 constexpr int32 KdfIterations = 600000;
 bool RandomBytes(int32 Count, TArray<uint8>& Out);
 FString Hex(const TArray<uint8>& Bytes);
 bool Unhex(const FString& Hex, int32 ExpectedBytes, TArray<uint8>& Out);
 FString SHA256Hex(const FString& Text);
 bool GenerateHostKey(FString& PrivatePEM, FString& PublicPEM, FString& Fingerprint);
 bool PublicFingerprint(const FString& PEM, FString& Fingerprint);
 bool ValidateKeyPair(const FString& PrivatePEM, const FString& PublicPEM);
 bool Derive(const FString& Password, const FString& SaltHex, int32 Iterations, TArray<uint8>& Out);
 bool Proof(const TArray<uint8>& Verifier, const FString& User, const FString& SaltHex,
            const FString& NonceHex, TArray<uint8>& Out);
 bool Encrypt(const FString& PublicPEM, const TArray<uint8>& Plain, FString& Base64);
 bool Decrypt(const FString& PrivatePEM, const FString& Base64, TArray<uint8>& Plain);
 bool Equal(const TArray<uint8>& Left, const TArray<uint8>& Right);
 void Wipe(TArray<uint8>& Bytes);
}
