#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "NXTTypes.h"
#include "NXTAudioTimeline.h"
#include "NXTAudioSubsystem.generated.h"
class UAudioComponent;
class USoundBase;
class FJsonObject;

// Local presentation preferences only. Never sent to a host or written to an
// account SaveGame. Project Settings provide the defaults for a fresh client.
USTRUCT(BlueprintType)
struct POKEMONNXTRUNTIME_API FNXTLocalAudioPreferences
{
 GENERATED_BODY()
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT|Audio") float Master=.8f;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT|Audio") float Music=.65f;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT|Audio") float Effects=.8f;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT|Audio") float Cries=.85f;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT|Audio") bool bMuted=false;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT|Audio") bool bMuteUnfocused=true;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT|Audio") bool bLowHP=true;
 UPROPERTY(BlueprintReadOnly,Category="Pokemon NXT|Audio") bool bChat=true;
};

/** Client-local native audio using the same published map/cry catalog as NXT.
 * No shared USoundWave properties are mutated to obtain looping. */
UCLASS()
class POKEMONNXTRUNTIME_API UNXTAudioSubsystem : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void PlayTitle();
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void SetSurf(bool bSurf,const FString& MapId);
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void PlayMap(const FString& MapId);
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void BeginBattle(const FString& Kind,const FString& MapId);
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void EndBattle(bool bWon,const FString& MapId);
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void EndBattleResult(const FString& Result,const FString& MapId);
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void PlayCue(const FString& Cue,const FString& MapId);
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void PlayCry(const FString& SpeciesId);
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void PlayBattleView(const FNXTBattleView& View,const FString& MapId);
 UFUNCTION(BlueprintCallable,Category="Pokemon NXT|Audio") void Stop();
 const FNXTLocalAudioPreferences& GetPreferences() const { return Preferences; }
 // Preferences take effect immediately, even when local persistence fails.
 bool SetPreferences(const FNXTLocalAudioPreferences& Value,FString& Error);
 bool ResetPreferences(FString& Error);
 const FString& GetPreferenceMessage() const { return PreferenceMessage; }
private:
 FNXTLocalAudioPreferences Preferences;
 FString PreferenceMessage;
 static FNXTLocalAudioPreferences DefaultPreferences();
 void LoadPreferences();
 bool SavePreferences(FString& Error);
 TSharedPtr<FJsonObject> Catalog;
 UPROPERTY() TObjectPtr<UAudioComponent> Music;
 UPROPERTY() TObjectPtr<UAudioComponent> LowHP;
 FString CurrentClip;
 FString CurrentMapClip;
 FString CurrentMapId;
 FString BattleKind;
 struct FVoice {TWeakObjectPtr<UAudioComponent> Component;double Started=0,NoteOff=-1,Release=.01,Gain=1;bool bCry=false,bBattle=false,bMove=false,bInspection=false,bFanfare=false;};
 struct FQueued {FNXTBattleAudioEvent Event;double At=0,Expires=0;};
 struct FScheduled {NXTAudioTimeline::Sound Sound;double At=0,Expires=0;};
 TArray<FVoice> Voices;
 TArray<FQueued> Queue;
 TArray<FScheduled> Scheduled;
 NXTAudioTimeline::Catalog TimingCatalog;
 FTSTicker::FDelegateHandle AudioTickHandle;
 FString LastBattleId,LastBattleResult,YouSpecies,OpponentSpecies;
 int32 LastBattleRevision=-1;
 TSet<int32> SeenEvents;
 bool bLowHPWanted=false;
 double NextLowHP=0;
 float LowHPLoopStart=0;
 bool TickAudio(float DeltaSeconds);
 void CancelBattleAudio();
 void DispatchEvent(const FNXTBattleAudioEvent& Event,double Now,double Expires);
 void StartVoice(const NXTAudioTimeline::Sound& Sound,bool bBattle,bool bMove,bool bInspection=false);
 FString CryClip(const FString& SpeciesId,bool bReverse=false) const;
 float ChannelVolume(bool bCry) const;
 float MusicVolume() const;
 float LoopStart = 0;
 bool bLoopMusic = false;
 bool bBattleMusic = false;
 bool bSurfing = false;
 bool bRestoreMapAfterMusic = false;
 int32 Generation = 0;
 UFUNCTION() void MusicFinished();
 USoundBase* Resolve(const FString& ClipId) const;
 FString ResolveCue(const FString& Cue,const FString& MapId) const;
 bool PlayMusic(const FString& ClipId,bool bForceOnce=false);
 void RefreshMapChoice(const FString& MapId);
 void StopMusic();
 float Volume() const;
 bool CanPlay() const;
};
