#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "NXTAuthPolicy.h"
#include "NXTAuthGate.generated.h"

class APlayerController;

/** Native content compatibility and server-derived per-network sign-in limits. */
UCLASS()
class POKEMONNXTRUNTIME_API UNXTAuthGate final : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 const FString& GetContentFingerprint()const{return ContentFingerprint;}
 bool IsReady()const{return ContentFingerprint.Len()==64;}
 bool CheckContent(int32 Protocol,const FString& Fingerprint,FString& Error)const;
 bool AllowAttempt(APlayerController* Controller,FString& Error);
 // Reads only four compiled-in runtime data filenames, with bounded streaming.
 static bool ComputeContentFingerprint(const FString& DataDirectory,FString& Fingerprint,FString& Error);
private:
 FString ContentFingerprint,ContentError;
 NXTAuthPolicy::PeerLimiter Limiter;
};
