#include "RoomItemDialogue.h"
#include "RoomMosaicTransition.h"
#include "RoomLevelProgress.h"
#include "RoomSound.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/Overlay.h"
#include "Components/RetainerBox.h"
#include "MainHUDTips.h"
#include "RoomEnding.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "Components/OverlaySlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"
#include "Widgets/SLeafWidget.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomDialogue, Log, All);

namespace
{
    // "请先完成前置关卡！" timings.
    constexpr float LockedClickHintHold = 3.f;  // after clicking a locked level
    constexpr float AllLockedHintHold = 5.f;    // when the choices open with no playable level
    constexpr float LockedHintFadeTime = 0.5f;

    // Comic layer mosaic entrance, tuned in tools/comic_mosaic_preview.html (blocks + coarse-to-fine).
    const TCHAR* ComicMosaicPath = TEXT("/Game/UI/Room/Comic/M_ComicMosaic.M_ComicMosaic");
    constexpr float MosaicDuration = 0.7f;
    constexpr float MosaicBlock = 48.f;     // texels of the 1920x1080 layer
    constexpr int32 MosaicSteps = 5;        // 48 -> 22 -> 11 -> 5 -> 2 -> sharp, equal time each
    constexpr float MosaicSpread = 0.6f;
    constexpr float MosaicFade = 0.12f;
    constexpr float LevelEntryFrameInterval = 0.12f;  // Comic1 S-02...S-10, about 8 fps
    constexpr float TypewriterCharsPerSecond = 25.f;
    // Item dialogue lines are skipped: interacting goes straight from the room into the memory transition
    // and the comic (repeat visits go straight to the choices). Set to false to play the lines again.
    constexpr bool bSkipItemDialogueLines = true;

    // Dialogue -> comic transition with the VFX-010 material (Art/Level0/M_Transition/M_Memory).
    // Its parameters as wired: "Blur Power" = radial zoom blur strength, "Radius" = uniform white added
    // twice after tonemapping (0.5 = white). "Distortion Power" is currently not connected in the material.
    const TCHAR* MemoryPath = TEXT("/Game/Art/Level0/M_Transition/M_Memory.M_Memory");
    constexpr float MemoryInTime = 1.0f;     // room blurs and whitens
    constexpr float MemoryBlurMax = 0.08f;
    constexpr float MemoryWhiteMax = 0.5f;
    constexpr float ComicBGFadeTime = 1.5f;  // comic page fades in over the white
    constexpr float EntranceBlock = 24.f;  // WBP_ItemFocus entrance uses finer blocks than comic layers

    // Snapped pixel size, each step held equally long: Block^(1 - step/Steps), then sharp.
    float MosaicPixelSize(float T, float Block = MosaicBlock)
    {
        const int32 Step = FMath::Min(MosaicSteps, FMath::FloorToInt(T * (MosaicSteps + 1)));
        return Step >= MosaicSteps ? 1.f
            : FMath::Max(1.f, FMath::RoundToFloat(FMath::Pow(Block, 1.f - float(Step) / MosaicSteps)));
    }

    class SRoomAdvanceSurface : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SRoomAdvanceSurface) {} SLATE_EVENT(FSimpleDelegate, OnAdvance) SLATE_END_ARGS()
        void Construct(const FArguments& Args) { OnAdvance = Args._OnAdvance; }
        virtual bool SupportsKeyboardFocus() const override { return true; }
        virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
        virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
            int32 LayerId, const FWidgetStyle&, bool) const override { return LayerId; }
        virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override
        {
            if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
            {
                OnAdvance.ExecuteIfBound();
                return FReply::Handled();
            }
            return FReply::Unhandled();
        }
        virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override
        { return OnMouseButtonDown(Geometry, Event); }
        virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent& Event) override
        {
            if (Event.GetKey() == EKeys::SpaceBar)
            {
                if (!Event.IsRepeat()) OnAdvance.ExecuteIfBound();
                return FReply::Handled();
            }
            return FReply::Unhandled();
        }
    private:
        FSimpleDelegate OnAdvance;
    };

    template<typename T>
    TArray<T> ReadStructArray(UObject* Object, FName Name, UScriptStruct* Type)
    {
        TArray<T> Result;
        FArrayProperty* Array = Object ? FindFProperty<FArrayProperty>(Object->GetClass(), Name) : nullptr;
        FStructProperty* Inner = Array ? CastField<FStructProperty>(Array->Inner) : nullptr;
        if (!Inner || Inner->Struct != Type) return Result;
        FScriptArrayHelper Helper(Array, Array->ContainerPtrToValuePtr<void>(Object));
        for (int32 Index = 0; Index < Helper.Num(); ++Index) Result.Add(*reinterpret_cast<T*>(Helper.GetRawPtr(Index)));
        return Result;
    }

    UObject* ReadObject(UObject* Object, FName Name)
    {
        FObjectPropertyBase* Property = Object ? FindFProperty<FObjectPropertyBase>(Object->GetClass(), Name) : nullptr;
        return Property ? Property->GetObjectPropertyValue_InContainer(Object) : nullptr;
    }

    TArray<FText> ReadLines(UObject* Object, FName Name = TEXT("DialogueLines"))
    {
        TArray<FText> Result;
        FArrayProperty* Array = FindFProperty<FArrayProperty>(Object->GetClass(), Name);
        if (!Array || !CastField<FTextProperty>(Array->Inner)) return Result;
        FScriptArrayHelper Helper(Array, Array->ContainerPtrToValuePtr<void>(Object));
        for (int32 Index = 0; Index < Helper.Num(); ++Index)
            Result.Add(*reinterpret_cast<FText*>(Helper.GetRawPtr(Index)));
        return Result;
    }

    TArray<TObjectPtr<UTexture2D>> ReadLayers(UObject* Object)
    {
        TArray<TObjectPtr<UTexture2D>> Result;
        FArrayProperty* Array = FindFProperty<FArrayProperty>(Object->GetClass(), TEXT("FirstInteractionLayers"));
        FObjectPropertyBase* Inner = Array ? CastField<FObjectPropertyBase>(Array->Inner) : nullptr;
        if (Inner && Inner->PropertyClass->IsChildOf(UTexture2D::StaticClass()))
        {
            FScriptArrayHelper Helper(Array, Array->ContainerPtrToValuePtr<void>(Object));
            for (int32 Index = 0; Index < Helper.Num(); ++Index)
                Result.Add(Cast<UTexture2D>(Inner->GetObjectPropertyValue(Helper.GetRawPtr(Index))));
        }
        else
        {
            for (const auto& Entry : ReadStructArray<FRoomInteractionSequenceEntry>(Object, TEXT("InteractionSequence"),
                FRoomInteractionSequenceEntry::StaticStruct())) Result.Add(Entry.Image);
        }
        return Result;
    }

    FName ReadName(UObject* Object, FName Name)
    {
        if (FNameProperty* P = FindFProperty<FNameProperty>(Object->GetClass(), Name))
            return P->GetPropertyValue_InContainer(Object);
        return NAME_None;
    }

    bool GetPadding(UWidget* Widget, FMargin& Out)
    {
        if (UOverlaySlot* S = Cast<UOverlaySlot>(Widget->Slot)) { Out = S->GetPadding(); return true; }
        if (UVerticalBoxSlot* S = Cast<UVerticalBoxSlot>(Widget->Slot)) { Out = S->GetPadding(); return true; }
        return false;
    }

    void SetPadding(UWidget* Widget, FMargin Value)
    {
        if (UOverlaySlot* S = Cast<UOverlaySlot>(Widget->Slot)) S->SetPadding(Value);
        else if (UVerticalBoxSlot* VerticalSlot = Cast<UVerticalBoxSlot>(Widget->Slot)) VerticalSlot->SetPadding(Value);
    }
}

TSharedRef<SWidget> URoomDialogueAdvanceSurface::RebuildWidget()
{
    return SNew(SRoomAdvanceSurface).OnAdvance(FSimpleDelegate::CreateUObject(OwnerDialogue,
        &URoomItemDialogue::ContinueDialogue));
}

void URoomDialogueChoiceHandler::HandleClicked()
{
    if (IsValid(OwnerDialogue)) OwnerDialogue->SelectChoice(ChoiceIndex);
}

bool URoomItemDialogue::BindWidgets()
{
    UUserWidget* Widget = GetUserWidget();
    Widget->SetIsFocusable(true);
    // The designer's root Overlay may sit inside runtime wrappers (design page, entrance retainer).
    UWidget* RootCandidate = Widget->WidgetTree->RootWidget;
    while (UContentWidget* Wrapper = Cast<UContentWidget>(RootCandidate)) RootCandidate = Wrapper->GetContent();
    UOverlay* Root = Cast<UOverlay>(RootCandidate);
    DialogueText = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("TXT_Dialogue")));
    DialoguePanel = Widget->GetWidgetFromName(TEXT("Panel_Dialogue"));
    ComicPanel = Widget->GetWidgetFromName(TEXT("Panel_Comic"));
    ComicLayers = Cast<UOverlay>(Widget->GetWidgetFromName(TEXT("Overlay_ComicLayers")));
    ChoicesPanel = Widget->GetWidgetFromName(TEXT("Panel_Choices"));
    ChoicesList = Cast<UVerticalBox>(Widget->GetWidgetFromName(TEXT("VB_Choices")));
    AdvanceHint = Widget->GetWidgetFromName(TEXT("IMG_AdvanceHint"));
    ComicAdvanceHint = Widget->GetWidgetFromName(TEXT("IMG_AdvanceHint_2"));
    AdvanceInstruction = Widget->GetWidgetFromName(TEXT("IMG_AdvanceInstruction"));
    if (!Root || !DialogueText || !DialoguePanel || !ComicPanel || !ComicLayers || !ChoicesPanel || !ChoicesList)
    {
        UE_LOG(LogRoomDialogue, Error, TEXT("%s requires an Overlay root, TXT_Dialogue, Panel_Dialogue, Panel_Comic, Overlay_ComicLayers (Overlay), Panel_Choices, VB_Choices (VerticalBox)."), *GetNameSafe(Widget));
        return false;
    }
    ChoiceClass = Cast<UClass>(ReadObject(Widget, TEXT("ChoiceButtonClass")));
    if (!ChoiceClass && ChoicesList->GetChildrenCount() > 0)
        if (UUserWidget* Preview = Cast<UUserWidget>(ChoicesList->GetChildAt(0))) ChoiceClass = Preview->GetClass();
    if (!ChoiceClass || !ChoiceClass->IsChildOf(UUserWidget::StaticClass()))
    {
        UE_LOG(LogRoomDialogue, Error, TEXT("Set WBP_ItemFocus.ChoiceButtonClass to WBP_ChoiceButton."));
        return false;
    }
    if (StarsImages.IsEmpty())
    {
        if (UOverlay* StarsOverlay = Cast<UOverlay>(Widget->GetWidgetFromName(TEXT("Overlay_Stars"))))
        {
            for (int32 Layer = 1; Layer <= 6; ++Layer)
            {
                const FString Path = FString::Printf(TEXT("/Game/UI/Room/UIAssets/WBP_ItemFocus/%d.%d"), Layer, Layer);
                UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path);
                if (!Texture)
                {
                    UE_LOG(LogRoomDialogue, Warning, TEXT("Star texture %s is missing."), *Path);
                    StarsImages.Add(nullptr);
                    continue;
                }
                UImage* StarsImage = Widget->WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(),
                    *FString::Printf(TEXT("RoomRuntimeStars%d"), Layer));
                StarsImages.Add(StarsImage);
                StarsImage->SetBrushFromTexture(Texture);
                StarsImage->SetVisibility(ESlateVisibility::HitTestInvisible);
                UOverlaySlot* StarsSlot = StarsOverlay->AddChildToOverlay(StarsImage);
                StarsSlot->SetHorizontalAlignment(HAlign_Fill);
                StarsSlot->SetVerticalAlignment(VAlign_Fill);
                StarsOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);
            }
        }
        else UE_LOG(LogRoomDialogue, Warning, TEXT("Add Overlay_Stars to WBP_ItemFocus for the star effect."));
    }
    StarsTime = 0.f;
    for (UImage* Image : StarsImages) if (Image) Image->SetRenderOpacity(0.f);
    if (!AdvanceSurface)
    {
        AdvanceSurface = Widget->WidgetTree->ConstructWidget<URoomDialogueAdvanceSurface>(
            URoomDialogueAdvanceSurface::StaticClass(), TEXT("RoomRuntimeAdvanceSurface"));
        AdvanceSurface->OwnerDialogue = this;
        UOverlaySlot* Slot = Root->AddChildToOverlay(AdvanceSurface);
        Slot->SetHorizontalAlignment(HAlign_Fill);
        Slot->SetVerticalAlignment(VAlign_Fill);
        AdvanceSurface->SetVisibility(ESlateVisibility::Collapsed);
    }
    if (UButton* Close = Cast<UButton>(Widget->GetWidgetFromName(TEXT("BTN_CloseWindows"))))
    {
        Close->OnClicked.AddUniqueDynamic(this, &URoomItemDialogue::RequestReturnToRoom);
        URoomSoundSubsystem::BindButton(Close);
        // The full-screen advance surface would swallow the click: move the button above it, keeping its slot.
        UOverlaySlot* CloseSlot = Cast<UOverlaySlot>(Close->Slot);
        if (CloseSlot && Close->GetParent() == Root && Root->GetChildIndex(Close) < Root->GetChildIndex(AdvanceSurface)
            && !Widget->GetCachedWidget().IsValid())
        {
            const FMargin Padding = CloseSlot->GetPadding();
            const EHorizontalAlignment HAlign = CloseSlot->GetHorizontalAlignment();
            const EVerticalAlignment VAlign = CloseSlot->GetVerticalAlignment();
            Root->RemoveChild(Close);
            UOverlaySlot* Top = Root->AddChildToOverlay(Close);
            Top->SetPadding(Padding);
            Top->SetHorizontalAlignment(HAlign);
            Top->SetVerticalAlignment(VAlign);
        }
    }
    Bubbles.Reset();
    for (int32 I = 1; I <= 3; ++I)
    {
        UWidget* Bubble = Widget->GetWidgetFromName(*FString::Printf(TEXT("IMG_Bubble%d"), I));
        Bubbles.Add(Bubble);
        if (Bubble) Bubble->SetVisibility(ESlateVisibility::Hidden);
    }
    for (FName Name : { FName(TEXT("IMG_ChoiceBG_Stretch")), FName(TEXT("IMG_ChoiceBG_Bottom")) })
    {
        if (UWidget* Image = Widget->GetWidgetFromName(Name))
        {
            FMargin Padding;
            if (!InitialPadding.Contains(Image) && GetPadding(Image, Padding)) InitialPadding.Add(Image, Padding);
        }
    }
    if (AdvanceHint) HintTranslation = AdvanceHint->GetRenderTransform().Translation;
    if (ComicAdvanceHint) ComicHintTranslation = ComicAdvanceHint->GetRenderTransform().Translation;
    RoomBackground = Widget->GetWidgetFromName(TEXT("IMG_Background"));
    ComicBackground = Widget->GetWidgetFromName(TEXT("IMG_ComicBG"));
    if (RoomBackground) RoomBackground->SetVisibility(ESlateVisibility::HitTestInvisible);
    if (ComicBackground) ComicBackground->SetVisibility(ESlateVisibility::Collapsed);
    if (!MosaicMaterial) MosaicMaterial = LoadObject<UMaterialInterface>(nullptr, ComicMosaicPath);
    if (!MemoryMaterial) MemoryMaterial = LoadObject<UMaterialInterface>(nullptr, MemoryPath);
    Reveals.Reset();
    bTyping = false;
    WrapChoicesPanel();
    BeginEntrance();
    if (UWidget* OldButton = Widget->GetWidgetFromName(TEXT("BTN_Continue")))
        OldButton->SetVisibility(ESlateVisibility::Collapsed);
    LockedHint = Widget->GetWidgetFromName(TEXT("Panel_LockedHint"));
    if (!LockedHint) LockedHint = Widget->GetWidgetFromName(TEXT("TXT_LockedHint"));
    // Hidden, not Collapsed: it shares a VerticalBox with Panel_Choices, which must not jump.
    if (LockedHint) LockedHint->SetVisibility(ESlateVisibility::Hidden);
    LockedHintLeft = 0.f;
    bCheckedAllLocked = false;
    // Hidden until an entrance with a configured series name fills it.
    SeriesName = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("TXT_SeriesName")));
    if (SeriesName) SeriesName->SetVisibility(ESlateVisibility::Collapsed);
    return true;
}

void URoomItemDialogue::ShowLockedHint(float HoldSeconds)
{
    if (!LockedHint)
    {
        UE_LOG(LogRoomDialogue, Warning, TEXT("%s: add Panel_LockedHint or TXT_LockedHint (Is Variable) for the locked-level hint."), *GetNameSafe(GetUserWidget()));
        return;
    }
    // Clicking again restarts the hold instead of stacking.
    LockedHintLeft = HoldSeconds + LockedHintFadeTime;
    LockedHint->SetRenderOpacity(1.f);
    LockedHint->SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool URoomItemDialogue::WillPlayComic(AActor* Item)
{
    if (!IsValid(Item)) return false;
    // Comic layers: same sources as StartForItem.
    bool bHasComic = false;
    if (URoomComicSequence* Comic = Cast<URoomComicSequence>(ReadObject(Item, TEXT("ComicSequence"))))
        bHasComic = Comic->Layers.ContainsByPredicate([](const TObjectPtr<UTexture2D>& T) { return IsValid(T); });
    else
        bHasComic = ReadLayers(Item).ContainsByPredicate([](const TObjectPtr<UTexture2D>& T) { return IsValid(T); });
    if (!bHasComic) return false;
    // Repeated interaction: same test as StartForItem.
    const FName ExplicitId = ReadName(Item, TEXT("InteractionId"));
    const FString Key = UGameplayStatics::GetCurrentLevelName(Item, true) + TEXT(":")
        + (ExplicitId.IsNone() ? Item->GetName() : ExplicitId.ToString());
    UGameInstance* GameInstance = Item->GetGameInstance();
    URoomInteractionHistory* History = GameInstance ? GameInstance->GetSubsystem<URoomInteractionHistory>() : nullptr;
    FBoolProperty* Seen = FindFProperty<FBoolProperty>(Item->GetClass(), TEXT("HasTriggeredBefore"));
    const URoomLevelProgress* SavedProgress = URoomLevelProgressLibrary::GetRoomLevelProgress(Item);
    const bool bRepeated = (History && History->Contains(Key)) || (Seen && Seen->GetPropertyValue_InContainer(Item))
        || (SavedProgress && SavedProgress->HasSeenInteraction(Key, ReadName(Item, TEXT("EntranceId"))));
    return !bRepeated;
}

bool URoomItemDialogue::StartForItem(AActor* Item)
{
    if (!IsValid(Item) || !URoomLevelProgressLibrary::IsItemEntranceOpen(Item) || !BindWidgets()) return false;
    SourceItem = Item;
    Lines = ReadLines(Item);
    ComicId = ReadName(Item, TEXT("ComicId"));
    BubbleInterval = 0.5f;
    LevelEntryFrames.Reset();
    LevelEntryImage = nullptr;
    LevelEntryIndex = INDEX_NONE;
    PendingLevelName = NAME_None;
    if (URoomComicSequence* Comic = Cast<URoomComicSequence>(ReadObject(Item, TEXT("ComicSequence"))))
    {
        Layers = Comic->Layers;
        LevelEntryFrames = Comic->LevelEntryFrames;
        ComicId = Comic->ComicId;
        // Slow down existing assets as well as new ones without rewriting their authored data.
        BubbleInterval = 2.f * FMath::Max(0.05f, Comic->BubbleInterval);
    }
    else Layers = ReadLayers(Item);
    const int32 OriginalCount = Layers.Num();
    Layers.RemoveAll([](const TObjectPtr<UTexture2D>& Texture) { return !IsValid(Texture); });
    if (Layers.Num() != OriginalCount) UE_LOG(LogRoomDialogue, Warning, TEXT("%s: skipped empty comic layer entries."), *GetNameSafe(Item));

    FName ExplicitId = ReadName(Item, TEXT("InteractionId"));
    HistoryKey = UGameplayStatics::GetCurrentLevelName(Item, true) + TEXT(":")
        + (ExplicitId.IsNone() ? Item->GetName() : ExplicitId.ToString());
    UGameInstance* GameInstance = Item->GetGameInstance();
    URoomInteractionHistory* History = GameInstance ? GameInstance->GetSubsystem<URoomInteractionHistory>() : nullptr;
    FBoolProperty* Seen = FindFProperty<FBoolProperty>(Item->GetClass(), TEXT("HasTriggeredBefore"));
    // Seen this session, or in this save (persisted; an entrance already played also counts).
    const FName EntranceId = ReadName(Item, TEXT("EntranceId"));
    const URoomLevelProgress* SavedProgress = URoomLevelProgressLibrary::GetRoomLevelProgress(Item);
    bRepeatedInteraction = (History && History->Contains(HistoryKey)) || (Seen && Seen->GetPropertyValue_InContainer(Item))
        || (SavedProgress && SavedProgress->HasSeenInteraction(HistoryKey, EntranceId));
    if (bRepeatedInteraction) Lines = ReadLines(Item, TEXT("RepeatDialogueLines"));
    Options = ReadStructArray<FRoomItemDialogueOption>(Item,
        bRepeatedInteraction ? TEXT("RepeatDialogueOptions") : TEXT("FirstDialogueOptions"), FRoomItemDialogueOption::StaticStruct());
    if (bRepeatedInteraction && Options.IsEmpty())
        Options = ReadStructArray<FRoomItemDialogueOption>(Item, TEXT("FirstDialogueOptions"), FRoomItemDialogueOption::StaticStruct());
    // Opt in per entrance. Existing manually authored options remain supported.
    URoomLevelProgress* Progress = GameInstance ? GameInstance->GetSubsystem<URoomLevelProgress>() : nullptr;
    if (!EntranceId.IsNone() && Progress && Progress->GetCatalog())
    {
        const FRoomEntranceDefinition* Entrance = Progress->GetCatalog()->Entrances.FindByPredicate(
            [EntranceId](const FRoomEntranceDefinition& E) { return E.EntranceId == EntranceId; });
        if (SeriesName && Entrance && !Entrance->DisplayName.IsEmpty())
        {
            SeriesName->SetText(Entrance->DisplayName);
            SeriesName->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
        Options.Reset();
        for (const FRoomLevelDefinition& Level : Progress->GetCatalog()->Levels)
        {
            if (Level.EntranceId != EntranceId) continue;
            FRoomItemDialogueOption Option;
            Option.LevelName = *Level.Map.ToSoftObjectPath().GetLongPackageName();
            Option.bLocked = !Progress->IsLevelUnlocked(Level.LevelId);
            Option.Label = Level.Label;
            Option.StatusLabel = Progress->GetLevelStatusText(Level.LevelId);
            Options.Add(Option);
        }
    }
    if (bSkipItemDialogueLines) Lines.Reset();
    NormalizeOptions();
    if (!BuildChoiceButtons()) return false;
    ComicLayers->ClearChildren();
    SequenceIndex = INDEX_NONE;
    LineIndex = INDEX_NONE;
    bSelectionPending = false;
    if (!Lines.IsEmpty())
    {
        LineIndex = 0;
        SetPhase(ERoomDialoguePhase::Dialogue);
        StartTyping(Lines[0]);
    }
    else if (bRepeatedInteraction) ShowChoices();
    else StartComic();
    return true;
}

bool URoomItemDialogue::Start(const TArray<FRoomInteractionSequenceEntry>& InSequence,
    const TArray<FRoomItemDialogueOption>& InOptions, bool bFillCanvas)
{
    if (!BindWidgets()) return false;
    if (!bFillCanvas) UE_LOG(LogRoomDialogue, Warning, TEXT("The new Overlay comic layout fills the authored canvas; legacy AnchorPercent/Size are no longer used."));
    SourceItem = nullptr;
    HistoryKey.Reset();
    ComicId = NAME_None;
    bRepeatedInteraction = false;
    Lines.Reset();
    Layers.Reset();
    LevelEntryFrames.Reset();
    LevelEntryImage = nullptr;
    LevelEntryIndex = INDEX_NONE;
    PendingLevelName = NAME_None;
    for (const auto& Entry : InSequence) if (IsValid(Entry.Image)) Layers.Add(Entry.Image);
    Options = InOptions;
    NormalizeOptions();
    if (!BuildChoiceButtons()) return false;
    StartComic();
    return true;
}

void URoomItemDialogue::NormalizeOptions()
{
    Options.RemoveAll([this](const FRoomItemDialogueOption& Option)
    {
        const bool Invalid = (Option.bReplayComic && Option.bReturnToRoom)
            || (!Option.bReplayComic && !Option.bReturnToRoom && Option.LevelName.IsNone())
            || (Option.bReplayComic && Layers.IsEmpty());
        if (Invalid) UE_LOG(LogRoomDialogue, Warning, TEXT("Skipped invalid/empty option: %s"), *Option.Label.ToString());
        return Invalid;
    });
    if (bRepeatedInteraction && !Layers.IsEmpty() && !Options.ContainsByPredicate([](const auto& O) { return O.bReplayComic; }))
    {
        FRoomItemDialogueOption Replay;
        Replay.bReplayComic = true;
        Replay.Label = FText::FromString(TEXT("回溯漫画"));
        Options.Insert(Replay, 0);
    }
    if (!Options.ContainsByPredicate([](const auto& O) { return O.bReturnToRoom; }))
    {
        FRoomItemDialogueOption Return;
        Return.bReturnToRoom = true;
        Return.Label = FText::FromString(TEXT("返回房间"));
        Options.Add(Return);
    }
    for (auto& Option : Options)
    {
        if (!Option.Label.IsEmpty()) continue;
        Option.Label = FText::FromString(Option.bReplayComic ? TEXT("回溯漫画") : Option.bReturnToRoom
            ? TEXT("返回房间") : TEXT("进入关卡：") + Option.LevelName.ToString());
    }
}

bool URoomItemDialogue::BuildChoiceButtons()
{
    // Preview rows are replaced, not appended to. Their fonts and artwork live in ChoiceClass.
    ChoicesList->ClearChildren();
    ChoiceHandlers.Reset();
    ChoiceButtons.Reset();
    for (int32 Index = 0; Index < Options.Num(); ++Index)
    {
        UUserWidget* Row = CreateWidget<UUserWidget>(GetUserWidget(), ChoiceClass);
        UButton* Button = Row ? Cast<UButton>(Row->GetWidgetFromName(TEXT("BTN_Choice"))) : nullptr;
        UTextBlock* Label = Row ? Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("TXT_Label"))) : nullptr;
        if (!Button || !Label)
        {
            UE_LOG(LogRoomDialogue, Error, TEXT("ChoiceButtonClass needs BTN_Choice (Button) and TXT_Label (TextBlock)."));
            ChoicesList->ClearChildren();
            return false;
        }
        Label->SetText(Options[Index].Label);
        // Rows without progress (return / replay) must not show the designer's preview text.
        if (Options[Index].StatusLabel.IsEmpty())
        {
            if (UWidget* Status = Row->GetWidgetFromName(TEXT("TXT_Progress"))) Status->SetVisibility(ESlateVisibility::Collapsed);
        }
        else
        {
            UTextBlock* Status = Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("TXT_Progress")));
            if (!Status)
            {
                UPanelWidget* Parent = Label->GetParent();
                if (!Parent) return false;
                Label->RemoveFromParent();
                UHorizontalBox* Layout = Row->WidgetTree->ConstructWidget<UHorizontalBox>();
                Parent->AddChild(Layout);
                if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(Layout->Slot))
                {
                    OverlaySlot->SetHorizontalAlignment(HAlign_Fill);
                    OverlaySlot->SetVerticalAlignment(VAlign_Fill);
                }
                UHorizontalBoxSlot* NameSlot = Layout->AddChildToHorizontalBox(Label);
                NameSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
                NameSlot->SetHorizontalAlignment(HAlign_Fill);
                NameSlot->SetVerticalAlignment(VAlign_Center);
                NameSlot->SetPadding(FMargin(16.f, 0.f, 12.f, 0.f));
                Status = Row->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TXT_Progress"));
                FSlateFontInfo Font = Label->GetFont();
                if (UFont* MixedFont = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Room/Fonts/IPix_HeiPunctuation_Font.IPix_HeiPunctuation_Font")))
                    Font.FontObject = MixedFont;
                Status->SetFont(Font);
                Status->SetColorAndOpacity(Label->GetColorAndOpacity());
                UHorizontalBoxSlot* StatusSlot = Layout->AddChildToHorizontalBox(Status);
                StatusSlot->SetHorizontalAlignment(HAlign_Right);
                StatusSlot->SetVerticalAlignment(VAlign_Center);
                StatusSlot->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
            }
            Status->SetJustification(ETextJustify::Right);
            Status->SetText(Options[Index].StatusLabel);
            Status->SetVisibility(ESlateVisibility::HitTestInvisible);
        }
        // Locked rows stay clickable (they explain why they are locked) but look greyed out.
        Button->SetIsEnabled(true);
        if (Options[Index].bLocked) Row->SetRenderOpacity(0.45f);
        Label->SetVisibility(ESlateVisibility::HitTestInvisible);
        if (UWidget* Image = Row->GetWidgetFromName(TEXT("IMG_ButtonBackground"))) Image->SetVisibility(ESlateVisibility::HitTestInvisible);
        UVerticalBoxSlot* Slot = ChoicesList->AddChildToVerticalBox(Row);
        Slot->SetHorizontalAlignment(HAlign_Fill);
        Slot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
        URoomDialogueChoiceHandler* Handler = NewObject<URoomDialogueChoiceHandler>(this);
        Handler->OwnerDialogue = this;
        Handler->ChoiceIndex = Index;
        Button->OnClicked.AddDynamic(Handler, &URoomDialogueChoiceHandler::HandleClicked);
        URoomSoundSubsystem::BindButton(Button, true);
        ChoiceHandlers.Add(Handler);
        ChoiceButtons.Add(Button);
    }
    ApplyChoiceBackground();
    return true;
}

void URoomItemDialogue::ApplyChoiceBackground()
{
    // Always start from the designer's values so switching 4 -> 2 restores the original layout.
    for (const auto& Pair : InitialPadding) SetPadding(Pair.Key, Pair.Value);
    auto SetTop = [this](FName Name, float Top)
    {
        if (UWidget* W = GetUserWidget()->GetWidgetFromName(Name))
        {
            if (const FMargin* Initial = InitialPadding.Find(W))
            {
                FMargin Padding = *Initial;
                Padding.Top = Top;
                SetPadding(W, Padding);
            }
        }
    };
    const int32 Count = Options.Num();
    if (Count == 3) SetTop(TEXT("IMG_ChoiceBG_Stretch"), 50.f);
    // Only 3 choices fit the stretch to the bottom piece; other counts keep the designer's alignment.
    bFitStretchToBottom = Count == 3;
    UWidget* Stretch = GetUserWidget()->GetWidgetFromName(TEXT("IMG_ChoiceBG_Stretch"));
    if (UOverlaySlot* StretchSlot = Stretch ? Cast<UOverlaySlot>(Stretch->Slot) : nullptr)
    {
        if (!bStretchAlignSaved) { InitialStretchVAlign = StretchSlot->GetVerticalAlignment(); bStretchAlignSaved = true; }
        StretchSlot->SetVerticalAlignment(bFitStretchToBottom ? VAlign_Fill : InitialStretchVAlign.GetValue());
    }
    if (Count == 5)
    {
        SetTop(TEXT("IMG_ChoiceBG_Stretch"), 90.f);
        SetTop(TEXT("IMG_ChoiceBG_Bottom"), 90.f);
    }
    else if (Count >= 4)
    {
        // Keep the provisional layout for counts above the approved 2/3/4/5 designs.
        const float Extra = 40.f * (Count - 4);
        SetTop(TEXT("IMG_ChoiceBG_Stretch"), 90.f + Extra);
        SetTop(TEXT("IMG_ChoiceBG_Bottom"), 70.f + Extra);
    }
}

void URoomItemDialogue::FitStretchToBottom()
{
    UWidget* Stretch = GetUserWidget()->GetWidgetFromName(TEXT("IMG_ChoiceBG_Stretch"));
    UWidget* Bottom = GetUserWidget()->GetWidgetFromName(TEXT("IMG_ChoiceBG_Bottom"));
    UOverlaySlot* StretchSlot = Stretch ? Cast<UOverlaySlot>(Stretch->Slot) : nullptr;
    UWidget* Container = Stretch ? Stretch->GetParent() : nullptr;
    if (!StretchSlot || !Bottom || !Container) return;
    const FGeometry& Area = Container->GetCachedGeometry();
    const FGeometry& BottomGeo = Bottom->GetCachedGeometry();
    if (Area.GetLocalSize().Y <= 0.f || BottomGeo.GetLocalSize().Y <= 0.f) return;  // not laid out yet
    // Distance from the bottom piece's top edge to the container's bottom = the stretch's bottom padding,
    // minus a small overlap: the stretch slides under the bottom piece (drawn above it) so pixel snapping
    // or transparent edge rows never leave a seam between them.
    constexpr float SeamOverlap = 4.f;
    const float BottomTop = Area.AbsoluteToLocal(BottomGeo.GetAbsolutePosition()).Y;
    const float Wanted = FMath::Max(0.f, Area.GetLocalSize().Y - BottomTop - SeamOverlap);
    FMargin Padding = StretchSlot->GetPadding();
    if (FMath::Abs(Padding.Bottom - Wanted) < 0.5f) return;
    Padding.Bottom = Wanted;
    StretchSlot->SetPadding(Padding);
}

void URoomItemDialogue::SetPhase(ERoomDialoguePhase NewPhase)
{
    const ERoomDialoguePhase PreviousPhase = Phase;
    Phase = NewPhase;
    bChoicesVisible = Phase == ERoomDialoguePhase::Choices;
    bComicUnderChoices = bChoicesVisible && (PreviousPhase == ERoomDialoguePhase::Comic
        || PreviousPhase == ERoomDialoguePhase::LevelEntry
        || (PreviousPhase == ERoomDialoguePhase::Choices && bComicUnderChoices));
    const bool bComicShown = Phase == ERoomDialoguePhase::Comic || Phase == ERoomDialoguePhase::LevelEntry || bComicUnderChoices;
    const bool Reading = Phase == ERoomDialoguePhase::Dialogue || Phase == ERoomDialoguePhase::Comic;
    DialoguePanel->SetVisibility(Phase == ERoomDialoguePhase::Dialogue ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    ComicPanel->SetVisibility(bComicShown ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    if (ComicBackground)
    {
        ComicBackground->SetVisibility(bComicShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (RoomBackground) RoomBackground->SetVisibility(bComicShown ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
        // The comic background arrives with the same mosaic as the comic layers (once, on entering the comic).
        if (Phase == ERoomDialoguePhase::Comic && PreviousPhase != ERoomDialoguePhase::Comic && !bComicShownByMemory)
            if (UImage* Image = Cast<UImage>(ComicBackground))
                if (UTexture2D* Texture = Cast<UTexture2D>(Image->GetBrush().GetResourceObject()))
                    RevealLayer(Image, Texture, true);
    }
    ChoicesPanel->SetVisibility(bChoicesVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    AdvanceSurface->SetVisibility(Reading ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    HintTime = 0.f;
    InstructionTime = 0.f;
    if (AdvanceInstruction)
    {
        AdvanceInstruction->SetVisibility(Reading ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        AdvanceInstruction->SetRenderOpacity(0.f);
    }
    if (AdvanceHint)
    {
        // The "next" arrow belongs to dialogue only; comics advance without it.
        AdvanceHint->SetVisibility(Phase == ERoomDialoguePhase::Dialogue ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        AdvanceHint->SetRenderTranslation(HintTranslation);
    }
    if (ComicAdvanceHint)
    {
        ComicAdvanceHint->SetVisibility(Phase == ERoomDialoguePhase::Comic ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        ComicAdvanceHint->SetRenderTranslation(ComicHintTranslation);
    }
    if (bOwnsInput)
    {
        if (Reading) AdvanceSurface->SetUserFocus(InputController.Get());
        // Keep held Space from pressing a newly focused option after advancing the last page.
        // Players can still Tab to the buttons or click them normally.
        else if (bChoicesVisible) GetUserWidget()->SetUserFocus(InputController.Get());
    }
}

void URoomItemDialogue::BeginMemoryTransition()
{
    UWorld* World = GetUserWidget()->GetWorld();
    MemoryMID = World ? UMaterialInstanceDynamic::Create(MemoryMaterial, this) : nullptr;
    if (!MemoryMID) { SetPhase(ERoomDialoguePhase::Comic); return; }
    MemoryMID->SetScalarParameterValue(TEXT("Blur Power"), 0.f);
    MemoryMID->SetScalarParameterValue(TEXT("Radius"), 0.f);
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    MemoryVolume = World->SpawnActor<APostProcessVolume>(Params);
    if (MemoryVolume)
    {
        MemoryVolume->bUnbound = true;
        MemoryVolume->Priority = 100.f;
        MemoryVolume->Settings.AddBlendable(MemoryMID, 1.f);
    }
    // Opened straight into the transition (no dialogue): the panel's own mosaic entrance is dropped and the
    // whole panel stays invisible, then fades in together with the comic background.
    bMemoryHidesPanel = Phase == ERoomDialoguePhase::Closed;
    if (bMemoryHidesPanel)
    {
        if (EntranceRetainer)
        {
            EntranceRetainer->SetEffectMaterial(nullptr);
            EntranceRetainer->SetRetainRendering(false);
        }
        EntranceElapsed = -1.f;
        GetUserWidget()->SetRenderOpacity(0.f);
    }
    // Clear the dialogue off the screen so the whole room is seen sinking into memory.
    bTyping = false;
    DialoguePanel->SetVisibility(ESlateVisibility::Collapsed);
    // Opened straight into the transition: no phase was set yet, so hide the other panels' designer state too.
    ComicPanel->SetVisibility(ESlateVisibility::Collapsed);
    ChoicesPanel->SetVisibility(ESlateVisibility::Collapsed);
    ComicBackground->SetVisibility(ESlateVisibility::Collapsed);
    if (ComicAdvanceHint) ComicAdvanceHint->SetVisibility(ESlateVisibility::Collapsed);
    if (AdvanceHint) AdvanceHint->SetVisibility(ESlateVisibility::Collapsed);
    if (AdvanceInstruction) AdvanceInstruction->SetVisibility(ESlateVisibility::Collapsed);
    MemoryTime = 0.f;
}

void URoomItemDialogue::TickMemoryTransition(float Delta)
{
    if (MemoryTime < 0.f || !MemoryMID) return;
    MemoryTime += Delta;
    if (MemoryTime < MemoryInTime)
    {
        const float A = MemoryTime / MemoryInTime;
        // Blur builds from the start; the white takes over in the second half.
        MemoryMID->SetScalarParameterValue(TEXT("Blur Power"), MemoryBlurMax * A * A);
        const float W = FMath::Clamp((A - 0.35f) / 0.65f, 0.f, 1.f);
        MemoryMID->SetScalarParameterValue(TEXT("Radius"), MemoryWhiteMax * W * W);
        return;
    }
    if (!bComicShownByMemory)
    {
        // Fully white: enter the comic and let the background emerge from the white.
        MemoryMID->SetScalarParameterValue(TEXT("Blur Power"), MemoryBlurMax);
        MemoryMID->SetScalarParameterValue(TEXT("Radius"), MemoryWhiteMax);
        bComicShownByMemory = true;
        SetPhase(ERoomDialoguePhase::Comic);
        ComicBackground->SetRenderOpacity(0.f);
    }
    const float Fade = FMath::Clamp((MemoryTime - MemoryInTime) / ComicBGFadeTime, 0.f, 1.f);
    if (bMemoryHidesPanel)
    {
        // Panel and comic background arrive as one.
        ComicBackground->SetRenderOpacity(1.f);
        GetUserWidget()->SetRenderOpacity(Fade);
    }
    else ComicBackground->SetRenderOpacity(Fade);
    if (Fade >= 1.f) EndMemoryTransition();
}

void URoomItemDialogue::EndMemoryTransition()
{
    if (MemoryVolume) MemoryVolume->Destroy();
    MemoryVolume = nullptr;
    MemoryMID = nullptr;
    MemoryTime = -1.f;
    bComicShownByMemory = false;
    if (ComicBackground) ComicBackground->SetRenderOpacity(1.f);
    if (bMemoryHidesPanel && GetUserWidget()) GetUserWidget()->SetRenderOpacity(1.f);
    bMemoryHidesPanel = false;
}

void URoomItemDialogue::StartComic()
{
    LevelEntryIndex = INDEX_NONE;
    LevelEntryImage = nullptr;
    ComicLayers->ClearChildren();
    Reveals.Reset();
    SequenceIndex = INDEX_NONE;
    ComicTime = 0.f;
    for (UWidget* Bubble : Bubbles) if (Bubble) Bubble->SetVisibility(ESlateVisibility::Hidden);
    if (Layers.IsEmpty()) { ShowChoices(); return; }
    // Coming out of the dialogue: sink the room into memory first; the transition then enters the comic.
    // Replays (from the choices) keep the mosaic background.
    if ((Phase == ERoomDialoguePhase::Dialogue || Phase == ERoomDialoguePhase::Closed) && MemoryMaterial && ComicBackground)
    {
        BeginMemoryTransition();
        return;
    }
    SetPhase(ERoomDialoguePhase::Comic);
    // With IMG_ComicBG this click only brings in the comic background; layers follow one per click.
    // Without it, the first layer is revealed right away as before.
    if (!ComicBackground) ContinueDialogue();
}

void URoomItemDialogue::ContinueDialogue()
{
    if (bSelectionPending || MemoryTime >= 0.f) return;
    if (Phase == ERoomDialoguePhase::Dialogue)
    {
        // First click completes a line still being typed; the next one moves on.
        if (bTyping) FinishTyping();
        else if (Lines.IsValidIndex(LineIndex + 1)) StartTyping(Lines[++LineIndex]);
        else if (bRepeatedInteraction) ShowChoices();
        else StartComic();
        return;
    }
    if (Phase != ERoomDialoguePhase::Comic) return;
    if (!Layers.IsValidIndex(SequenceIndex + 1)) { ShowChoices(); return; }
    UImage* Image = GetUserWidget()->WidgetTree->ConstructWidget<UImage>();
    Image->SetVisibility(ESlateVisibility::HitTestInvisible);
    UOverlaySlot* Slot = ComicLayers->AddChildToOverlay(Image);
    Slot->SetHorizontalAlignment(HAlign_Fill);
    Slot->SetVerticalAlignment(VAlign_Fill);
    RevealLayer(Image, Layers[++SequenceIndex]);
}

void URoomItemDialogue::RevealLayer(UImage* Image, UTexture2D* Texture, bool bKeepDesignerBrush)
{
    const FSlateBrush OriginalBrush = Image->GetBrush();
    UMaterialInstanceDynamic* Mosaic = MosaicMaterial ? UMaterialInstanceDynamic::Create(MosaicMaterial, this) : nullptr;
    if (!Mosaic)
    {
        if (!bKeepDesignerBrush) Image->SetBrushFromTexture(Texture);  // material missing: plain cut, as before
        return;
    }
    Mosaic->SetTextureParameterValue(TEXT("Tex"), Texture);
    Mosaic->SetScalarParameterValue(TEXT("TexWidth"), Texture->GetSizeX());
    Mosaic->SetScalarParameterValue(TEXT("TexHeight"), Texture->GetSizeY());
    Mosaic->SetScalarParameterValue(TEXT("Block"), MosaicBlock);
    Mosaic->SetScalarParameterValue(TEXT("Spread"), MosaicSpread);
    Mosaic->SetScalarParameterValue(TEXT("Fade"), MosaicFade);
    Mosaic->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 100.f));  // new block order per layer
    Mosaic->SetScalarParameterValue(TEXT("Progress"), 0.f);
    Mosaic->SetScalarParameterValue(TEXT("PixelSize"), MosaicBlock);
    Image->SetBrushFromMaterial(Mosaic);
    FRoomComicReveal& Reveal = Reveals.AddDefaulted_GetRef();
    Reveal.Image = Image;
    Reveal.Material = Mosaic;
    Reveal.Texture = Texture;
    Reveal.OriginalBrush = OriginalBrush;
    Reveal.bRestoreBrush = bKeepDesignerBrush;
}

void URoomItemDialogue::TickReveals(float Delta)
{
    for (int32 I = Reveals.Num() - 1; I >= 0; --I)
    {
        FRoomComicReveal& Reveal = Reveals[I];
        Reveal.Elapsed += Delta;
        const float T = FMath::Clamp(Reveal.Elapsed / MosaicDuration, 0.f, 1.f);
        if (T >= 1.f || !IsValid(Reveal.Image))
        {
            // Finished: back to the plain texture, no per-frame material cost.
            if (IsValid(Reveal.Image))
            {
                if (Reveal.bRestoreBrush) Reveal.Image->SetBrush(Reveal.OriginalBrush);
                else Reveal.Image->SetBrushFromTexture(Reveal.Texture);
            }
            Reveals.RemoveAt(I);
            continue;
        }
        Reveal.Material->SetScalarParameterValue(TEXT("Progress"), T);
        Reveal.Material->SetScalarParameterValue(TEXT("PixelSize"), MosaicPixelSize(T));
    }
}

void URoomItemDialogue::StartTyping(const FText& Line)
{
    TypingLine = Line.ToString();
    TypingTime = 0.f;
    TypedChars = 0;
    bTyping = !TypingLine.IsEmpty();
    DialogueText->SetText(FText::GetEmpty());
}

void URoomItemDialogue::FinishTyping()
{
    bTyping = false;
    TypedChars = TypingLine.Len();
    DialogueText->SetText(FText::FromString(TypingLine));
}

void URoomItemDialogue::TickTyping(float Delta)
{
    // The first line waits until the panel's mosaic entrance has finished.
    if (!bTyping || EntranceElapsed >= 0.f) return;
    TypingTime += Delta;
    const int32 Count = FMath::Min(TypingLine.Len(), FMath::FloorToInt(TypingTime * TypewriterCharsPerSecond));
    if (Count != TypedChars)
    {
        TypedChars = Count;
        DialogueText->SetText(FText::FromString(TypingLine.Left(Count)));
    }
    if (Count >= TypingLine.Len()) bTyping = false;
}

void URoomItemDialogue::BeginEntrance()
{
    UUserWidget* Widget = GetUserWidget();
    // The tree can only be re-rooted before its Slate widget exists (Show Item Dialogue creates a fresh
    // widget per opening, so this holds every time). Already-shown widgets simply skip the entrance.
    if (!MosaicMaterial || !Widget || Widget->GetCachedWidget().IsValid() || EntranceRetainer) return;
    UOverlay* Root = Cast<UOverlay>(Widget->WidgetTree->RootWidget);
    if (!Root) return;
    EntranceRetainer = Widget->WidgetTree->ConstructWidget<URetainerBox>(URetainerBox::StaticClass(), TEXT("RoomRuntimeEntranceRetainer"));
    Widget->WidgetTree->RootWidget = EntranceRetainer;
    EntranceRetainer->SetContent(Root);
    EntranceRetainer->SetTextureParameter(TEXT("Tex"));
    EntranceRetainer->SetEffectMaterial(MosaicMaterial);

    const FVector2D Viewport = GetViewportSize();
    EntranceScale = FMath::Max(0.25f, Viewport.X / 1920.f);
    if (UMaterialInstanceDynamic* Mosaic = EntranceRetainer->GetEffectMaterial())
    {
        Mosaic->SetScalarParameterValue(TEXT("TexWidth"), Viewport.X);
        Mosaic->SetScalarParameterValue(TEXT("TexHeight"), Viewport.Y);
        Mosaic->SetScalarParameterValue(TEXT("Block"), EntranceBlock * EntranceScale);
        Mosaic->SetScalarParameterValue(TEXT("Spread"), MosaicSpread);
        Mosaic->SetScalarParameterValue(TEXT("Fade"), MosaicFade);
        Mosaic->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 100.f));
        Mosaic->SetScalarParameterValue(TEXT("Progress"), 0.f);
        Mosaic->SetScalarParameterValue(TEXT("PixelSize"), EntranceBlock * EntranceScale);
    }
    EntranceElapsed = 0.f;
}

void URoomItemDialogue::TickEntrance(float Delta)
{
    if (EntranceElapsed < 0.f || !EntranceRetainer) return;
    EntranceElapsed += Delta;
    const float T = FMath::Clamp(EntranceElapsed / MosaicDuration, 0.f, 1.f);
    if (T >= 1.f)
    {
        // Done: draw the panel directly again, no render target or effect each frame.
        EntranceRetainer->SetEffectMaterial(nullptr);
        EntranceRetainer->SetRetainRendering(false);
        EntranceElapsed = -1.f;
        return;
    }
    if (UMaterialInstanceDynamic* Mosaic = EntranceRetainer->GetEffectMaterial())
    {
        // The render target is the retainer's on-screen size (the scaled design page), keep blocks square.
        const FVector2D Size = EntranceRetainer->GetCachedGeometry().GetAbsoluteSize();
        if (Size.X > 1.f && Size.Y > 1.f)
        {
            Mosaic->SetScalarParameterValue(TEXT("TexWidth"), Size.X);
            Mosaic->SetScalarParameterValue(TEXT("TexHeight"), Size.Y);
        }
        Mosaic->SetScalarParameterValue(TEXT("Progress"), T);
        Mosaic->SetScalarParameterValue(TEXT("PixelSize"), FMath::Max(1.f, MosaicPixelSize(T, EntranceBlock) * EntranceScale));
    }
}

FVector2D URoomItemDialogue::GetViewportSize() const
{
    FVector2D Viewport(1920.f, 1080.f);
    if (const UUserWidget* Widget = GetUserWidget())
        if (UWorld* World = Widget->GetWorld())
            if (UGameViewportClient* Client = World->GetGameViewport()) Client->GetViewportSize(Viewport);
    return Viewport;
}

void URoomItemDialogue::WrapChoicesPanel()
{
    if (!MosaicMaterial || !ChoicesPanel || ChoicesRetainer) return;
    if (URetainerBox* Existing = Cast<URetainerBox>(ChoicesPanel->GetParent())) { ChoicesRetainer = Existing; return; }
    UPanelWidget* Parent = ChoicesPanel->GetParent();
    if (!Parent || GetUserWidget()->GetCachedWidget().IsValid()) return;
    URetainerBox* Retainer = GetUserWidget()->WidgetTree->ConstructWidget<URetainerBox>(
        URetainerBox::StaticClass(), TEXT("RoomRuntimeChoicesRetainer"));
    // ReplaceChildAt keeps the designer's slot (padding, alignment, size) for the retainer.
    if (!RoomReplaceChildKeepSlot(Parent, ChoicesPanel, Retainer)) return;  // packaged builds have no ReplaceChildAt
    Retainer->SetContent(ChoicesPanel);
    Retainer->SetTextureParameter(TEXT("Tex"));
    Retainer->SetRetainRendering(false);  // only while the entrance plays
    ChoicesRetainer = Retainer;
}

void URoomItemDialogue::BeginChoicesEntrance()
{
    if (!ChoicesRetainer || !MosaicMaterial) return;
    ChoicesRetainer->SetRetainRendering(true);
    ChoicesRetainer->SetEffectMaterial(MosaicMaterial);
    const FVector2D Viewport = GetViewportSize();
    const float Scale = FMath::Max(0.25f, Viewport.X / 1920.f);
    if (UMaterialInstanceDynamic* Mosaic = ChoicesRetainer->GetEffectMaterial())
    {
        // Real panel size is set every tick once laid out; the viewport is only a first-frame guess.
        Mosaic->SetScalarParameterValue(TEXT("TexWidth"), Viewport.X);
        Mosaic->SetScalarParameterValue(TEXT("TexHeight"), Viewport.Y);
        Mosaic->SetScalarParameterValue(TEXT("Block"), EntranceBlock * Scale);
        Mosaic->SetScalarParameterValue(TEXT("Spread"), MosaicSpread);
        Mosaic->SetScalarParameterValue(TEXT("Fade"), MosaicFade);
        Mosaic->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 100.f));
        Mosaic->SetScalarParameterValue(TEXT("Progress"), 0.f);
        Mosaic->SetScalarParameterValue(TEXT("PixelSize"), EntranceBlock * Scale);
    }
    ChoicesEntranceElapsed = 0.f;
}

void URoomItemDialogue::TickChoicesEntrance(float Delta)
{
    if (ChoicesEntranceElapsed < 0.f || !ChoicesRetainer) return;
    ChoicesEntranceElapsed += Delta;
    const float T = FMath::Clamp(ChoicesEntranceElapsed / MosaicDuration, 0.f, 1.f);
    if (T >= 1.f)
    {
        ChoicesRetainer->SetEffectMaterial(nullptr);
        ChoicesRetainer->SetRetainRendering(false);
        ChoicesEntranceElapsed = -1.f;
        return;
    }
    if (UMaterialInstanceDynamic* Mosaic = ChoicesRetainer->GetEffectMaterial())
    {
        // The retainer's render target matches the panel's on-screen pixel size, so blocks stay square.
        const FVector2D Size = ChoicesRetainer->GetCachedGeometry().GetAbsoluteSize();
        if (Size.X > 1.f && Size.Y > 1.f)
        {
            Mosaic->SetScalarParameterValue(TEXT("TexWidth"), Size.X);
            Mosaic->SetScalarParameterValue(TEXT("TexHeight"), Size.Y);
        }
        const float Scale = FMath::Max(0.25f, GetViewportSize().X / 1920.f);
        Mosaic->SetScalarParameterValue(TEXT("Progress"), T);
        Mosaic->SetScalarParameterValue(TEXT("PixelSize"), FMath::Max(1.f, MosaicPixelSize(T, EntranceBlock) * Scale));
    }
}

void URoomItemDialogue::ReplayComic()
{
    if (Phase != ERoomDialoguePhase::Choices || Layers.IsEmpty()) return;
    bSelectionPending = false;
    StartComic();
}

void URoomItemDialogue::ShowChoices()
{
    bSelectionPending = false;
    SetPhase(ERoomDialoguePhase::Choices);
    BeginChoicesEntrance();
    MarkFirstInteractionCompleted();

    // Once per opening (not again after replaying the comic): an entrance with no playable level.
    if (bCheckedAllLocked) return;
    bCheckedAllLocked = true;
    bool bHasLevel = false, bAnyUnlocked = false;
    for (const FRoomItemDialogueOption& Option : Options)
    {
        if (Option.LevelName.IsNone() || Option.bReturnToRoom || Option.bReplayComic) continue;
        bHasLevel = true;
        bAnyUnlocked |= !Option.bLocked;
    }
    if (bHasLevel && !bAnyUnlocked) ShowLockedHint(AllLockedHintHold);
}

void URoomItemDialogue::MarkFirstInteractionCompleted()
{
    if (!IsValid(SourceItem)) return;
    if (FBoolProperty* P = FindFProperty<FBoolProperty>(SourceItem->GetClass(), TEXT("HasTriggeredBefore")))
        P->SetPropertyValue_InContainer(SourceItem, true);
    if (UGameInstance* GI = SourceItem->GetGameInstance())
        GI->GetSubsystem<URoomInteractionHistory>()->MarkCompleted(HistoryKey);
    if (URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(SourceItem))
        if (!Progress->MarkInteractionSeen(HistoryKey)) UE_LOG(LogRoomDialogue, Warning, TEXT("Could not save the seen comic for %s."), *HistoryKey);
}

void URoomItemDialogue::SelectChoice(int32 Index)
{
    if (Phase != ERoomDialoguePhase::Choices || bSelectionPending || !Options.IsValidIndex(Index)) return;
    const FRoomItemDialogueOption Option = Options[Index];
    if (Option.bLocked) { ShowLockedHint(LockedClickHintHold); return; }
    if (Option.bReplayComic) { ReplayComic(); return; }
    if (!OnOptionSelected.IsBound())
    {
        UE_LOG(LogRoomDialogue, Error, TEXT("Bind OnOptionSelected after Show Item Dialogue: restore the camera for Return, or Open Level for a level option."));
        return;
    }
    bSelectionPending = true;
    for (UButton* Button : ChoiceButtons) if (Button) Button->SetIsEnabled(false);
    // Comic1's first visit has already played its complete comic. Go straight from those
    // choices to the level mosaic; reserve S-02...S-10 for later visits.
    const bool bSkipFirstComic1EntryFrames = ComicId == TEXT("Comic1") && !bRepeatedInteraction;
    if (!Option.bReturnToRoom && !Option.LevelName.IsNone() && !LevelEntryFrames.IsEmpty()
        && !bSkipFirstComic1EntryFrames)
    {
        StartLevelEntry(Option.LevelName);
        return;
    }
    OnOptionSelected.Broadcast(Option.LevelName, Option.bReturnToRoom);
}

void URoomItemDialogue::StartLevelEntry(FName LevelName)
{
    // On a repeat visit the choices opened without replaying the comic. Restore its final page
    // so the S animation still has the same background as on the first visit.
    if (ComicLayers->GetChildrenCount() == 0)
    {
        for (UTexture2D* Texture : Layers)
        {
            UImage* Image = GetUserWidget()->WidgetTree->ConstructWidget<UImage>();
            Image->SetVisibility(ESlateVisibility::HitTestInvisible);
            Image->SetBrushFromTexture(Texture);
            UOverlaySlot* Slot = ComicLayers->AddChildToOverlay(Image);
            Slot->SetHorizontalAlignment(HAlign_Fill);
            Slot->SetVerticalAlignment(VAlign_Fill);
        }
    }
    TickReveals(MosaicDuration);
    LevelEntryImage = Cast<UImage>(ComicLayers->GetChildAt(0));
    if (!LevelEntryImage)
    {
        OnOptionSelected.Broadcast(LevelName, false);
        return;
    }
    PendingLevelName = LevelName;
    LevelEntryIndex = 0;
    LevelEntryElapsed = 0.f;
    SetPhase(ERoomDialoguePhase::LevelEntry);
    LevelEntryImage->SetBrushFromTexture(LevelEntryFrames[0]);
}

void URoomItemDialogue::TickLevelEntry(float Delta)
{
    if (Phase != ERoomDialoguePhase::LevelEntry || LevelEntryIndex == INDEX_NONE) return;
    LevelEntryElapsed += Delta;
    while (LevelEntryElapsed >= LevelEntryFrameInterval)
    {
        LevelEntryElapsed -= LevelEntryFrameInterval;
        ++LevelEntryIndex;
        if (LevelEntryFrames.IsValidIndex(LevelEntryIndex))
            LevelEntryImage->SetBrushFromTexture(LevelEntryFrames[LevelEntryIndex]);
        else
        {
            LevelEntryIndex = INDEX_NONE;
            OnOptionSelected.Broadcast(PendingLevelName, false);
            return;
        }
    }
}

void URoomItemDialogue::RequestReturnToRoom()
{
    if (Phase == ERoomDialoguePhase::Closed || bSelectionPending) return;
    if (!OnOptionSelected.IsBound())
    {
        UE_LOG(LogRoomDialogue, Error, TEXT("Bind OnOptionSelected after Show Item Dialogue: restore the camera for Return."));
        return;
    }
    // Exactly what the return option does; BP_RoomViewer plays the camera return and closes the dialogue.
    bSelectionPending = true;
    bTyping = false;
    for (UButton* Button : ChoiceButtons) if (Button) Button->SetIsEnabled(false);
    OnOptionSelected.Broadcast(NAME_None, true);
}

void URoomItemDialogue::CancelPendingSelection()
{
    if (Phase == ERoomDialoguePhase::LevelEntry)
    {
        LevelEntryIndex = INDEX_NONE;
        if (LevelEntryImage && Layers.IsValidIndex(0)) LevelEntryImage->SetBrushFromTexture(Layers[0]);
        SetPhase(ERoomDialoguePhase::Choices);
    }
    if (Phase != ERoomDialoguePhase::Choices) return;
    bSelectionPending = false;
    for (int32 Index = 0; Index < ChoiceButtons.Num(); ++Index)
        if (ChoiceButtons[Index]) ChoiceButtons[Index]->SetIsEnabled(true);
}

void URoomItemDialogue::Tick(const FGeometry&, float InDeltaTime)
{
    const float Delta = FMath::IsFinite(InDeltaTime) ? FMath::Max(0.f, InDeltaTime) : 0.f;
    if (!StarsImages.IsEmpty() && Phase != ERoomDialoguePhase::Closed)
    {
        StarsTime += Delta;
        for (int32 Index = 0; Index < StarsImages.Num(); ++Index)
        {
            if (UImage* Image = StarsImages[Index])
            {
                // Endless twinkle: each layer on its own quick cycle (1.4-2.6 s), staggered at the start,
                // never fully dark so a layer in its dim phase still reads as a star.
                const float LocalTime = FMath::Max(0.f, StarsTime - Index * 0.25f);
                const float Period = 1.4f + Index * 0.23f;
                const float Cycle = FMath::Fmod(LocalTime, Period) / Period;
                Image->SetRenderOpacity(FMath::Lerp(0.15f, 1.f, 0.5f - 0.5f * FMath::Cos(Cycle * 2.f * PI)));
            }
        }
    }
    TickReveals(Delta);
    TickLevelEntry(Delta);
    TickMemoryTransition(Delta);
    TickEntrance(Delta);
    TickChoicesEntrance(Delta);
    if (bFitStretchToBottom && bChoicesVisible) FitStretchToBottom();
    TickTyping(Delta);
    if (LockedHint && LockedHintLeft > 0.f)
    {
        // Full opacity while holding, then fade out over the last LockedHintFadeTime seconds.
        LockedHintLeft = FMath::Max(0.f, LockedHintLeft - Delta);
        LockedHint->SetRenderOpacity(FMath::Clamp(LockedHintLeft / LockedHintFadeTime, 0.f, 1.f));
        if (LockedHintLeft <= 0.f) LockedHint->SetVisibility(ESlateVisibility::Hidden);
    }
    if (AdvanceInstruction && (Phase == ERoomDialoguePhase::Dialogue || Phase == ERoomDialoguePhase::Comic))
    {
        // Fade 1.5 times as fast, with a two-second fully visible hold.
        constexpr float FadeDuration = 1.6f / 1.5f;
        constexpr float HoldDuration = 2.f;
        constexpr float Period = FadeDuration * 2.f + HoldDuration;
        InstructionTime = FMath::Fmod(InstructionTime + Delta, Period);
        float Opacity = 1.f;
        if (InstructionTime < FadeDuration)
            Opacity = 0.5f - 0.5f * FMath::Cos(InstructionTime * PI / FadeDuration);
        else if (InstructionTime >= FadeDuration + HoldDuration)
            Opacity = 0.5f + 0.5f * FMath::Cos((InstructionTime - FadeDuration - HoldDuration) * PI / FadeDuration);
        AdvanceInstruction->SetRenderOpacity(Opacity);
    }
    if (AdvanceHint && (Phase == ERoomDialoguePhase::Dialogue || Phase == ERoomDialoguePhase::Comic))
    {
        HintTime = FMath::Fmod(HintTime + Delta, 1.2f);
        AdvanceHint->SetRenderTranslation(HintTranslation + FVector2D(0.f, 4.f * FMath::Sin(HintTime * 2.f * PI / 1.2f)));
        // The "continue" hint only appears once the line is complete.
        AdvanceHint->SetRenderOpacity(bTyping && Phase == ERoomDialoguePhase::Dialogue ? 0.f : 1.f);
    }
    if (ComicAdvanceHint && Phase == ERoomDialoguePhase::Comic)
        ComicAdvanceHint->SetRenderTranslation(ComicHintTranslation + FVector2D(0.f, 4.f * FMath::Sin(HintTime * 2.f * PI / 1.2f)));
    if ((Phase == ERoomDialoguePhase::Comic || bComicUnderChoices) && (ComicId == TEXT("Comic0") || ComicId == TEXT("Comic1")))
    {
        // Reveal 1/2/3, hold all three for two beats, then hide for one beat and repeat.
        ComicTime = FMath::Fmod(ComicTime + Delta, BubbleInterval * 5.f);
        const bool bBlankBeat = ComicTime >= BubbleInterval * 4.f;
        for (int32 I = 0; I < Bubbles.Num(); ++I)
            if (Bubbles[I]) Bubbles[I]->SetVisibility(!bBlankBeat && ComicTime >= BubbleInterval * I
                ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    }
}

static TArray<TWeakObjectPtr<URoomItemDialogue>> GActiveDialogues;

bool URoomItemDialogue::IsAnyDialogueActive(const UWorld* World)
{
    GActiveDialogues.RemoveAll([](const TWeakObjectPtr<URoomItemDialogue>& D) { return !D.IsValid(); });
    for (const TWeakObjectPtr<URoomItemDialogue>& D : GActiveDialogues)
        if (const UUserWidget* Widget = D->GetUserWidget())
            if (Widget->GetWorld() == World) return true;
    return false;
}

void URoomItemDialogue::ActivateInput()
{
    APlayerController* PC = GetUserWidget()->GetOwningPlayer();
    if (!PC || !PC->IsLocalController()) return;
    if (!bOwnsInput) bPreviouslyShowedCursor = PC->bShowMouseCursor;
    bOwnsInput = true;
    GActiveDialogues.AddUnique(this);
    InputController = PC;
    FInputModeUIOnly Mode;
    Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    Mode.SetWidgetToFocus(bChoicesVisible ? GetUserWidget()->TakeWidget() : AdvanceSurface->TakeWidget());
    PC->SetInputMode(Mode);
    PC->SetShowMouseCursor(true);
}

void URoomItemDialogue::ReleaseInput()
{
    if (!bOwnsInput) return;
    if (APlayerController* PC = InputController.Get())
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->SetShowMouseCursor(bPreviouslyShowedCursor);
    }
    bOwnsInput = false;
    InputController.Reset();
    GActiveDialogues.Remove(this);
}

void URoomItemDialogue::CloseDialogue()
{
    if (DialoguePanel) SetPhase(ERoomDialoguePhase::Closed);
    ReleaseInput();
    GetUserWidget()->RemoveFromParent();
}

void URoomItemDialogue::Destruct()
{
    EndMemoryTransition();
    ReleaseInput();
    Phase = ERoomDialoguePhase::Closed;
    bChoicesVisible = false;
    Reveals.Reset();
    if (AdvanceHint) AdvanceHint->SetRenderTranslation(HintTranslation);
    if (ComicAdvanceHint) ComicAdvanceHint->SetRenderTranslation(ComicHintTranslation);
    Super::Destruct();
}

URoomItemDialogue* URoomItemDialogueLibrary::StartItemDialogue(UUserWidget* Widget,
    const TArray<FRoomInteractionSequenceEntry>& InSequence, const TArray<FRoomItemDialogueOption>& InOptions, bool bFillCanvas)
{
    if (!IsValid(Widget)) return nullptr;
    URoomItemDialogue* Dialogue = Widget->GetExtension<URoomItemDialogue>();
    if (!Dialogue) Dialogue = Widget->AddExtension<URoomItemDialogue>();
    if (!Dialogue->Start(InSequence, InOptions, bFillCanvas)) return nullptr;
    Dialogue->ActivateInput();
    return Dialogue;
}

UUserWidget* URoomItemDialogueLibrary::ShowItemDialogue(APlayerController* PlayerController,
    TSubclassOf<UUserWidget> WidgetClass, AActor* Item)
{
    if (!IsValid(PlayerController) || !PlayerController->IsLocalController() || !WidgetClass || !IsValid(Item)) return nullptr;
    UUserWidget* Widget = CreateWidget<UUserWidget>(PlayerController, WidgetClass);
    if (!Widget) return nullptr;
    URoomItemDialogue* Dialogue = Widget->AddExtension<URoomItemDialogue>();
    // The computer (EntranceId "Ending") opens its menu on the monitor instead of a dialogue. The returned
    // widget is never shown; it only carries the usual Return-to-Room back to BP_RoomViewer.
    const FNameProperty* Entrance = FindFProperty<FNameProperty>(Item->GetClass(), TEXT("EntranceId"));
    if (Entrance && Entrance->GetPropertyValue_InContainer(Item) == URoomEndingOverlay::ComputerEntranceId)
    {
        Dialogue->BeginProxy();
        return URoomEndingOverlay::OpenComputerMenu(PlayerController, Dialogue) ? Widget : nullptr;
    }
    if (!Dialogue->StartForItem(Item)) return nullptr;
    UMainHUDTipsLibrary::WrapInDesignPage(Widget);  // fixed 16:9 layout, outside the entrance retainer
    Widget->AddToViewport(10);
    URoomSoundSubsystem::Play(PlayerController, ERoomSound::DialogueOpen);
    Dialogue->ActivateInput();
    return Widget;
}

URoomItemDialogue* URoomItemDialogueLibrary::GetItemDialogue(UUserWidget* Widget)
{
    return IsValid(Widget) ? Widget->GetExtension<URoomItemDialogue>() : nullptr;
}

void URoomItemDialogueLibrary::CloseItemDialogue(UUserWidget* Widget)
{
    if (URoomItemDialogue* Dialogue = GetItemDialogue(Widget)) Dialogue->CloseDialogue();
}
