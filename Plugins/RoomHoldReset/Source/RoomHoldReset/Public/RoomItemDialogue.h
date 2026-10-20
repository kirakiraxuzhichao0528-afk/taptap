#pragma once
#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "Engine/DataAsset.h"
#include "Extensions/UserWidgetExtension.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RoomItemDialogue.generated.h"

class UButton;
class UTextBlock;
class UVerticalBox;
class UOverlay;
class UTexture2D;
class UImage;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class URetainerBox;
class APostProcessVolume;
class APlayerController;

USTRUCT(BlueprintType)
struct ROOMHOLDRESET_API FRoomItemDialogueOption
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") FText Label;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") FName LevelName = NAME_None;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") bool bReturnToRoom = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Dialogue") bool bReplayComic = false;
    UPROPERTY(BlueprintReadOnly, Category="Dialogue") bool bLocked = false;
    UPROPERTY(BlueprintReadOnly, Category="Dialogue") FText StatusLabel;
};

/** Retained so existing Blueprint pins and arrays remain loadable. */
USTRUCT(BlueprintType)
struct ROOMHOLDRESET_API FRoomInteractionSequenceEntry
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sequence") TObjectPtr<UTexture2D> Image = nullptr;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sequence") FVector2D AnchorPercent = FVector2D(0.5, 0.5);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Sequence") FVector2D Size = FVector2D(240.0, 180.0);
};

/** Imported PNG layers with hard asset references for cooking. */
UCLASS(BlueprintType)
class ROOMHOLDRESET_API URoomComicSequence : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Comic") FName ComicId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Comic") TArray<TObjectPtr<UTexture2D>> Layers;
    /** Comic1: S-02...S-10, played after choosing a level and before travel. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Comic") TArray<TObjectPtr<UTexture2D>> LevelEntryFrames;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Comic", meta=(ClampMin="0.05")) float BubbleInterval = 0.25f;
};

UENUM(BlueprintType)
enum class ERoomDialoguePhase : uint8 { Dialogue, Comic, Choices, Closed, LevelEntry };

/** Session history survives level travel, but not application restart. */
UCLASS()
class ROOMHOLDRESET_API URoomInteractionHistory : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    bool Contains(const FString& Key) const { return CompletedItems.Contains(Key); }
    void MarkCompleted(const FString& Key) { CompletedItems.Add(Key); }
private:
    TSet<FString> CompletedItems;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRoomDialogueOptionSelected, FName, LevelName, bool, bReturnToRoom);

UCLASS(Transient)
class ROOMHOLDRESET_API URoomDialogueChoiceHandler : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Transient) TObjectPtr<class URoomItemDialogue> OwnerDialogue;
    UPROPERTY(Transient) int32 ChoiceIndex = INDEX_NONE;
    UFUNCTION() void HandleClicked();
};

/** Invisible reading surface, created at runtime; no designer button required. */
UCLASS(Transient)
class ROOMHOLDRESET_API URoomDialogueAdvanceSurface : public UWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(Transient) TObjectPtr<class URoomItemDialogue> OwnerDialogue;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
};

/** A comic layer playing its mosaic entrance (M_ComicMosaic); swapped back to the plain texture when done. */
USTRUCT()
struct FRoomComicReveal
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UImage> Image;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
    UPROPERTY() TObjectPtr<UTexture2D> Texture;
    // Designer-placed images (IMG_ComicBG) get their exact original brush back when the reveal ends.
    UPROPERTY() FSlateBrush OriginalBrush;
    bool bRestoreBrush = false;
    float Elapsed = 0.f;
};

UCLASS(BlueprintType)
class ROOMHOLDRESET_API URoomItemDialogue : public UUserWidgetExtension
{
    GENERATED_BODY()
public:
    bool StartForItem(AActor* Item);
    /** True when interacting with Item now will play its comic (first time, item has comic layers) -
     *  i.e. the white memory transition will show. Same rules as StartForItem. (taptap 10-19) */
    static bool WillPlayComic(AActor* Item);
    bool Start(const TArray<FRoomInteractionSequenceEntry>& InSequence,
        const TArray<FRoomItemDialogueOption>& InOptions, bool bFillCanvas = false);
    void ActivateInput();
    /** True while an item dialogue in World owns input (between ActivateInput and close). */
    static bool IsAnyDialogueActive(const UWorld* World);
    virtual void Destruct() override;
    virtual bool RequiresTick() const override { return true; }
    virtual void Tick(const FGeometry& MyGeometry, float InDeltaTime) override;

    UFUNCTION(BlueprintCallable, Category="Room Dialogue") void ContinueDialogue();
    UFUNCTION(BlueprintCallable, Category="Room Dialogue") void ReplayComic();
    /** Call after the return-camera animation finishes. */
    UFUNCTION(BlueprintCallable, Category="Room Dialogue") void CloseDialogue();
    UFUNCTION(BlueprintCallable, Category="Room Dialogue") void CancelPendingSelection();
    /** Same as picking "返回房间", from any phase; bound to BTN_CloseWindows. */
    UFUNCTION(BlueprintCallable, Category="Room Dialogue") void RequestReturnToRoom();
    /** The computer item: no dialogue is shown (the ending window is), only the room return is used. */
    void BeginProxy() { Phase = ERoomDialoguePhase::Choices; }
    UPROPERTY(BlueprintReadOnly, Category="Room Dialogue") ERoomDialoguePhase Phase = ERoomDialoguePhase::Closed;
    UPROPERTY(BlueprintReadOnly, Category="Room Dialogue") bool bChoicesVisible = false;
    UPROPERTY(BlueprintReadOnly, Category="Room Dialogue") TObjectPtr<AActor> SourceItem;
    UPROPERTY(BlueprintReadOnly, Category="Room Dialogue") TArray<FRoomItemDialogueOption> Options;
    UPROPERTY(BlueprintReadOnly, Category="Room Dialogue") int32 SequenceIndex = INDEX_NONE;
    UPROPERTY(BlueprintAssignable, Category="Room Dialogue") FRoomDialogueOptionSelected OnOptionSelected;

private:
    UPROPERTY(Transient) TObjectPtr<UTextBlock> DialogueText;
    UPROPERTY(Transient) TObjectPtr<UWidget> DialoguePanel;
    UPROPERTY(Transient) TObjectPtr<UWidget> ComicPanel;
    UPROPERTY(Transient) TObjectPtr<UWidget> ChoicesPanel;
    UPROPERTY(Transient) TObjectPtr<UWidget> AdvanceHint;
    // Optional comic-phase arrow (IMG_AdvanceHint_2); IMG_AdvanceHint is dialogue-only.
    UPROPERTY(Transient) TObjectPtr<UWidget> ComicAdvanceHint;
    UPROPERTY(Transient) TObjectPtr<UWidget> AdvanceInstruction;
    UPROPERTY(Transient) TArray<TObjectPtr<UImage>> StarsImages;
    float StarsTime = 0.f;
    UPROPERTY(Transient) TObjectPtr<UVerticalBox> ChoicesList;
    UPROPERTY(Transient) TObjectPtr<UOverlay> ComicLayers;
    UPROPERTY(Transient) TObjectPtr<URoomDialogueAdvanceSurface> AdvanceSurface;
    UPROPERTY(Transient) TSubclassOf<UUserWidget> ChoiceClass;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Layers;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> LevelEntryFrames;
    UPROPERTY(Transient) TObjectPtr<UImage> LevelEntryImage;
    FName PendingLevelName = NAME_None;
    int32 LevelEntryIndex = INDEX_NONE;
    float LevelEntryElapsed = 0.f;
    void StartLevelEntry(FName LevelName);
    void TickLevelEntry(float Delta);
    UPROPERTY(Transient) TArray<FText> Lines;
    UPROPERTY(Transient) TArray<TObjectPtr<UWidget>> Bubbles;
    UPROPERTY(Transient) TArray<TObjectPtr<URoomDialogueChoiceHandler>> ChoiceHandlers;
    UPROPERTY(Transient) TArray<TObjectPtr<UButton>> ChoiceButtons;
    UPROPERTY(Transient) TMap<TObjectPtr<UWidget>, FMargin> InitialPadding;
    UPROPERTY(Transient) TWeakObjectPtr<APlayerController> InputController;
    FVector2D HintTranslation = FVector2D::ZeroVector;
    FVector2D ComicHintTranslation = FVector2D::ZeroVector;
    FString HistoryKey;
    FName ComicId;
    int32 LineIndex = INDEX_NONE;
    // Typewriter: each line appears character by character; a click while typing shows the whole line.
    FString TypingLine;
    float TypingTime = 0.f;
    int32 TypedChars = 0;
    bool bTyping = false;
    void StartTyping(const FText& Line);
    void FinishTyping();
    void TickTyping(float Delta);
    float BubbleInterval = 0.5f;
    float ComicTime = 0.f;
    float HintTime = 0.f;
    float InstructionTime = 0.f;
    bool bRepeatedInteraction = false;
    bool bSelectionPending = false;
    bool bOwnsInput = false;
    bool bPreviouslyShowedCursor = false;
    // "请先完成前置关卡！" toast: Panel_LockedHint or TXT_LockedHint in WBP_ItemFocus (optional).
    UPROPERTY(Transient) TObjectPtr<UWidget> LockedHint;
    // Series title (TXT_SeriesName), from DA_RoomLevels.Entrances by the item's EntranceId.
    UPROPERTY(Transient) TObjectPtr<UTextBlock> SeriesName;
    float LockedHintLeft = 0.f;  // hold + fade seconds remaining
    bool bCheckedAllLocked = false;
    void ShowLockedHint(float HoldSeconds);
    // IMG_ComicBG replaces IMG_Background during the comic phase (both optional).
    UPROPERTY(Transient) TObjectPtr<UWidget> ComicBackground;
    UPROPERTY(Transient) TObjectPtr<UWidget> RoomBackground;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MosaicMaterial;
    UPROPERTY(Transient) TArray<FRoomComicReveal> Reveals;
    void RevealLayer(UImage* Image, UTexture2D* Texture, bool bKeepDesignerBrush = false);
    void TickReveals(float Delta);
    // Dialogue -> comic: the room behind the UI "sinks into memory" (M_Memory post process: radial blur
    // and white-out), then IMG_ComicBG fades in from the white. Clicks are ignored meanwhile.
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> MemoryMaterial;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MemoryMID;
    UPROPERTY(Transient) TObjectPtr<APostProcessVolume> MemoryVolume;
    float MemoryTime = -1.f;  // < 0: not transitioning
    bool bComicShownByMemory = false;
    // Opened straight into the transition: the whole panel stays hidden and fades in with the comic background.
    bool bMemoryHidesPanel = false;
    void BeginMemoryTransition();
    void TickMemoryTransition(float Delta);
    void EndMemoryTransition();
    // Whole-panel mosaic entrance: the widget tree is wrapped in a retainer box before it is first shown,
    // the retainer runs M_ComicMosaic for MosaicDuration, then retained rendering is switched off.
    UPROPERTY(Transient) TObjectPtr<URetainerBox> EntranceRetainer;
    float EntranceElapsed = -1.f;  // < 0: no entrance playing
    float EntranceScale = 1.f;     // viewport width / 1920, keeps block sizes like the comic layers
    void BeginEntrance();
    // Panel_Choices plays its own mosaic entrance whenever choices appear (runtime retainer around it).
    UPROPERTY(Transient) TObjectPtr<URetainerBox> ChoicesRetainer;
    float ChoicesEntranceElapsed = -1.f;
    // After the last comic layer the choices appear over the comic page, which stays on screen.
    bool bComicUnderChoices = false;
    void WrapChoicesPanel();
    void BeginChoicesEntrance();
    void TickChoicesEntrance(float Delta);
    FVector2D GetViewportSize() const;
    void TickEntrance(float Delta);

    bool BindWidgets();
    bool BuildChoiceButtons();
    void SetPhase(ERoomDialoguePhase NewPhase);
    void StartComic();
    void ShowChoices();
    void SelectChoice(int32 Index);
    void NormalizeOptions();
    void ApplyChoiceBackground();
    // With 3 choices IMG_ChoiceBG_Stretch is stretched down to the top edge of IMG_ChoiceBG_Bottom
    // (measured after layout, so later WBP tweaks keep fitting).
    bool bFitStretchToBottom = false;
    bool bStretchAlignSaved = false;
    TEnumAsByte<EVerticalAlignment> InitialStretchVAlign = VAlign_Fill;
    void FitStretchToBottom();
    void ReleaseInput();
    void MarkFirstInteractionCompleted();
    friend class URoomDialogueChoiceHandler;
};

UCLASS()
class ROOMHOLDRESET_API URoomItemDialogueLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Room Dialogue")
    static URoomItemDialogue* StartItemDialogue(UUserWidget* Widget,
        const TArray<FRoomInteractionSequenceEntry>& InSequence, const TArray<FRoomItemDialogueOption>& InOptions,
        bool bFillCanvas = false);
    UFUNCTION(BlueprintCallable, Category="Room Dialogue")
    static UUserWidget* ShowItemDialogue(APlayerController* PlayerController,
        TSubclassOf<UUserWidget> WidgetClass, AActor* Item);
    UFUNCTION(BlueprintPure, Category="Room Dialogue")
    static URoomItemDialogue* GetItemDialogue(UUserWidget* Widget);
    UFUNCTION(BlueprintCallable, Category="Room Dialogue")
    static void CloseItemDialogue(UUserWidget* Widget);
};
