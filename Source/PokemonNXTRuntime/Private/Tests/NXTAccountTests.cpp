#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NXTAuthCrypto.h"
#include "NXTAccountStore.h"
#include "NXTAccountSave.h"
#include "NXTAccountLimits.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTAuthVectors,"PokemonNXT.Accounts.CryptoVectors",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTAuthVectors::RunTest(const FString& Parameters)
{
 const FString Salt=TEXT("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
 const FString Nonce=TEXT("202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f");
 TArray<uint8> Key,Proof,Other;
 TestTrue(TEXT("PBKDF2-SHA256 derives"),NXTAuthCrypto::Derive(TEXT("NXT Test Password 42"),Salt,600000,Key));
 TestEqual(TEXT("Independent Python/OpenSSL PBKDF2 vector"),NXTAuthCrypto::Hex(Key),FString(TEXT("d692d48a633606f9069a5c7681c6f4b7901894f39ea3ea7d333227bb194d8d2b")));
 TestTrue(TEXT("Login HMAC derives"),NXTAuthCrypto::Proof(Key,TEXT("trainer_one"),Salt,Nonce,Proof));
 TestEqual(TEXT("Independent HMAC-SHA256 vector"),NXTAuthCrypto::Hex(Proof),FString(TEXT("5d4765fb1f659547db25c843a952e3ba2deb591439ce3a76cd100bbbea298213")));
 NXTAuthCrypto::Proof(Key,TEXT("trainer_two"),Salt,Nonce,Other);
 TestFalse(TEXT("Proof is bound to account"),NXTAuthCrypto::Equal(Proof,Other));
 NXTAuthCrypto::Proof(Key,TEXT("trainer_one"),Salt,FString::ChrN(64,'0'),Other);
 TestFalse(TEXT("Proof is bound to nonce"),NXTAuthCrypto::Equal(Proof,Other));
 TestFalse(TEXT("Short passwords rejected"),NXTAuthCrypto::Derive(TEXT("short"),Salt,600000,Other));
 TestFalse(TEXT("Host cannot downgrade KDF"),NXTAuthCrypto::Derive(TEXT("NXT Test Password 42"),Salt,1000,Other));
 NXTAuthCrypto::Wipe(Key); NXTAuthCrypto::Wipe(Proof); NXTAuthCrypto::Wipe(Other); return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTAuthEnvelope,"PokemonNXT.Accounts.OAEPEnvelope",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTAuthEnvelope::RunTest(const FString& Parameters)
{
 FString Private,Public,Pin,ComputedPin,Cipher;
 TestTrue(TEXT("Host RSA3072 key generation"),NXTAuthCrypto::GenerateHostKey(Private,Public,Pin));
 TestTrue(TEXT("Keypair consistency"),NXTAuthCrypto::ValidateKeyPair(Private,Public));
 TestTrue(TEXT("SPKI fingerprint parses"),NXTAuthCrypto::PublicFingerprint(Public,ComputedPin));
 TestEqual(TEXT("Stable fingerprint"),Pin,ComputedPin);
 TArray<uint8> Plain,Decoded; Plain.SetNumZeroed(98); Plain[0]=1; Plain[1]=1;
 TestTrue(TEXT("RSA OAEP SHA256 envelope encrypts"),NXTAuthCrypto::Encrypt(Public,Plain,Cipher));
 TestTrue(TEXT("Host decrypts envelope"),NXTAuthCrypto::Decrypt(Private,Cipher,Decoded));
 TestTrue(TEXT("Byte exact envelope round trip"),NXTAuthCrypto::Equal(Plain,Decoded));
 Cipher[20] = Cipher[20]=='A' ? 'B' : 'A';
 TestFalse(TEXT("Tampered ciphertext rejected"),NXTAuthCrypto::Decrypt(Private,Cipher,Decoded));
 Plain.SetNum(99); TestFalse(TEXT("Unexpected envelope length rejected"),NXTAuthCrypto::Encrypt(Public,Plain,Cipher));
 NXTAuthCrypto::Wipe(Plain); NXTAuthCrypto::Wipe(Decoded); return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTAutoAuthChallenge,"PokemonNXT.Accounts.AutomaticHostChallenge",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTAutoAuthChallenge::RunTest(const FString& Parameters)
{
 FNXTAuthChallenge Challenge;
 FString Private,Error;
 if(!TestTrue(TEXT("Generate automatic host account key"),NXTAuthCrypto::GenerateHostKey(Private,Challenge.PublicKeyPEM,Challenge.Fingerprint)))return false;
 Challenge.User=TEXT("trainer_1");
 Challenge.SaltHex=TEXT("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
 Challenge.NonceHex=TEXT("202122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f");
 TestTrue(TEXT("Host-and-play needs no manually supplied fingerprint"),UNXTAccountStore::ValidateAuthChallenge(Challenge,FString(),Error));
 TestTrue(TEXT("Optional matching legacy pin still works"),UNXTAccountStore::ValidateAuthChallenge(Challenge,Challenge.Fingerprint,Error));
 TestFalse(TEXT("Optional wrong legacy pin is rejected"),UNXTAccountStore::ValidateAuthChallenge(Challenge,FString::ChrN(64,'0'),Error));
 const FString Fingerprint=Challenge.Fingerprint;
 Challenge.Fingerprint=FString::ChrN(64,'0');
 TestFalse(TEXT("Challenge key and declared identity must agree"),UNXTAccountStore::ValidateAuthChallenge(Challenge,FString(),Error));
 Challenge.Fingerprint=Fingerprint;
 Challenge.Iterations=1000;
 TestFalse(TEXT("Automatic exchange cannot downgrade password hashing"),UNXTAccountStore::ValidateAuthChallenge(Challenge,FString(),Error));
 Challenge.Iterations=NXTAuthCrypto::KdfIterations;
 Challenge.NonceHex=TEXT("00");
 TestFalse(TEXT("Automatic exchange rejects malformed nonce"),UNXTAccountStore::ValidateAuthChallenge(Challenge,FString(),Error));
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNXTAccountBounds,"PokemonNXT.Accounts.SaveBounds",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FNXTAccountBounds::RunTest(const FString& Parameters)
{
 FString User,Error;
 TestTrue(TEXT("Username normalizes"),UNXTAccountStore::CanonicalizeUsername(TEXT(" Trainer_1 "),User));
 TestEqual(TEXT("Canonical identity"),User,FString(TEXT("trainer_1")));
 TestFalse(TEXT("Path traversal rejected"),UNXTAccountStore::CanonicalizeUsername(TEXT("../account"),User));
 TestFalse(TEXT("Bot namespace reserved"),UNXTAccountStore::CanonicalizeUsername(TEXT("NXTBot0001"),User));
 FNXTProfile Profile; Profile.DisplayName=TEXT("trainer_1");
 TestTrue(TEXT("New profile supported"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Appearance=TEXT("leaf"); TestTrue(TEXT("Leaf trainer appearance supported"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Appearance=TEXT("../../untrusted"); TestFalse(TEXT("Unrecognized trainer appearance rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Appearance=TEXT("red");
 Profile.Party.SetNum(7); TestFalse(TEXT("Party overflow rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Party.Reset(); Profile.Bag.Add(TEXT("pokeball"),1000);
 TestFalse(TEXT("Oversized item stack rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Bag.Reset(); FNXTCreature C; C.Id=TEXT("test_creature_1"); C.IVs.Add(32); Profile.Party.Add(C);
 TestFalse(TEXT("Invalid IV rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Party.Reset(); Profile.ReturnMaps.Add(TEXT("kanto_3_0"));
 TestFalse(TEXT("Mismatched return stack rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.ReturnMaps.Reset(); Profile.CompetitiveRating=10001;
 TestFalse(TEXT("Rating above rules limit rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.CompetitiveRating=0; Profile.CompetitiveWins=MAX_int32;
 TestTrue(TEXT("Saturated record counters supported"),UNXTAccountStore::ValidateProfile(Profile,Error));
 for (int32 I=0;I<32768;++I) Profile.Flags.Add(FString::Printf(TEXT("sourceflag:%d"),I));
 TestTrue(TEXT("Full finite story and variety flag capacity supported"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Flags.Add(TEXT("sourceflag:32768"));
 TestFalse(TEXT("Flag count above finite capacity rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Flags.Reset(); Profile.Flags.Add(FString::ChrN(129,TCHAR('x')));
 TestFalse(TEXT("Individual flag string remains bounded"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.Flags.Reset();
 for (int32 I=0;I<4096;++I) Profile.FieldCounters.Add(FString::Printf(TEXT("counter:%d"),I),1000000000);
 TestTrue(TEXT("Full finite trainer and field counter capacity supported"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.FieldCounters.Add(TEXT("counter:4096"),0);
 TestFalse(TEXT("Counter count above finite capacity rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.FieldCounters.Reset(); Profile.FieldCounters.Add(TEXT("wins:test_trainer"),1000000001);
 TestFalse(TEXT("Counter values remain bounded"),UNXTAccountStore::ValidateProfile(Profile,Error));
 Profile.FieldCounters.Reset();
 Profile.HeldReserve.Add(TEXT("other:123"),1);
 TestFalse(TEXT("Unknown held-item source rejected"),UNXTAccountStore::ValidateProfile(Profile,Error));
 FNXTModeration Moderation;Moderation.bBanned=true;Moderation.BanUntil=2000000000;Moderation.BanReason=TEXT("Reviewed host decision");Moderation.bLocked=true;Moderation.bFrozen=true;Moderation.bTradeBlocked=true;
 TestTrue(TEXT("Independent bounded moderation controls supported"),UNXTAccountStore::ValidateModeration(Moderation,Error));
 Moderation.BanUntil=-1;TestFalse(TEXT("Negative ban expiration rejected"),UNXTAccountStore::ValidateModeration(Moderation,Error));Moderation.BanUntil=2000000000;
 Moderation.BanReason=FString::ChrN(241,TCHAR('x'));TestFalse(TEXT("Oversized moderation reason rejected"),UNXTAccountStore::ValidateModeration(Moderation,Error));Moderation.BanReason=TEXT("Reviewed host decision");
 auto* Account=NewObject<UNXTAccountSave>();Account->CanonicalUser=TEXT("trainer_1");Account->Generation=2;Account->Moderation=Moderation;
 FNXTAdminEvent Event;Event.UnixSeconds=1900000000;Event.Generation=2;Event.Command=TEXT("warn");Event.Detail=TEXT("A bounded warning with no credentials.");
 Account->Warnings.Add(Event);Account->AdminEvents.Add(Event);Account->TradeEvents.Add(Event);
 TArray<uint8> Saved;
 TestTrue(TEXT("Host account controls serialize through native SaveGame"),UGameplayStatics::SaveGameToMemory(Account,Saved));
 TestTrue(TEXT("Small account remains within configured serialization bound"),Saved.Num()<NXTAccountLimits::AccountBytes);
 auto* Restored=Cast<UNXTAccountSave>(UGameplayStatics::LoadGameFromMemory(Saved));
 TestNotNull(TEXT("Native account SaveGame round trip"),Restored);
 if(Restored)
 {
  TestTrue(TEXT("Ban, lock, freeze and trade restrictions all survive"),Restored->Moderation.bBanned&&Restored->Moderation.bLocked&&Restored->Moderation.bFrozen&&Restored->Moderation.bTradeBlocked);
  TestEqual(TEXT("Timed ban survives"),Restored->Moderation.BanUntil,int64(2000000000));
  TestEqual(TEXT("Warning ring survives"),Restored->Warnings.Num(),1);
  TestEqual(TEXT("Administrative ring survives"),Restored->AdminEvents.Num(),1);
  TestEqual(TEXT("Trade ring survives"),Restored->TradeEvents.Num(),1);
 }
 return true;
}
#endif
