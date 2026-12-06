#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Styling/SlateBrush.h"
#include "NXTTypes.h"
#include "NXTTrainerInspection.h"
#include "NXTAudioSubsystem.h"
#include "Components/ComboBoxString.h"
#include "NXTMainWidget.generated.h"
UCLASS()
class POKEMONNXTRUNTIME_API UNXTActionButton : public UButton
{
 GENERATED_BODY()
public:
 UNXTActionButton(const FObjectInitializer& ObjectInitializer);
 UPROPERTY() TObjectPtr<class UNXTMainWidget> OwnerScreen;
 FString Action,Argument;
 UFUNCTION() void Pressed();
};
UCLASS()
class POKEMONNXTRUNTIME_API UNXTWorldClickButton : public UNXTActionButton
{
 GENERATED_BODY()
public:
 UNXTWorldClickButton(const FObjectInitializer& ObjectInitializer);
};
UCLASS()
class POKEMONNXTRUNTIME_API UNXTMainWidget : public UUserWidget
{
 GENERATED_BODY()
public:
 virtual TSharedRef<SWidget> RebuildWidget() override;
 virtual void NativeConstruct() override;
 virtual void NativeTick(const FGeometry& MyGeometry,float DeltaTime) override;
 virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Event) override;
 bool HandleEscape();
 void HandleBattleKeys();
 bool HasBattleScreen() const;
 void Refresh();
 void Dispatch(const FString& Action,const FString& Argument);
 void OpenPanel(const FString& Name);
 void FocusChat();
 void ShowTrainerInspection(const FNXTTrainerInspection& View);
 bool IsTyping()const;
 bool IsChatMuted(const FString& Name)const{return MutedNames.Contains(Name.ToLower());}
private:
 UPROPERTY() TObjectPtr<class UNXTBattlePresentationWidget> BattlePresentation;
 UPROPERTY(Transient) TObjectPtr<class UNXTTrainerLabels> TrainerLabels;
 void BattleScreen(class UCanvasPanel* Canvas,const FNXTBattleView& Battle,bool Playing);
 FString BattlePage,BattlePageId;
 UPROPERTY(Transient) TObjectPtr<class UUniformGridPanel> BattleGrid;
 int32 BattleCursor=INDEX_NONE;
 FSlateBrush BattleCursorBrush;
 bool bBattleAnimationWasActive=false;
 UPROPERTY() TArray<TObjectPtr<class USlider>> VolumeInputs;
 UPROPERTY() TArray<TObjectPtr<class UTextBlock>> VolumeLabels;
 UPROPERTY() TObjectPtr<class UPanelWidget> SoundContainer;
 UPROPERTY() TObjectPtr<class UEditableTextBox> SearchInput;
 UPROPERTY() TObjectPtr<class UEditableTextBox> CollectionSearchInput;
 UPROPERTY() TObjectPtr<class UEditableTextBox> AdminInput;
 UPROPERTY() TObjectPtr<class UComboBoxString> FilterInput;
 UPROPERTY() TObjectPtr<class UComboBoxString> SortInput;
 UPROPERTY() TObjectPtr<class UComboBoxString> CollectionVarietyInput;
 UPROPERTY() TObjectPtr<class UEditableTextBox> ChatInput;
 UPROPERTY() TObjectPtr<class UEditableTextBox> TradeMoneyInput;
 UPROPERTY() TObjectPtr<class UEditableTextBox> MailInput;
 UPROPERTY() TObjectPtr<class UScrollBox> ActiveScroll;
 UPROPERTY() TObjectPtr<class UCanvasPanelSlot> MenuSlot;
 UPROPERTY(Transient) TObjectPtr<class UCanvasPanelSlot> BattleMenuSlot;
 UPROPERTY() TObjectPtr<class UCanvasPanelSlot> CardSlot;
 UPROPERTY() TObjectPtr<class UWrapBox> BottomActions;
 UPROPERTY() TObjectPtr<class UComboBoxString> TargetInput;
 UPROPERTY() TObjectPtr<class UComboBoxString> MoveInput;
 UPROPERTY() TObjectPtr<class UComboBoxString> QuantityInput;
 UPROPERTY() TObjectPtr<class UEditableTextBox> NameInput;
 UPROPERTY() TObjectPtr<class UEditableTextBox> PasswordInput;
 UPROPERTY() TObjectPtr<class UComboBoxString> AppearanceInput;
 UPROPERTY() TObjectPtr<class UComboBoxString> RegionInput;
 UPROPERTY() TObjectPtr<class UComboBoxString> StarterInput;
 UPROPERTY() TObjectPtr<class UTextBlock> AdminOutputText;
 UPROPERTY() TObjectPtr<class UTextBlock> StatusText;
 UPROPERTY() TObjectPtr<class UTextBlock> LocationText;
 uint64 LastEscapeFrame=MAX_uint64;
 FString Panel;
 FNXTTrainerInspection Inspection;
 FString ExpandedCreatureId;
 int32 LearnsetPage=0;
 bool bActivityRankings=false;
 float ActivityRefreshElapsed=0;
 FString ChatDraft;
 FString BagDraft,BagSearch,CollectionDraft,CollectionSearch,DexDraft,DexSearch,AtlasDraft,AtlasSearch;
 FString AdminDraft,AdminResult,SoundResult;
 FNXTLocalAudioPreferences AudioDraft;
 bool bSoundDraftLoaded=false,bSoundExpanded=false;
 TSet<FString> MutedNames;
 int32 BagPocket=0,BagSort=0,CollectionVariety=0,CollectionVarietyDraft=0,DexFilter=0,DexVariety=0,ChatChannel=0,AtlasRegion=0,AtlasPage=0;
 bool bPersonalRankings=false;
 void CaptureFilterDrafts();
 void CollectionControls(class UPanelWidget* Box);
 void ClearAdminOutput();
 void AdminPanel(class UPanelWidget* Box);
 void SoundPanel(class UPanelWidget* Box);
 void SoundSection(class UPanelWidget* Box);
 FString MailDraft;
 TArray<FString> ItemTargetTokens;
 TArray<FString> ItemTargetIds;
 FString SelectedTargetId;
 FString FocusToRestore;
 bool bRefreshRequested=false;
 bool bForceRefresh=false;
 int32 RenderedViewRevision=-1;
 uint64 RenderedStorageGeneration=MAX_uint64;
 float SavedScrollOffset=0;
 bool bRestoreScroll=false;
 FString MoneyDraft=TEXT("0");
 int32 TargetSelection=0,MoveSelection=0,QuantitySelection=0,DexPage=0;
 int32 AppearanceSelection=0,RegionSelection=0,StarterSelection=0;
 void PartyPanel(class UPanelWidget* Box);
 void PokemonProgression(class UPanelWidget* Box,const FNXTCreature& Creature);
 void JournalPanel(class UPanelWidget* Box);
 void ActivityPanel(class UPanelWidget* Box);
 void TrainerInspectionPanel(class UPanelWidget* Box);
 void BagPanel(class UPanelWidget* Box);
 void ShopPanel(class UPanelWidget* Box);
 FString SelectedItemTarget()const;
 void TargetPicker(class UPanelWidget* Box,bool IncludeStorage);
 void UpdateLayout(const FVector2D& Size);
 UFUNCTION() void ItemTargetChanged(FString Selection,ESelectInfo::Type SelectionType);
 UFUNCTION() void ChatCommitted(const FText& Text,ETextCommit::Type Method);
 void ExtendedPanel(class UPanelWidget* Box,const FString& Kind);
 void ShowCommands(class UPanelWidget* Box);
 void SelectTargets(class UPanelWidget* Box,bool IncludeMoves,bool IncludeQuantity);
 FString CreatureName(const FNXTCreature& Creature)const;
 void TradeDispatch(const FString& Action,const FString& Argument);

 FString LocalMessage;
 class UTextBlock* Text(class UPanelWidget* Parent,const FString& Value,int32 Size=18,FLinearColor Color=FLinearColor(.82f,.88f,.96f));
 class UNXTActionButton* Button(class UPanelWidget* Parent,const FString& Label,const FString& Action,const FString& Argument=TEXT(""));
 class UEditableTextBox* Input(class UPanelWidget* Parent,const FString& Hint,const FString& Initial,bool Password=false);
 void SchedulePackageProbe();
 void Menu(class UPanelWidget* Parent);
 void Lobby(class UPanelWidget* Parent);
 void Game(class UCanvasPanel* Canvas);
 void Submit(bool Register,bool Host);
 void CreatureImage(class UPanelWidget* Parent,const FNXTCreature& Creature,float Size);
 UFUNCTION() void RegionChanged(FString Region,ESelectInfo::Type SelectionType);
};
