#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "NXTSettings.generated.h"
class UNXTServerExtension;
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Pokemon NXT"))
class POKEMONNXTRUNTIME_API UNXTSettings : public UDeveloperSettings
{
 GENERATED_BODY()
public:
 virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
 // Accounts and trainer progress are saved by the host; clients only need its address.
 UPROPERTY(Config, EditAnywhere, Category="Network", meta=(DisplayName="Server Address", ToolTip="IPv4 address or domain used by Log in and Create account and displayed in the main menu. Set it here; the menu is read-only. Enter the address without a port and use Game Port below. Local hosting listens on Bind Address.")) FString PublicHost = TEXT("127.0.0.1");
 UPROPERTY(Config, EditAnywhere, Category="Network", meta=(ClampMin="1024",ClampMax="65535", ToolTip="UDP game port used both to host locally and to join the configured Server Address.")) int32 GamePort = 7777;
 UPROPERTY(Config, EditAnywhere, Category="Network") FString BindAddress = TEXT("0.0.0.0");
 UPROPERTY(Config, EditAnywhere, Category="Network", meta=(ClampMin="1",ClampMax="100", ToolTip="Maximum connected trainers, including the local host.")) int32 PlayerCap = 100;
 UPROPERTY(Config, EditAnywhere, Category="Network") bool bAllowRegistration = true;
 UPROPERTY(Config, EditAnywhere, Category="Network", meta=(ClampMin="10",ClampMax="120")) float LoginTimeoutSeconds = 45.f;
 // Shared by every connection from one actual remote address, including reconnects.
 UPROPERTY(Config, EditAnywhere, Category="Authentication", meta=(ClampMin="1",ClampMax="600")) int32 AuthAttemptsPerPeerMinute = 6;
 UPROPERTY(Config, EditAnywhere, Category="Authentication", meta=(ClampMin="1",ClampMax="60000")) int32 AuthAttemptsGlobalMinute = 600;
 UPROPERTY(Config, EditAnywhere, Category="Authentication", meta=(ClampMin="64",ClampMax="65536")) int32 AuthPeerCacheLimit = 4096;
 UPROPERTY(Config, EditAnywhere, Category="Authentication", meta=(ClampMin="60",ClampMax="3600")) float AuthPeerIdleSeconds = 300.f;
 UPROPERTY(Config, EditAnywhere, Category="Authentication", meta=(ClampMin="0.1",ClampMax="10")) float AuthMinimumRequestSeconds = 2.f;
 UPROPERTY(Config, EditAnywhere, Category="World") FString MainMenuMap = TEXT("/Game/PokemonNXT/Maps/MainMenu");
 UPROPERTY(Config, EditAnywhere, Category="World") FString OpenWorldMap = TEXT("/Game/PokemonNXT/Maps/OpenWorld");
 UPROPERTY(Config, EditAnywhere, Category="World", meta=(ClampMin="16",ClampMax="200")) float TileSize = 100.f;
 UPROPERTY(Config, EditAnywhere, Category="World", meta=(ClampMin="0.08",ClampMax="1.0")) float StepSeconds = 0.18f;
 UPROPERTY(Config, EditAnywhere, Category="World", meta=(ClampMin="500",ClampMax="8000")) float CameraWidth = 2400.f;
 UPROPERTY(Config, EditAnywhere, Category="Interface|Controls", meta=(ClampMin="500",ClampMax="8000")) float CameraMinWidth=500.f;
 UPROPERTY(Config, EditAnywhere, Category="Interface|Controls", meta=(ClampMin="500",ClampMax="8000")) float CameraMaxWidth=8000.f;
 UPROPERTY(Config, EditAnywhere, Category="Interface|Controls", meta=(ClampMin="50",ClampMax="2000")) float CameraZoomStep=200.f;
 UPROPERTY(Config, EditAnywhere, Category="Interface|Controls") bool bEnableGameShortcuts=true;
 UPROPERTY(Config, EditAnywhere, Category="Interface|Controls") bool bEnableWorldClickMenus=true;
 UPROPERTY(Config, EditAnywhere, Category="Social", meta=(ClampMin="1",ClampMax="64")) int32 InspectionDistance=32;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="0",ClampMax="5000")) int32 RivalCount = 2000;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="1000")) int32 RivalUpdatesPerTick = 50;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="15",ClampMax="60")) float RivalSaveSeconds = 60.f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="512")) int32 RivalVisibleLimit = 128;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="32")) int32 RivalVisiblePerPlayer = 12;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="500",ClampMax="10000")) float RivalVisibleRadius = 2000.f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="0.1",ClampMax="5")) float RivalSimulationInterval = 0.2f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="120")) int32 RivalCollectionLimit = 120;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="100")) int32 RivalRankedBatch = 24;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="60")) float RivalRankedInterval = 8.f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="5",ClampMax="300")) float RivalBackgroundBattleGap = 45.f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="60")) float RivalVisibleBattleGap = 7.f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="0",ClampMax="1")) float RivalVisibleBattleChance = 0.22f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="512")) int32 RivalConcurrentWildBattles = 256;
 UPROPERTY(Config, EditAnywhere, Category="Rivals", meta=(ClampMin="1",ClampMax="512")) int32 RivalBattleTurnBudget = 128;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Field", meta=(ClampMin="1",ClampMax="32")) int32 RivalVisiblePerMap=8;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Field", meta=(ClampMin="0.08",ClampMax="1")) float RivalFieldStepSeconds=.16f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Field", meta=(ClampMin="1",ClampMax="15")) float RivalBattleDisplaySeconds=2.8f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Field", meta=(ClampMin="1",ClampMax="64")) int32 RivalWildStartsPerTick=2;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Field", meta=(ClampMin="1",ClampMax="32")) int32 RivalPathSearchesPerTick=4;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Field", meta=(ClampMin="0.5",ClampMax="60")) float RivalBackgroundFieldIntervalSeconds=2.f;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Field", meta=(ClampMin="2",ClampMax="64")) int32 RivalSpacingTiles=6;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Field", meta=(ClampMin="2",ClampMax="128")) int32 RivalRoamRadiusTiles=9;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="60",ClampMax="86400")) int32 RivalTravelMinSeconds=180;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="60",ClampMax="86400")) int32 RivalTravelMaxSeconds=540;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="1",ClampMax="100")) int32 RivalTravelLossRetreats=2;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="1",ClampMax="50")) int32 RivalTravelSafeLevelMargin=4;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="1",ClampMax="50")) int32 RivalTravelProgressLevelMargin=4;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="1",ClampMax="1000")) int32 RivalTravelMapWinTarget=4;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="60",ClampMax="86400")) int32 RivalTravelMinDwellSeconds=240;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="15",ClampMax="86400")) int32 RivalTravelRetreatDwellSeconds=60;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="1",ClampMax="32")) int32 RivalMapResidentFloor=6;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Travel", meta=(ClampMin="30",ClampMax="3600")) int32 RivalActiveMapDepartureSeconds=90;
 UPROPERTY(Config, EditAnywhere, Category="Rivals|Interface", meta=(ClampMin="0",ClampMax="256")) int32 RivalActivityFeedLimit=100;
 UPROPERTY(Config, EditAnywhere, Category="Persistence", meta=(ClampMin="15",ClampMax="300")) float AccountSaveSeconds = 60.f;
 UPROPERTY(Config, EditAnywhere, Category="Gameplay", meta=(ClampMin="0",ClampMax="1")) float EncounterChance = 0.08f;
 UPROPERTY(Config, EditAnywhere, Category="Gameplay", meta=(ClampMin="1",ClampMax="15")) float ExperienceRate = 1.f;
 UPROPERTY(Config, EditAnywhere, Category="Gameplay", meta=(ClampMin="6",ClampMax="1000")) int32 StorageCapacity = 300;
 UPROPERTY(Config, EditAnywhere, Category="Gameplay", meta=(ClampMin="15",ClampMax="600")) float BattleTurnSeconds = 90.f;
 UPROPERTY(Config, EditAnywhere, Category="Gameplay|New Trainers", meta=(ClampMin="0",ClampMax="999999999")) int32 StartingMoney=3000;
 UPROPERTY(Config, EditAnywhere, Category="Gameplay|New Trainers", meta=(ClampMin="0",ClampMax="999")) int32 StartingPokeballs=20;
 UPROPERTY(Config, EditAnywhere, Category="Gameplay|New Trainers", meta=(ClampMin="0",ClampMax="999")) int32 StartingPotions=5;
 // Standalone administrator exploration mode: free atlas destinations and
 // ordinary buyable shop stock anywhere. Currency/ownership checks still apply.
 UPROPERTY(Config, EditAnywhere, Category="Gameplay|Exploration") bool bAllowAlphaAtlas=false;
 UPROPERTY(Config, EditAnywhere, Category="Social", meta=(ClampMin="10",ClampMax="120")) float InviteTimeoutSeconds = 30.f;
 UPROPERTY(Config, EditAnywhere, Category="Social", meta=(ClampMin="30",ClampMax="600")) float TradeTimeoutSeconds = 120.f;
 UPROPERTY(Config, EditAnywhere, Category="Social", meta=(ClampMin="1",ClampMax="32")) int32 InteractionDistance = 8;
 UPROPERTY(Config, EditAnywhere, Category="Social", meta=(ClampMin="1",ClampMax="20")) int32 ChatMessagesPerWindow = 5;
 UPROPERTY(Config, EditAnywhere, Category="Social", meta=(ClampMin="1",ClampMax="60")) float ChatWindowSeconds = 10.f;
 UPROPERTY(Config, EditAnywhere, Category="Administration") bool bAdminConsoleEnabled=true;
 UPROPERTY(Config, EditAnywhere, Category="Administration") bool bAllowDeveloperCommands=false;
 UPROPERTY(Config, EditAnywhere, Category="Administration", meta=(ClampMin="15",ClampMax="300")) int32 AdminConfirmationSeconds=60;
 UPROPERTY(Config, EditAnywhere, Category="Administration") TArray<FString> DisabledAdminCommands;
 // Explicitly configured, trusted server code. Classes are instantiated only
 // on the authoritative game world, never from player input or on clients.
 UPROPERTY(Config, EditAnywhere, Category="Extensions") bool bServerExtensionsEnabled=true;
 UPROPERTY(Config, EditAnywhere, Category="Extensions") TArray<TSoftClassPtr<UNXTServerExtension>> ServerExtensionClasses;
 UPROPERTY(Config, EditAnywhere, Category="Extensions", meta=(ClampMin="1",ClampMax="64")) int32 ExtensionEventsPerDrain=64;
 UPROPERTY(Config, EditAnywhere, Category="Extensions", meta=(ClampMin="1",ClampMax="1000")) float ExtensionSlowCallbackMilliseconds=50.f;
 UPROPERTY(Config, EditAnywhere, Category="Interface") FString ServerName = TEXT("Pokemon NXT");
 UPROPERTY(Config, EditAnywhere, Category="Interface", meta=(MultiLine="true")) FString WelcomeMessage=TEXT("Welcome to Pokemon NXT MMO. Explore, challenge Gyms and visit Nurse Joy to restore your party.");
 UPROPERTY(Config, EditAnywhere, Category="Interface") float MasterVolume = 0.8f;
 UPROPERTY(Config, EditAnywhere, Category="Audio", meta=(ClampMin="0",ClampMax="1")) float MusicVolume=.65f;
 UPROPERTY(Config, EditAnywhere, Category="Audio", meta=(ClampMin="0",ClampMax="1")) float EffectsVolume=.8f;
 UPROPERTY(Config, EditAnywhere, Category="Audio", meta=(ClampMin="0",ClampMax="1")) float CryVolume=.85f;
 UPROPERTY(Config, EditAnywhere, Category="Audio") bool bLowHPAudio=true;
 UPROPERTY(Config, EditAnywhere, Category="Audio") bool bAudioMuted=false;
 UPROPERTY(Config, EditAnywhere, Category="Audio") bool bMuteAudioUnfocused=true;
 UPROPERTY(Config, EditAnywhere, Category="Audio") bool bChatAudio=true;
 UPROPERTY(Config, EditAnywhere, Category="Rendering", meta=(DisplayName="Pixel Art Rendering", ToolTip="Use an unfiltered game viewport and a neutral orthographic camera for NXT. Restart play after changing this setting. The 60 FPS limit is independent.")) bool bPixelArtRendering=true;
 UPROPERTY(Config, EditAnywhere, Category="Interface") bool bReducedMotion=false;
 UPROPERTY(Config, EditAnywhere, Category="Interface") bool bShowFollowers=true;
 UPROPERTY(Config, EditAnywhere, Category="Interface") bool bShowTrainerNames=true;
 UPROPERTY(Config, EditAnywhere, Category="Interface") bool bShowVarietyEffects=true;
};
