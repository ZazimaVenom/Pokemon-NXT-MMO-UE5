#include "NXTAuthCrypto.h"
#include "Misc/Base64.h"
#include "Misc/ScopeExit.h"
#include "NXTOpenSSL.h"

namespace
{
 EVP_PKEY* ReadKey(const FString& PEM, bool bPrivate)
 {
  if (PEM.Len() < 32 || PEM.Len() > 8192) return nullptr;
  FTCHARToUTF8 Bytes(*PEM);
  BIO* B = BIO_new_mem_buf(Bytes.Get(), Bytes.Length());
  if (!B) return nullptr;
  EVP_PKEY* Key = bPrivate ? PEM_read_bio_PrivateKey(B, nullptr, nullptr, nullptr)
                          : PEM_read_bio_PUBKEY(B, nullptr, nullptr, nullptr);
  BIO_free(B);
  if (Key && (EVP_PKEY_base_id(Key) != EVP_PKEY_RSA || EVP_PKEY_bits(Key) < 3072 || EVP_PKEY_bits(Key) > 4096))
  { EVP_PKEY_free(Key); return nullptr; }
  return Key;
 }
 bool Digest(const uint8* Data, int32 Size, TArray<uint8>& Out)
 {
  Out.SetNumUninitialized(32); unsigned int Written = 0;
  if (EVP_Digest(Data, Size, Out.GetData(), &Written, EVP_sha256(), nullptr) != 1 || Written != 32)
  { Out.Reset(); return false; }
  return true;
 }
 bool FingerprintKey(EVP_PKEY* Key, FString& Out)
 {
  const int32 Size = i2d_PUBKEY(Key, nullptr);
  if (Size <= 0 || Size > 8192) return false;
  TArray<uint8> DER; DER.SetNumUninitialized(Size); unsigned char* Cursor = DER.GetData();
  if (i2d_PUBKEY(Key, &Cursor) != Size) return false;
  TArray<uint8> Hash; if (!Digest(DER.GetData(), DER.Num(), Hash)) return false;
  Out = NXTAuthCrypto::Hex(Hash); return true;
 }
 bool ConfigureOAEP(EVP_PKEY_CTX* Ctx)
 {
  return EVP_PKEY_CTX_set_rsa_padding(Ctx, RSA_PKCS1_OAEP_PADDING) > 0
      && EVP_PKEY_CTX_set_rsa_oaep_md(Ctx, EVP_sha256()) > 0
      && EVP_PKEY_CTX_set_rsa_mgf1_md(Ctx, EVP_sha256()) > 0;
 }
}
namespace NXTAuthCrypto
{
 bool RandomBytes(int32 Count, TArray<uint8>& Out)
 {
  if (Count <= 0 || Count > 1024) return false;
  Out.SetNumUninitialized(Count);
  if (RAND_bytes(Out.GetData(), Count) != 1) { Wipe(Out); return false; }
  return true;
 }
 FString Hex(const TArray<uint8>& Bytes) { return BytesToHex(Bytes.GetData(), Bytes.Num()).ToLower(); }
 bool Unhex(const FString& Text, int32 ExpectedBytes, TArray<uint8>& Out)
 {
  Out.Reset(); if (ExpectedBytes <= 0 || Text.Len() != ExpectedBytes * 2) return false;
  auto Digit = [](TCHAR C) -> int32
  { if (C >= '0' && C <= '9') return C - '0'; if (C >= 'a' && C <= 'f') return 10 + C - 'a'; if (C >= 'A' && C <= 'F') return 10 + C - 'A'; return -1; };
  Out.Reserve(ExpectedBytes);
  for (int32 I = 0; I < Text.Len(); I += 2)
  { const int32 A = Digit(Text[I]), B = Digit(Text[I+1]); if (A < 0 || B < 0) { Out.Reset(); return false; } Out.Add(uint8(A*16+B)); }
  return true;
 }
 FString SHA256Hex(const FString& Text)
 {
  FTCHARToUTF8 Bytes(*Text); TArray<uint8> Hash;
  return Digest(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length(), Hash) ? Hex(Hash) : FString();
 }
 bool GenerateHostKey(FString& PrivatePEM, FString& PublicPEM, FString& Fingerprint)
 {
  EVP_PKEY_CTX* Ctx = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr); if (!Ctx) return false;
  ON_SCOPE_EXIT { EVP_PKEY_CTX_free(Ctx); };
  EVP_PKEY* Key = nullptr;
  if (EVP_PKEY_keygen_init(Ctx) <= 0 || EVP_PKEY_CTX_set_rsa_keygen_bits(Ctx, 3072) <= 0 || EVP_PKEY_keygen(Ctx, &Key) <= 0) return false;
  ON_SCOPE_EXIT { EVP_PKEY_free(Key); };
  BIO* Private = BIO_new(BIO_s_mem()); BIO* Public = BIO_new(BIO_s_mem());
  ON_SCOPE_EXIT { BIO_free(Private); BIO_free(Public); };
  if (!Private || !Public || PEM_write_bio_PrivateKey(Private, Key, nullptr, nullptr, 0, nullptr, nullptr) != 1 || PEM_write_bio_PUBKEY(Public, Key) != 1) return false;
  char* PrivateData = nullptr; char* PublicData = nullptr;
  const long PrivateSize = BIO_get_mem_data(Private, &PrivateData), PublicSize = BIO_get_mem_data(Public, &PublicData);
  if (PrivateSize <= 0 || PublicSize <= 0 || PrivateSize > 8192 || PublicSize > 8192) return false;
  FUTF8ToTCHAR PrivateText(PrivateData,int32(PrivateSize)), PublicText(PublicData,int32(PublicSize));
  PrivatePEM = FString(PrivateText.Length(),PrivateText.Get());
  PublicPEM = FString(PublicText.Length(),PublicText.Get());
  return FingerprintKey(Key, Fingerprint);
 }
 bool PublicFingerprint(const FString& PEM, FString& Fingerprint)
 {
  EVP_PKEY* Key = ReadKey(PEM, false); if (!Key) return false;
  ON_SCOPE_EXIT { EVP_PKEY_free(Key); };
  return FingerprintKey(Key, Fingerprint);
 }
 bool ValidateKeyPair(const FString& PrivatePEM, const FString& PublicPEM)
 {
  EVP_PKEY* Key = ReadKey(PrivatePEM, true); if (!Key) return false;
  ON_SCOPE_EXIT { EVP_PKEY_free(Key); };
  FString A, B; return FingerprintKey(Key,A) && PublicFingerprint(PublicPEM,B) && A.Equals(B, ESearchCase::CaseSensitive);
 }
 bool Derive(const FString& Password, const FString& SaltHex, int32 Iterations, TArray<uint8>& Out)
 {
  if (Password.Len() < 10 || Password.Len() > 128 || Iterations != KdfIterations) return false;
  TArray<uint8> Salt; if (!Unhex(SaltHex,32,Salt)) return false;
  FTCHARToUTF8 Bytes(*Password); Out.SetNumUninitialized(32);
  if (PKCS5_PBKDF2_HMAC(Bytes.Get(), Bytes.Length(), Salt.GetData(), Salt.Num(), Iterations, EVP_sha256(), Out.Num(), Out.GetData()) != 1)
  { Wipe(Out); return false; }
  return true;
 }
 bool Proof(const TArray<uint8>& Verifier, const FString& User, const FString& SaltHex, const FString& NonceHex, TArray<uint8>& Out)
 {
  if (Verifier.Num() != 32) return false;
  const FString Message = TEXT("PokemonNXT/login/v1\n") + User + TEXT("\n") + SaltHex + TEXT("\n") + NonceHex;
  FTCHARToUTF8 Bytes(*Message); unsigned int Length = 0; Out.SetNumUninitialized(32);
  if (!HMAC(EVP_sha256(), Verifier.GetData(), Verifier.Num(), reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length(), Out.GetData(), &Length) || Length != 32)
  { Wipe(Out); return false; } return true;
 }
 bool Encrypt(const FString& PublicPEM, const TArray<uint8>& Plain, FString& Base64)
 {
  if (Plain.Num() != 98) return false;
  EVP_PKEY* Key = ReadKey(PublicPEM, false); if (!Key) return false;
  ON_SCOPE_EXIT { EVP_PKEY_free(Key); };
  EVP_PKEY_CTX* Ctx = EVP_PKEY_CTX_new(Key,nullptr); if (!Ctx) return false;
  ON_SCOPE_EXIT { EVP_PKEY_CTX_free(Ctx); };
  if (EVP_PKEY_encrypt_init(Ctx) <= 0 || !ConfigureOAEP(Ctx)) return false;
  size_t Length = 0;
  if (EVP_PKEY_encrypt(Ctx,nullptr,&Length,Plain.GetData(),Plain.Num()) <= 0 || Length > 512) return false;
  TArray<uint8> Cipher; Cipher.SetNumUninitialized(int32(Length));
  if (EVP_PKEY_encrypt(Ctx,Cipher.GetData(),&Length,Plain.GetData(),Plain.Num()) <= 0) return false;
  Cipher.SetNum(int32(Length)); Base64 = FBase64::Encode(Cipher); return true;
 }
 bool Decrypt(const FString& PrivatePEM, const FString& Base64, TArray<uint8>& Plain)
 {
  if (Base64.Len() > 700) return false;
  TArray<uint8> Cipher;
  if (!FBase64::Decode(Base64,Cipher) || (Cipher.Num() != 384 && Cipher.Num() != 512)) return false;
  EVP_PKEY* Key = ReadKey(PrivatePEM,true); if (!Key) return false;
  ON_SCOPE_EXIT { EVP_PKEY_free(Key); };
  EVP_PKEY_CTX* Ctx = EVP_PKEY_CTX_new(Key,nullptr); if (!Ctx) return false;
  ON_SCOPE_EXIT { EVP_PKEY_CTX_free(Ctx); };
  if (EVP_PKEY_decrypt_init(Ctx) <= 0 || !ConfigureOAEP(Ctx)) return false;
  size_t Length = 0;
  if (EVP_PKEY_decrypt(Ctx,nullptr,&Length,Cipher.GetData(),Cipher.Num()) <= 0 || Length > 512) return false;
  Plain.SetNumUninitialized(int32(Length));
  if (EVP_PKEY_decrypt(Ctx,Plain.GetData(),&Length,Cipher.GetData(),Cipher.Num()) <= 0 || Length != 98)
  { Wipe(Plain); return false; }
  Plain.SetNum(int32(Length)); return true;
 }
 bool Equal(const TArray<uint8>& Left, const TArray<uint8>& Right)
 { return Left.Num() == Right.Num() && Left.Num() > 0 && CRYPTO_memcmp(Left.GetData(),Right.GetData(),Left.Num()) == 0; }
 void Wipe(TArray<uint8>& Bytes)
 { if (Bytes.Num()) OPENSSL_cleanse(Bytes.GetData(),Bytes.Num()); Bytes.Reset(); }
}
