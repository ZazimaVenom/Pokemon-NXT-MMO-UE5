#include "NXTAudioSubsystem.h"
#include "NXTWorldData.h"
#include "NXTSettings.h"
#include "NXTLocalAudioRules.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Dom/JsonObject.h"
#include "Sound/SoundEffectSource.h"
#include "SourceEffects/SourceEffectPanner.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Serialization/Archive.h"
#include "Framework/Application/SlateApplication.h"

namespace
{
 FString AudioPreferencePath(){return FPaths::ProjectSavedDir()/TEXT("Config/PokemonNXTClientAudio.json");}
 constexpr int64 MaxAudioPreferenceBytes=4096;
 bool ReadAudioPreferences(const FString& Path,FString& Text)
 {
  TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path));
  if(!Reader||Reader->TotalSize()<2||Reader->TotalSize()>MaxAudioPreferenceBytes)return false;
  const int32 Count=static_cast<int32>(Reader->TotalSize());TArray<uint8> Bytes;Bytes.SetNumUninitialized(Count);
  Reader->Serialize(Bytes.GetData(),Count);if(Reader->IsError())return false;
  FUTF8ToTCHAR Decoded(reinterpret_cast<const char*>(Bytes.GetData()),Count);Text=FString(Decoded.Length(),Decoded.Get());return true;
 }
}

FNXTLocalAudioPreferences UNXTAudioSubsystem::DefaultPreferences()
{
 const auto* S=GetDefault<UNXTSettings>();FNXTLocalAudioPreferences Value;
 Value.Master=NXTLocalAudioRules::Level(S->MasterVolume,.8f);Value.Music=NXTLocalAudioRules::Level(S->MusicVolume,.65f);
 Value.Effects=NXTLocalAudioRules::Level(S->EffectsVolume,.8f);Value.Cries=NXTLocalAudioRules::Level(S->CryVolume,.85f);
 Value.bLowHP=S->bLowHPAudio;Value.bMuted=S->bAudioMuted;Value.bMuteUnfocused=S->bMuteAudioUnfocused;Value.bChat=S->bChatAudio;return Value;
}
void UNXTAudioSubsystem::LoadPreferences()
{
 Preferences=DefaultPreferences();PreferenceMessage=TEXT("Using the game's default sound mix.");
 if(IsRunningDedicatedServer())return;
 const FString Path=AudioPreferencePath();const int64 Bytes=IFileManager::Get().FileSize(*Path);
 if(Bytes<0)return;
 TSharedPtr<FJsonObject> Object;FString Text;
 if(Bytes<2||Bytes>MaxAudioPreferenceBytes||!ReadAudioPreferences(Path,Text)
  ||!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Object)||!Object||Object->Values.Num()!=9)
 {PreferenceMessage=TEXT("Saved sound preferences could not be read. Defaults are active; use Apply to replace them.");return;}
 FNXTLocalAudioPreferences Value=Preferences;double Schema=0,Master=0,MusicLevel=0,Effects=0,Cries=0;
 const bool Valid=Object->TryGetNumberField(TEXT("schema"),Schema)&&Schema==1
  &&Object->TryGetNumberField(TEXT("master"),Master)&&Object->TryGetNumberField(TEXT("music"),MusicLevel)
  &&Object->TryGetNumberField(TEXT("effects"),Effects)&&Object->TryGetNumberField(TEXT("cries"),Cries)
  &&Object->TryGetBoolField(TEXT("muted"),Value.bMuted)&&Object->TryGetBoolField(TEXT("muteUnfocused"),Value.bMuteUnfocused)
  &&Object->TryGetBoolField(TEXT("lowHp"),Value.bLowHP)&&Object->TryGetBoolField(TEXT("chat"),Value.bChat)
  &&FMath::IsFinite(Master)&&Master>=0&&Master<=1&&FMath::IsFinite(MusicLevel)&&MusicLevel>=0&&MusicLevel<=1
  &&FMath::IsFinite(Effects)&&Effects>=0&&Effects<=1&&FMath::IsFinite(Cries)&&Cries>=0&&Cries<=1;
 if(!Valid){PreferenceMessage=TEXT("Saved sound preferences are invalid. Defaults are active; use Apply to replace them.");return;}
 Value.Master=Master;Value.Music=MusicLevel;Value.Effects=Effects;Value.Cries=Cries;Preferences=Value;
 PreferenceMessage=TEXT("Sound preferences are saved on this PC.");
}
bool UNXTAudioSubsystem::SavePreferences(FString& Error)
{
 Error.Reset();if(IsRunningDedicatedServer()){Error=TEXT("Sound preferences belong to a local game client.");return false;}
 const FString Path=AudioPreferencePath(),Temp=Path+TEXT(".tmp");
 auto Object=MakeShared<FJsonObject>();Object->SetNumberField(TEXT("schema"),1);
 Object->SetNumberField(TEXT("master"),Preferences.Master);Object->SetNumberField(TEXT("music"),Preferences.Music);
 Object->SetNumberField(TEXT("effects"),Preferences.Effects);Object->SetNumberField(TEXT("cries"),Preferences.Cries);
 Object->SetBoolField(TEXT("muted"),Preferences.bMuted);Object->SetBoolField(TEXT("muteUnfocused"),Preferences.bMuteUnfocused);
 Object->SetBoolField(TEXT("lowHp"),Preferences.bLowHP);Object->SetBoolField(TEXT("chat"),Preferences.bChat);
 FString Text,Readback;
 const bool Saved=FJsonSerializer::Serialize(Object,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text))
  &&Text.Len()<MaxAudioPreferenceBytes&&IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true)
  &&FFileHelper::SaveStringToFile(Text,*Temp,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)
  &&IFileManager::Get().Move(*Path,*Temp,true,true)
  &&ReadAudioPreferences(Path,Readback)&&Readback==Text;
 if(!Saved){IFileManager::Get().Delete(*Temp,false,true);Error=TEXT("This mix is active for this session, but sound preferences could not be saved on this PC.");return false;}
 return true;
}
bool UNXTAudioSubsystem::SetPreferences(const FNXTLocalAudioPreferences& Value,FString& Error)
{
 const auto Defaults=DefaultPreferences();Preferences=Value;
 Preferences.Master=NXTLocalAudioRules::Level(Value.Master,Defaults.Master);Preferences.Music=NXTLocalAudioRules::Level(Value.Music,Defaults.Music);
 Preferences.Effects=NXTLocalAudioRules::Level(Value.Effects,Defaults.Effects);Preferences.Cries=NXTLocalAudioRules::Level(Value.Cries,Defaults.Cries);
 TickAudio(0);const bool Saved=SavePreferences(Error);PreferenceMessage=Saved?TEXT("Sound preferences are saved on this PC."):Error;return Saved;
}
bool UNXTAudioSubsystem::ResetPreferences(FString& Error){return SetPreferences(DefaultPreferences(),Error);}

void UNXTAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);
 LoadPreferences();
 Catalog=UNXTWorldData::LoadData(TEXT("audio_catalog.json"));
 const TSharedPtr<FJsonObject>* Values=nullptr;
 if(Catalog&&Catalog->TryGetObjectField(TEXT("clips"),Values))for(const auto& Pair:(*Values)->Values){const auto Definition=Pair.Value->AsObject();double Duration=1;if(Definition)Definition->TryGetNumberField(TEXT("duration"),Duration);TimingCatalog.Durations[TCHAR_TO_UTF8(*Pair.Key)]=Duration>0?Duration:1;}
 if(Catalog&&Catalog->TryGetObjectField(TEXT("cries"),Values))for(const auto& Pair:(*Values)->Values)TimingCatalog.Cries[TCHAR_TO_UTF8(*Pair.Key)]=TCHAR_TO_UTF8(*Pair.Value->AsString());
 if(Catalog&&Catalog->TryGetObjectField(TEXT("reverseCries"),Values))for(const auto& Pair:(*Values)->Values)TimingCatalog.ReverseCries[TCHAR_TO_UTF8(*Pair.Key)]=TCHAR_TO_UTF8(*Pair.Value->AsString());
 AudioTickHandle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this,&UNXTAudioSubsystem::TickAudio));
}
void UNXTAudioSubsystem::Deinitialize()
{
 FTSTicker::GetCoreTicker().RemoveTicker(AudioTickHandle);Stop();TimingCatalog={};Catalog.Reset();Super::Deinitialize();
}
bool UNXTAudioSubsystem::CanPlay() const
{
 return Catalog.IsValid() && GetWorld() && GetWorld()->GetNetMode()!=NM_DedicatedServer;
}
float UNXTAudioSubsystem::Volume() const
{
 const bool Foreground=!FSlateApplication::IsInitialized()||FSlateApplication::Get().IsActive();
 return NXTLocalAudioRules::MasterGain(Preferences.Master,Preferences.bMuted,Preferences.bMuteUnfocused,Foreground);
}
USoundBase* UNXTAudioSubsystem::Resolve(const FString& ClipId) const
{
 const TSharedPtr<FJsonObject>* Clips=nullptr;
 const TSharedPtr<FJsonObject>* Definition=nullptr;
 FString Relative;
 if(!Catalog.IsValid() || !Catalog->TryGetObjectField(TEXT("clips"),Clips) || !(*Clips)->TryGetObjectField(ClipId,Definition) || !(*Definition)->TryGetStringField(TEXT("path"),Relative)) return nullptr;
 return LoadObject<USoundBase>(nullptr,*UNXTWorldData::AssetPath(Relative));
}
FString UNXTAudioSubsystem::ResolveCue(const FString& Cue,const FString& MapId) const
{
 const TSharedPtr<FJsonObject>* Cues=nullptr;const TSharedPtr<FJsonObject>* Region=nullptr;FString Clip;
 const FString Source=MapId.StartsWith(TEXT("johto"))?TEXT("johto"):TEXT("kanto");
 if(Catalog&&Catalog->TryGetObjectField(TEXT("cues"),Cues)&&(*Cues)->TryGetObjectField(Source,Region))(*Region)->TryGetStringField(Cue,Clip);
 return Clip;
}
void UNXTAudioSubsystem::StopMusic()
{
 ++Generation;bLoopMusic=false;bRestoreMapAfterMusic=false;CurrentClip.Empty();
 if(IsValid(Music)){Music->OnAudioFinished.RemoveAll(this);Music->Stop();Music->DestroyComponent();}
 Music=nullptr;
}
void UNXTAudioSubsystem::Stop()
{
 StopMusic();CancelBattleAudio();bBattleMusic=false;bSurfing=false;BattleKind.Empty();CurrentMapClip.Empty();CurrentMapId.Empty();LastBattleId.Empty();LastBattleResult.Empty();LastBattleRevision=-1;
 for(auto& Voice:Voices)if(Voice.Component.IsValid()){Voice.Component->Stop();Voice.Component->DestroyComponent();}Voices.Empty();
}
void UNXTAudioSubsystem::RefreshMapChoice(const FString& MapId)
{
 if(!CurrentMapId.IsEmpty()&&CurrentMapId.StartsWith(TEXT("johto"))!=MapId.StartsWith(TEXT("johto")))CurrentMapClip.Empty();
 CurrentMapId=MapId;
 const TSharedPtr<FJsonObject>* Modes=nullptr;FString Mode;
 if(Catalog&&Catalog->TryGetObjectField(TEXT("mapModes"),Modes))(*Modes)->TryGetStringField(MapId,Mode);
 if(Mode==TEXT("inherit")){if(CurrentMapClip.IsEmpty())CurrentMapClip=ResolveCue(TEXT("region_default"),MapId);return;}
 CurrentMapClip.Empty();if(Mode==TEXT("silence"))return;
 const TSharedPtr<FJsonObject>* Mapping=nullptr;
 if(Catalog&&Catalog->TryGetObjectField(TEXT("mapMusic"),Mapping))(*Mapping)->TryGetStringField(MapId,CurrentMapClip);
}
bool UNXTAudioSubsystem::PlayMusic(const FString& ClipId,bool bForceOnce)
{
 if(!CanPlay())return false;
 if(!bForceOnce&&ClipId==CurrentClip&&IsValid(Music)){Music->SetVolumeMultiplier(MusicVolume());return true;}
 StopMusic();USoundBase* Sound=Resolve(ClipId);if(!Sound)return false;
 const TSharedPtr<FJsonObject>* Clips=nullptr;const TSharedPtr<FJsonObject>* Definition=nullptr;
 if(!Catalog->TryGetObjectField(TEXT("clips"),Clips)||!(*Clips)->TryGetObjectField(ClipId,Definition))return false;
 double Start=0;(*Definition)->TryGetNumberField(TEXT("loopStart"),Start);LoopStart=FMath::Max(0.f,static_cast<float>(Start));
 (*Definition)->TryGetBoolField(TEXT("loop"),bLoopMusic);if(bForceOnce)bLoopMusic=false;
 Music=UGameplayStatics::CreateSound2D(this,Sound,MusicVolume(),1.f,0.f,nullptr,true,false);
 if(!IsValid(Music))return false;
 CurrentClip=ClipId;Music->OnAudioFinished.AddDynamic(this,&UNXTAudioSubsystem::MusicFinished);Music->Play();return true;
}
void UNXTAudioSubsystem::PlayTitle()
{
 if(!CanPlay())return;CancelBattleAudio();LastBattleId.Empty();LastBattleResult.Empty();LastBattleRevision=-1;bBattleMusic=false;bSurfing=false;BattleKind.Empty();CurrentMapId.Empty();CurrentMapClip.Empty();
 PlayMusic(ResolveCue(TEXT("title"),TEXT("kanto")));
}
void UNXTAudioSubsystem::SetSurf(bool bSurf,const FString& MapId)
{
 bSurfing=bSurf;PlayMap(MapId);
}
void UNXTAudioSubsystem::PlayMap(const FString& MapId)
{
 if(!CanPlay())return;RefreshMapChoice(MapId);
 // Pawn replication and map transitions must never restart overworld music
 // while a battle or its one-shot result fanfare owns the music channel.
 if(bBattleMusic||bRestoreMapAfterMusic)return;
 const FString Desired=bSurfing?ResolveCue(TEXT("surf"),MapId):CurrentMapClip;
 if(Desired.IsEmpty()){StopMusic();return;}PlayMusic(Desired);
}
void UNXTAudioSubsystem::BeginBattle(const FString& Kind,const FString& MapId)
{
 if(!CanPlay())return;RefreshMapChoice(MapId);
 const FString Selected=Kind==TEXT("wild")?TEXT("wild"):TEXT("trainer");
 if(bBattleMusic&&BattleKind==Selected)return;
 BattleKind=Selected;bBattleMusic=true;
 PlayMusic(ResolveCue(Selected==TEXT("wild")?TEXT("battle_wild"):TEXT("battle_trainer"),MapId));
}
void UNXTAudioSubsystem::EndBattle(bool bWon,const FString& MapId)
{
 EndBattleResult(bWon?TEXT("won"):TEXT("lost"),MapId);
}
void UNXTAudioSubsystem::EndBattleResult(const FString& Result,const FString& MapId)
{
 if(!CanPlay())return;RefreshMapChoice(MapId);bBattleMusic=false;
 FString Cue;
 if(Result==TEXT("won"))Cue=BattleKind==TEXT("wild")?TEXT("victory_wild"):TEXT("victory_trainer");
 else if(Result==TEXT("caught"))Cue=TEXT("victory_caught");
 else if(Result==TEXT("lost"))Cue=TEXT("defeat");
 BattleKind.Empty();
 if(Cue.IsEmpty())
 {
  StopMusic();PlayMap(MapId);return;
 }
 // A result tune plays once, then the current (possibly respawn) map resumes.
 // Inherited-map selections retain the last overworld clip.
 if(PlayMusic(ResolveCue(Cue,MapId),true))bRestoreMapAfterMusic=true;
 else PlayMap(MapId);
}
void UNXTAudioSubsystem::MusicFinished()
{
 if((!bLoopMusic&&!bRestoreMapAfterMusic)||!IsValid(Music)||!GetWorld())return;
 const int32 Expected=Generation;TWeakObjectPtr<UNXTAudioSubsystem> Weak(this);
 GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Weak,Expected]()
 {
  if(!Weak.IsValid()||Weak->Generation!=Expected||!IsValid(Weak->Music))return;
  if(Weak->bRestoreMapAfterMusic){const FString Map=Weak->CurrentMapId;Weak->StopMusic();Weak->PlayMap(Map);}
  else if(Weak->bLoopMusic){Weak->Music->SetVolumeMultiplier(Weak->MusicVolume());Weak->Music->Play(Weak->LoopStart);}
 }));
}
float UNXTAudioSubsystem::ChannelVolume(bool bCry) const
{return Volume()*NXTLocalAudioRules::Level(bCry?Preferences.Cries:Preferences.Effects,0.f);}
float UNXTAudioSubsystem::MusicVolume() const
{
 bool bFanfare=false;for(const auto& Voice:Voices)if(Voice.bFanfare&&Voice.Component.IsValid()&&Voice.Component->IsPlaying()){bFanfare=true;break;}
 return Volume()*NXTLocalAudioRules::Level(Preferences.Music,0.f)*(bFanfare?.15f:1.f);
}
FString UNXTAudioSubsystem::CryClip(const FString& SpeciesId,bool bReverse) const
{
 const TSharedPtr<FJsonObject>* Mapping=nullptr;FString Clip;
 if(Catalog&&Catalog->TryGetObjectField(bReverse?TEXT("reverseCries"):TEXT("cries"),Mapping))(*Mapping)->TryGetStringField(SpeciesId,Clip);return Clip;
}
void UNXTAudioSubsystem::PlayCue(const FString& Cue,const FString& MapId)
{
 if(!CanPlay()||(Cue==TEXT("ui_chat")&&!Preferences.bChat))return;NXTAudioTimeline::Sound Sound;Sound.Clip=TCHAR_TO_UTF8(*ResolveCue(Cue,MapId));StartVoice(Sound,false,false);
}
void UNXTAudioSubsystem::PlayCry(const FString& SpeciesId)
{
 if(!CanPlay())return;
 for(auto& Voice:Voices)if(Voice.bInspection&&Voice.Component.IsValid()){Voice.Component->Stop();Voice.Component->DestroyComponent();}
 NXTAudioTimeline::Sound Sound;Sound.Clip=TCHAR_TO_UTF8(*CryClip(SpeciesId));Sound.IsCry=true;StartVoice(Sound,false,false,true);
}
void UNXTAudioSubsystem::CancelBattleAudio()
{
 Queue.Empty();Scheduled.Empty();SeenEvents.Empty();bLowHPWanted=false;NextLowHP=0;
 if(IsValid(LowHP)){LowHP->Stop();LowHP->DestroyComponent();LowHP=nullptr;}
 for(auto& Voice:Voices)if(Voice.bBattle&&Voice.Component.IsValid()){Voice.Component->Stop();Voice.Component->DestroyComponent();}
 Voices.RemoveAll([](const FVoice& Voice){return !Voice.Component.IsValid()||Voice.bBattle;});
}
void UNXTAudioSubsystem::StartVoice(const NXTAudioTimeline::Sound& Sound,bool bBattle,bool bMove,bool bInspection)
{
 if(!CanPlay()||Sound.Clip.empty()||ChannelVolume(Sound.IsCry)<=0)return;
 USoundBase* Asset=Resolve(UTF8_TO_TCHAR(Sound.Clip.c_str()));if(!Asset)return;
 Voices.RemoveAll([](const FVoice& Voice){return !Voice.Component.IsValid()||!Voice.Component->IsPlaying();});
 // At most24 components including music and low-HP. Cries outrank short effects.
 const int32 Capacity=22; // Reserve the other two slots for music and the warning loop.
 if(Voices.Num()>=Capacity){int32 Victim=INDEX_NONE;for(int32 I=0;I<Voices.Num();++I)if(Sound.IsCry||!Voices[I].bCry){Victim=I;break;}if(Victim==INDEX_NONE)return;Voices[Victim].Component->Stop();Voices[Victim].Component->DestroyComponent();Voices.RemoveAt(Victim);}
 auto* Component=UGameplayStatics::CreateSound2D(this,Asset,ChannelVolume(Sound.IsCry)*Sound.Gain,Sound.Rate,0.f,nullptr,false,true);if(!IsValid(Component))return;
 if(FMath::Abs(Sound.Pan)>.0001)
 {
  auto* Chain=NewObject<USoundEffectSourcePresetChain>(Component);auto* Panner=NewObject<USourceEffectPannerPreset>(Chain);FSourceEffectPannerSettings Settings;Settings.Spread=1.f;Settings.Pan=FMath::Clamp(static_cast<float>(Sound.Pan),-1.f,1.f);Panner->Settings=Settings; // Initialized before the chain creates its effect instance.
  FSourceEffectChainEntry Entry;Entry.Preset=Panner;Entry.bBypass=false;Chain->Chain.Add(Entry);Chain->bPlayEffectChainTails=false;Component->SetSourceEffectChain(Chain);
 }
 FVoice Voice;Voice.Component=Component;Voice.Started=FPlatformTime::Seconds();Voice.NoteOff=Sound.NoteOff;Voice.Release=Sound.Release;Voice.Gain=Sound.Gain;Voice.bCry=Sound.IsCry;Voice.bBattle=bBattle;Voice.bMove=bMove;Voice.bInspection=bInspection;
 const TSharedPtr<FJsonObject>* Clips=nullptr;const TSharedPtr<FJsonObject>* Definition=nullptr;if(Catalog->TryGetObjectField(TEXT("clips"),Clips)&&(*Clips)->TryGetObjectField(UTF8_TO_TCHAR(Sound.Clip.c_str()),Definition))(*Definition)->TryGetBoolField(TEXT("fanfare"),Voice.bFanfare);
 Voices.Add(Voice);Component->Play();
}
void UNXTAudioSubsystem::PlayBattleView(const FNXTBattleView& View,const FString& MapId)
{
 if(!CanPlay())return;
 if(View.BattleId.IsEmpty())
 {
  // Duel profile restoration immediately follows its terminal view; retain the
  // final impacts/cries and result fanfare. Title/disconnect Stop clears them.
  if(!bBattleMusic&&!LastBattleResult.IsEmpty())return;
  if(!LastBattleId.IsEmpty()){CancelBattleAudio();LastBattleId.Empty();LastBattleResult.Empty();LastBattleRevision=-1;if(bBattleMusic)EndBattleResult(FString(),MapId);}return;
 }
 if(View.BattleId!=LastBattleId){CancelBattleAudio();LastBattleId=View.BattleId;LastBattleResult.Empty();LastBattleRevision=-1;BeginBattle(View.Kind,MapId);}
 if(View.AudioRevision<LastBattleRevision)return;
 YouSpecies=View.ActiveCreature.Species;OpponentSpecies=View.Opponent.Species;
 if(View.bActive)BeginBattle(View.Kind,MapId);
 else if(View.Result!=LastBattleResult||bBattleMusic){LastBattleResult=View.Result;EndBattleResult(View.Result,MapId);}
 if(View.AudioRevision!=LastBattleRevision)
 {
  Queue.Empty();Scheduled.Empty();SeenEvents.Empty();for(auto& Voice:Voices)if(Voice.bBattle&&Voice.Component.IsValid()){Voice.Component->Stop();Voice.Component->DestroyComponent();}
  LastBattleRevision=View.AudioRevision;double At=FPlatformTime::Seconds();
  for(int32 I=0;I<FMath::Min(24,View.AudioEvents.Num())&&Queue.Num()<64;++I)
  {
   const auto& Event=View.AudioEvents[I];if(SeenEvents.Contains(Event.Sequence)||Event.Cue.IsEmpty())continue;SeenEvents.Add(Event.Sequence);
   if(Event.Cue==TEXT("battle_start")||Event.Cue==TEXT("battle_end"))continue;
   const double Beat=NXTAudioTimeline::Beat(TCHAR_TO_UTF8(*Event.Cue));FQueued Queued;Queued.Event=Event;Queued.At=At;Queued.Expires=At+Beat;Queue.Add(Queued);At+=Beat;
  }
 }
 bLowHPWanted=View.bActive&&View.ActiveCreature.HP>0&&View.ActiveCreature.MaxHP>0&&static_cast<double>(View.ActiveCreature.HP)/View.ActiveCreature.MaxHP<=.2;
 TickAudio(0);
}
void UNXTAudioSubsystem::DispatchEvent(const FNXTBattleAudioEvent& Event,double Now,double Expires)
{
 const FString Region=Event.Source==TEXT("johto")?TEXT("johto"):Event.Source==TEXT("kanto")?TEXT("kanto"):CurrentMapId;
 if(Event.Cue==TEXT("move"))
 {
  Scheduled.Empty();for(auto& Voice:Voices)if(Voice.bBattle&&Voice.Component.IsValid()){Voice.Component->Stop();Voice.Component->DestroyComponent();}
  const TSharedPtr<FJsonObject>* Sources=nullptr;const TSharedPtr<FJsonObject>* Moves=nullptr;const TSharedPtr<FJsonObject>* Definition=nullptr;
  const FString Key=Region.StartsWith(TEXT("johto"))?TEXT("johto"):TEXT("kanto");
  if(Catalog->TryGetObjectField(TEXT("moveSounds"),Sources)&&(*Sources)->TryGetObjectField(Key,Moves)&&(*Moves)->TryGetObjectField(FString::FromInt(Event.MoveId),Definition))
  {
   NXTAudioTimeline::Move Move;const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
   auto Number=[](const TSharedPtr<FJsonObject>& O,const TCHAR* Key,double Fallback){double Value;return O&&O->TryGetNumberField(Key,Value)?Value:Fallback;};
   auto String=[](const TSharedPtr<FJsonObject>& O,const TCHAR* Key){FString Value;if(O)O->TryGetStringField(Key,Value);return Value;};
   auto Boolean=[](const TSharedPtr<FJsonObject>& O,const TCHAR* Key){bool Value=false;if(O)O->TryGetBoolField(Key,Value);return Value;};
   if((*Definition)->TryGetArrayField(TEXT("events"),Rows))for(int32 I=0;I<FMath::Min(48,Rows->Num());++I){auto Row=(*Rows)[I]->AsObject();if(!Row)continue;NXTAudioTimeline::Effect E;E.Clip=TCHAR_TO_UTF8(*String(Row,TEXT("clip")));E.Delay=Number(Row,TEXT("delaySeconds"),0);E.Pan=Number(Row,TEXT("pan"),0);E.Interval=Number(Row,TEXT("intervalSeconds"),1./60);E.Repeat=FMath::Clamp(static_cast<int32>(Number(Row,TEXT("repeat"),1)),1,16);Move.Effects.push_back(E);}
   if((*Definition)->TryGetArrayField(TEXT("cries"),Rows))for(int32 I=0;I<FMath::Min(8,Rows->Num());++I){auto Row=(*Rows)[I]->AsObject();if(!Row)continue;NXTAudioTimeline::Cry C;C.Delay=Number(Row,TEXT("delaySeconds"),0);C.Rate=Number(Row,TEXT("playbackRate"),Number(Row,TEXT("rate"),1));C.NoteOff=Number(Row,TEXT("noteOffSeconds"),-1);C.ReleaseCoefficient=Number(Row,TEXT("releaseCoefficient"),200);C.MinimumDelay=Number(Row,TEXT("minimumStartDelaySeconds"),0);C.Gain=Number(Row,TEXT("gain"),Number(Row,TEXT("volume"),1));C.Interval=Number(Row,TEXT("intervalSeconds"),.2);C.Repeat=FMath::Clamp(static_cast<int32>(Number(Row,TEXT("repeat"),1)),1,4);C.Defender=String(Row,TEXT("side"))==TEXT("defender");C.Reverse=Boolean(Row,TEXT("reverse"));C.AfterPrevious=Boolean(Row,TEXT("afterPreviousCry"));Move.Cries.push_back(C);}
   const auto Plan=NXTAudioTimeline::Schedule(TimingCatalog,Move,TCHAR_TO_UTF8(*Event.Species),TCHAR_TO_UTF8(*(Event.Side==1?YouSpecies:OpponentSpecies)),Event.Side==1);
   for(const auto& Sound:Plan){FScheduled Item;Item.Sound=Sound;Item.At=Now+Sound.At;Item.Expires=Expires;Scheduled.Add(Item);}return;
  }
 }
 FString Cue=Event.Cue;
 if(Cue==TEXT("hit")&&Event.Effectiveness>=0)Cue=Event.Effectiveness==0?TEXT("hit_immune"):Event.Effectiveness>1?TEXT("hit_super"):Event.Effectiveness<1?TEXT("hit_weak"):TEXT("hit");
 FString Clip=Cue==TEXT("cry")?CryClip(Event.Species):ResolveCue(Cue,Region);
 if(Cue==TEXT("move")){Clip=ResolveCue(TEXT("move_")+FString::FromInt(Event.MoveId),Region);if(Clip.IsEmpty())Clip=ResolveCue(TEXT("move_type_")+FString::FromInt(Event.MoveType),Region);if(Clip.IsEmpty())Clip=ResolveCue(Cue,Region);}
 NXTAudioTimeline::Sound Sound;Sound.Clip=TCHAR_TO_UTF8(*Clip);Sound.IsCry=Cue==TEXT("cry");StartVoice(Sound,true,false);
 if(Cue==TEXT("sendout")&&!Event.Species.IsEmpty()){Sound.Clip=TCHAR_TO_UTF8(*CryClip(Event.Species));Sound.IsCry=true;StartVoice(Sound,true,false);}
}
bool UNXTAudioSubsystem::TickAudio(float DeltaSeconds)
{
 if(!CanPlay())return true;const double Now=FPlatformTime::Seconds();
 while(!Queue.IsEmpty()&&Queue[0].At<=Now){FQueued Item=Queue[0];Queue.RemoveAt(0);if(Now<Item.Expires)DispatchEvent(Item.Event,Now,Item.Expires);}
 for(int32 I=0;I<Scheduled.Num();){if(Scheduled[I].At>Now){++I;continue;}const FScheduled Item=Scheduled[I];Scheduled.RemoveAt(I);if(Now<Item.Expires)StartVoice(Item.Sound,true,true);}
 for(auto& Voice:Voices)if(Voice.Component.IsValid())
 {
  double Gain=Voice.Gain;if(Voice.NoteOff>=0&&Now-Voice.Started>=Voice.NoteOff){const double Phase=(Now-Voice.Started-Voice.NoteOff)/FMath::Max(.01,Voice.Release);if(Phase>=1){Voice.Component->Stop();Voice.Component->DestroyComponent();continue;}Gain*=FMath::Pow(.001,Phase);}
  Voice.Component->SetVolumeMultiplier(ChannelVolume(Voice.bCry)*Gain);
 }
 Voices.RemoveAll([](const FVoice& Voice){return !Voice.Component.IsValid()||!Voice.Component->IsPlaying();});
 if(IsValid(Music))Music->SetVolumeMultiplier(MusicVolume());
 const bool Wanted=bLowHPWanted&&Preferences.bLowHP&&ChannelVolume(false)>0;
 if(!Wanted){if(IsValid(LowHP)){LowHP->Stop();LowHP->DestroyComponent();LowHP=nullptr;}}
 else if((!IsValid(LowHP)||!LowHP->IsPlaying())&&Now>=NextLowHP)
 {
  const bool bRestart=IsValid(LowHP);
  if(!bRestart){const FString Clip=ResolveCue(TEXT("low_hp"),CurrentMapId);USoundBase* Sound=Resolve(Clip);if(Sound){LowHP=UGameplayStatics::CreateSound2D(this,Sound,ChannelVolume(false)*.3f,1.f,0.f,nullptr,false,false);const TSharedPtr<FJsonObject>* Clips=nullptr;const TSharedPtr<FJsonObject>* Definition=nullptr;double Start=0;if(Catalog->TryGetObjectField(TEXT("clips"),Clips)&&(*Clips)->TryGetObjectField(Clip,Definition))(*Definition)->TryGetNumberField(TEXT("loopStart"),Start);LowHPLoopStart=FMath::Max(0.f,static_cast<float>(Start));}}
  if(IsValid(LowHP)){LowHP->SetVolumeMultiplier(ChannelVolume(false)*.3f);LowHP->Play(bRestart?LowHPLoopStart:0.f);}NextLowHP=Now+.05;
 }
 else if(IsValid(LowHP))LowHP->SetVolumeMultiplier(ChannelVolume(false)*.3f);
 return true;
}
