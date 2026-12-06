#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "NXTTypes.h"
#include "NXTSocialSubsystem.generated.h"
class ANXTPlayerController;
struct FNXTInvitation
{
 FString Id,Kind; TWeakObjectPtr<ANXTPlayerController> From,To; double Deadline=0;
};
struct FNXTTradeOffer
{
 TArray<FString> Creatures;TMap<FString,int32> Items;int32 Money=0;
};
struct FNXTExchange
{
 FString Id;TWeakObjectPtr<ANXTPlayerController> A,B;
 FNXTTradeOffer Offers[2];bool Ready[2]={false,false},Confirmed[2]={false,false};int32 Revision=0;double Deadline=0;
};
struct FNXTDuelSession
{
 FString Id;TWeakObjectPtr<ANXTPlayerController> A,B;double Deadline=0;int32 Turn=0;
};
UCLASS()
class POKEMONNXTRUNTIME_API UNXTSocialSubsystem : public UTickableWorldSubsystem
{
 GENERATED_BODY()
public:
 int32 GetActiveTradeCount() const { return Exchanges.Num(); }
 int32 GetActiveDuelCount() const { return Duels.Num(); }
 int32 GetPendingInviteCount() const { return Invitations.Num(); }
 virtual void Tick(float DeltaTime) override;
 virtual TStatId GetStatId() const override;
 virtual bool IsTickable()const override;
 virtual void Deinitialize() override;
 void RegisterPlayer(ANXTPlayerController* PC);
 void RemovePlayer(ANXTPlayerController* PC);
 void SendChat(ANXTPlayerController* PC,const FString& Channel,const FString& Message);
 void RequestRoster(ANXTPlayerController* PC);
 void Invite(ANXTPlayerController* PC,const FString& Kind,const FString& Name);
 void Reply(ANXTPlayerController* PC,const FString& Id,bool Accept);
 void TradeAction(ANXTPlayerController* PC,const FString& Id,int32 Revision,const FString& Action,const FString& Arg,const FString& Digest);
 bool DuelAction(ANXTPlayerController* PC,const FString& Action,const FString& Arg);
 void ResendDuelView(ANXTPlayerController* PC);
 void Cancel(ANXTPlayerController* PC,const FString& Reason);
 void CancelTrade(ANXTPlayerController* PC,const FString& Reason);
private:
 TArray<TWeakObjectPtr<ANXTPlayerController>> Players;
 TMap<FString,FNXTInvitation> Invitations;
 TMap<FString,FNXTExchange> Exchanges;
 TMap<FString,FNXTDuelSession> Duels;
 TArray<FString> GeneralChat,TradeChat;
 TMap<FString,TArray<double>> ChatTimes;
 TMap<FString,double> InviteTimes;
 double NextSweep=0;
 bool Near(ANXTPlayerController* A,ANXTPlayerController* B)const;
 bool Valid(ANXTPlayerController* PC)const;
 void SendTrade(FNXTExchange& Exchange);
 FString Digest(const FNXTExchange& Exchange)const;
 bool CheckOffer(const FNXTProfile& Profile,const FNXTTradeOffer& Offer,FString& Error)const;
 bool BuildExchange(FNXTExchange& Exchange,FNXTProfile& A,FNXTProfile& B,FString& Error);
};
