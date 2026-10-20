#include "RoomLevelProgress.h"
#include "RoomCameraReturnLibrary.h"
#include "RoomSound.h"
#include "RoomItemDialogue.h"
#include "MainHUDTips.h"
#include "RoomMosaicTransition.h"
#include "RoomEnding.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Components/Image.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/Font.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "UObject/UnrealType.h"
#include "UObject/Package.h"

namespace
{
    void SetViewerFocusing(AActor* Viewer, bool Value)
    {
        if (!Viewer) return;
        if (FBoolProperty* P = FindFProperty<FBoolProperty>(Viewer->GetClass(), TEXT("IsFocusing")))
            P->SetPropertyValue_InContainer(Viewer, Value);
    }
}

void URoomLevelProgress::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &URoomLevelProgress::OnMapLoaded);
    Configure(FPackageName::DoesPackageExist(TEXT("/Game/RoomTests/DA_RoomLevels")) ? LoadObject<URoomLevelCatalog>(nullptr,
        TEXT("/Game/RoomTests/DA_RoomLevels.DA_RoomLevels")) : nullptr, SaveSlot, true);
}

void URoomLevelProgress::Deinitialize()
{
    FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
    Super::Deinitialize();
}

void URoomLevelProgress::OnMapLoaded(UWorld* World)
{
    if (!World || World->GetGameInstance() != GetGameInstance()) return;
    const FName Id = GetCurrentLevelId();
    if (!Id.IsNone() && IsLevelUnlocked(Id)) MarkLevelEntered(Id);
    if (bEnterMosaicPending && !Id.IsNone())
    {
        ShowEnterMosaic(World);
        // The destination cover is above the old comic. Only now is it safe to remove that UI.
        if (UUserWidget* Dialogue = PendingTravelDialogue.Get())
            URoomItemDialogueLibrary::CloseItemDialogue(Dialogue);
    }
    PendingTravelDialogue.Reset();
    bEnterMosaicPending = false;
}

void URoomLevelProgress::ShowEnterMosaic(UWorld* World)
{
    // Coming from the room's comic: the level starts under black, which mosaics away (same look as the comic layers).
    UUserWidget* Cover = CreateWidget<URoomLevelTravelCover>(World, URoomLevelTravelCover::StaticClass());
    if (!Cover || !Cover->WidgetTree) return;
    UImage* Black = Cover->WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("EnterCover"));
    Black->SetColorAndOpacity(FLinearColor::Black);
    Cover->WidgetTree->RootWidget = Black;
    URoomMosaicTransition* Transition = URoomMosaicTransition::Ensure(Cover);
    Cover->SetVisibility(ESlateVisibility::HitTestInvisible);
    Cover->AddToViewport(1000);
    URoomSoundSubsystem::Play(World, ERoomSound::CircleShrink);
    TWeakObjectPtr<UUserWidget> Weak = Cover;
    if (Transition) Transition->PlayOut([Weak]() { if (Weak.IsValid()) Weak->RemoveFromParent(); });
    else Cover->RemoveFromParent();
}

bool URoomLevelProgress::HasEnteredLevel(FName LevelId) const
{
    const FRoomLevelDefinition* Def = FindLevel(LevelId);
    // Existing saves, including an explicit 0% result, already prove a previous visit.
    return Def && Progress && (Progress->EnteredLevels.Contains(Def->LevelId)
        || Progress->ObjectiveMasks.Contains(Def->LevelId));
}

bool URoomLevelProgress::MarkLevelEntered(FName LevelId)
{
    const FRoomLevelDefinition* Def = FindLevel(LevelId);
    if (!Def || !Progress || !IsLevelUnlocked(LevelId)) return false;
    if (HasEnteredLevel(LevelId)) return true;
    Progress->EnteredLevels.Add(Def->LevelId);
    if (UGameplayStatics::SaveGameToSlot(Progress, SaveSlot, 0)) return true;
    Progress->EnteredLevels.Remove(Def->LevelId);
    return false;
}

FText URoomLevelProgress::GetLevelStatusText(FName LevelId) const
{
    if (!FindLevel(LevelId)) return FText::GetEmpty();
    if (!IsLevelUnlocked(LevelId)) return FText::FromString(TEXT("未解锁"));
    if (!HasEnteredLevel(LevelId)) return FText::FromString(TEXT("NEW！"));
    const int32 Percent = GetCompletion(LevelId);
    return FText::FromString(Percent == 100 ? TEXT("100%！") : FString::Printf(TEXT("%d%%"), Percent));
}

void URoomLevelProgress::Configure(URoomLevelCatalog* InCatalog, const FString& InSlot, bool bLoad)
{
    Catalog = InCatalog;
    SaveSlot = InSlot;
    Progress = bLoad && UGameplayStatics::DoesSaveGameExist(SaveSlot, 0)
        ? Cast<URoomProgressSave>(UGameplayStatics::LoadGameFromSlot(SaveSlot, 0)) : nullptr;
    if (!Progress) Progress = NewObject<URoomProgressSave>(this);
}

const FRoomLevelDefinition* URoomLevelProgress::FindLevel(FName IdOrMap) const
{
    if (!Catalog || IdOrMap.IsNone()) return nullptr;
    return Catalog->Levels.FindByPredicate([IdOrMap](const FRoomLevelDefinition& Level)
    {
        return Level.LevelId == IdOrMap || FName(*Level.Map.ToSoftObjectPath().GetLongPackageName()) == IdOrMap
            || FName(*Level.Map.GetAssetName()) == IdOrMap;
    });
}

static int32 ObjectiveCountOf(const FRoomLevelDefinition& Def) { return FMath::Clamp(Def.ObjectiveCount, 1, 30); }
static int32 FullMaskOf(const FRoomLevelDefinition& Def) { return (1 << ObjectiveCountOf(Def)) - 1; }

bool URoomLevelProgress::IsGameComplete() const
{
    if (!Catalog || Catalog->Levels.IsEmpty()) return false;
    for (const FRoomLevelDefinition& Level : Catalog->Levels)
        if (GetCompletion(Level.LevelId) < 100) return false;
    return true;
}

bool URoomLevelProgress::HasPlayedEnding() const
{
    return Progress && Progress->bEndingPlayed;
}

bool URoomLevelProgress::HasSeenInteraction(const FString& Key, FName EntranceId) const
{
    if (!Progress) return false;
    if (Progress->SeenInteractions.Contains(Key)) return true;
    if (EntranceId.IsNone() || !Catalog) return false;
    for (const FRoomLevelDefinition& Level : Catalog->Levels)
        if (Level.EntranceId == EntranceId
            && (Progress->EnteredLevels.Contains(Level.LevelId) || Progress->ObjectiveMasks.FindRef(Level.LevelId) != 0)) return true;
    return false;
}

bool URoomLevelProgress::MarkInteractionSeen(const FString& Key)
{
    if (!Progress || Progress->SeenInteractions.Contains(Key)) return true;
    Progress->SeenInteractions.Add(Key);
    if (UGameplayStatics::SaveGameToSlot(Progress, SaveSlot, 0)) return true;
    Progress->SeenInteractions.Remove(Key);
    return false;
}

bool URoomLevelProgress::MarkEndingPlayed()
{
    if (!Progress || Progress->bEndingPlayed) return true;
    Progress->bEndingPlayed = true;
    if (UGameplayStatics::SaveGameToSlot(Progress, SaveSlot, 0)) return true;
    Progress->bEndingPlayed = false;
    return false;
}

int32 URoomLevelProgress::GetCompletion(FName LevelId) const
{
    const FRoomLevelDefinition* Def = FindLevel(LevelId);
    if (!Def || !Progress) return 0;
    const int32 Done = FMath::CountBits(Progress->ObjectiveMasks.FindRef(Def->LevelId) & FullMaskOf(*Def));
    // 1/3 -> 33, 2/3 -> 67; only all objectives give 100.
    return FMath::RoundToInt(100.f * Done / ObjectiveCountOf(*Def));
}

bool URoomLevelProgress::IsLevelUnlocked(FName LevelId) const
{
    const FRoomLevelDefinition* Def = FindLevel(LevelId);
    if (!Def) return false;
    if (Def->bInitiallyUnlocked) return true;
    if (Def->Prerequisites.IsEmpty()) return false;
    for (FName Required : Def->Prerequisites)
        if (!FindLevel(Required) || GetCompletion(Required) <= 0) return false;
    return true;
}

bool URoomLevelProgress::CanSetTestCompletion(FName LevelId, int32 Percent) const
{
    return FindLevel(LevelId) && IsLevelUnlocked(LevelId) && (Percent == 0 || Percent == 50 || Percent == 100)
        && Percent >= GetCompletion(LevelId);
}

bool URoomLevelProgress::CommitMask(FName Id, int32 Mask)
{
    if (!Progress) return false;
    const bool HadValue = Progress->ObjectiveMasks.Contains(Id);
    const int32 Old = Progress->ObjectiveMasks.FindRef(Id);
    Progress->ObjectiveMasks.Add(Id, Old | Mask);
    if (UGameplayStatics::SaveGameToSlot(Progress, SaveSlot, 0)) return true;
    if (HadValue) Progress->ObjectiveMasks.Add(Id, Old);
    else Progress->ObjectiveMasks.Remove(Id);
    return false;
}

bool URoomLevelProgress::SetTestCompletion(FName LevelId, int32 Percent)
{
    if (!CanSetTestCompletion(LevelId, Percent)) return false;
    const FRoomLevelDefinition* Def = FindLevel(LevelId);
    const int32 Existing = Progress->ObjectiveMasks.FindRef(Def->LevelId) & FullMaskOf(*Def);
    // Test buttons: 100 = every objective, 50 = one objective (keeps whichever was already reported).
    return CommitMask(Def->LevelId, Percent == 100 ? FullMaskOf(*Def) : Percent == 50 ? (Existing ? Existing : 1) : 0);
}

bool URoomLevelProgress::ReportObjective(FName LevelId, int32 ObjectiveIndex)
{
    const FRoomLevelDefinition* Def = FindLevel(LevelId);
    if (!Def || !IsLevelUnlocked(LevelId) || ObjectiveIndex < 0 || ObjectiveIndex >= ObjectiveCountOf(*Def)) return false;
    return CommitMask(Def->LevelId, 1 << ObjectiveIndex);
}

bool URoomLevelProgress::ResetTestProgress()
{
    URoomProgressSave* Empty = NewObject<URoomProgressSave>(this);
    if (!UGameplayStatics::SaveGameToSlot(Empty, SaveSlot, 0)) return false;
    Progress = Empty;
    return true;
}

bool URoomLevelProgress::DebugCompleteLevels(const TArray<FName>& LevelIds)
{
    if (!Progress) return false;
    URoomProgressSave* Backup = DuplicateObject(Progress.Get(), this);
    for (FName Id : LevelIds)
    {
        if (const FRoomLevelDefinition* Def = FindLevel(Id))
        {
            Progress->ObjectiveMasks.Add(Def->LevelId, FullMaskOf(*Def));
            Progress->EnteredLevels.Add(Def->LevelId);
        }
    }
    if (UGameplayStatics::SaveGameToSlot(Progress, SaveSlot, 0)) return true;
    Progress = Backup;
    return false;
}

FName URoomLevelProgress::GetCurrentLevelId() const
{
    const FRoomLevelDefinition* Def = FindLevel(*UGameplayStatics::GetCurrentLevelName(this, true));
    return Def ? Def->LevelId : NAME_None;
}

bool URoomLevelProgress::EnterRoomLevel(FName LevelName, UUserWidget* FocusUI,
    UCameraComponent* Camera, FRotator SavedRotation, float SavedFOV)
{
    // A duplicate callback during travel must not put the comic back into its choices phase.
    if (bTravelling) return false;
    const FRoomLevelDefinition* Def = FindLevel(LevelName);
    if (!Def || !IsLevelUnlocked(Def->LevelId) || !IsValid(Camera)
        || SavedRotation.ContainsNaN() || !FMath::IsFinite(SavedFOV) || SavedFOV <= 0.f || SavedFOV >= 180.f)
    {
        if (URoomItemDialogue* Dialogue = URoomItemDialogueLibrary::GetItemDialogue(FocusUI))
            Dialogue->CancelPendingSelection();
        return false;
    }
    const FString Destination = Def->Map.ToSoftObjectPath().GetLongPackageName();
    if (!FPackageName::DoesPackageExist(Destination))
    {
        if (URoomItemDialogue* Dialogue = URoomItemDialogueLibrary::GetItemDialogue(FocusUI))
            Dialogue->CancelPendingSelection();
        return false;
    }
    // GetCurrentLevelName removes PIE prefixes. Use the actual source package directory.
    const FString Source = FPackageName::GetLongPackagePath(GetWorld()->GetOutermost()->GetName())
        / UGameplayStatics::GetCurrentLevelName(this, true);
    ReturnMap = *Source;
    ReturnRotation = SavedRotation;
    ReturnFOV = SavedFOV;
    FocusRotation = Camera->GetRelativeRotation();
    FocusFOV = Camera->FieldOfView;
    bHasCameraReturn = true;
    bReturning = false;
    bTravelling = true;
    // OpenLevel is deferred. Leave the final comic frame on screen instead of exposing the room.
    PendingTravelDialogue = FocusUI;
    bEnterMosaicPending = true;  // the transition sound plays with the mosaic once the level is up
    UGameplayStatics::OpenLevel(this, *Destination);
    return true;
}

bool URoomLevelProgress::FinishLevelAndReturn()
{
    // EnterRoomLevel's travel is finished once a test/gameplay map is active.
    if (GetCurrentLevelId().IsNone() || bReturning) return false;
    FString Destination = ReturnMap.IsNone() && Catalog
        ? Catalog->DefaultRoom.ToSoftObjectPath().GetLongPackageName() : ReturnMap.ToString();
    if (!FPackageName::DoesPackageExist(Destination)) return false;
    bReturning = true;
    bTravelling = false;
    if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
    }
    UGameplayStatics::OpenLevel(this, *Destination);
    return true;
}

bool URoomLevelProgress::RestoreRoomAfterLevel(UCameraComponent* Camera)
{
    if (!bReturning || !IsValid(Camera)) return false;
    URoomSoundSubsystem::Play(Camera, ERoomSound::CircleShrink);
    bReturning = false;
    bTravelling = false;
    if (!bHasCameraReturn) return false; // Directly launched test map: use the room's normal starting view.
    bHasCameraReturn = false;
    ReturnViewer = Camera->GetOwner();
    SetViewerFocusing(ReturnViewer.Get(), true);
    Camera->SetRelativeRotation(FocusRotation);
    Camera->SetFieldOfView(FocusFOV);
    ReturnController = UGameplayStatics::GetPlayerController(this, 0);
    if (ReturnController.IsValid()) ReturnController->SetInputMode(FInputModeUIOnly());
    FLatentActionInfo Info;
    Info.CallbackTarget = this;
    Info.ExecutionFunction = GET_FUNCTION_NAME_CHECKED(URoomLevelProgress, OnCameraReturned);
    Info.Linkage = 0;
    Info.UUID = 926041;
    // Exactly the same latent action/easing/duration used by the existing Return to Room node.
    URoomCameraReturnLibrary::ReturnToRoom(this, Info, nullptr, Camera, ReturnRotation, ReturnFOV, 0.8f);
    return true;
}

void URoomLevelProgress::OnCameraReturned(int32)
{
    if (AActor* Viewer = ReturnViewer.Get())
    {
        // Room mouse-look applies these cached angles on the next drag.
        if (FNumericProperty* Yaw = FindFProperty<FNumericProperty>(Viewer->GetClass(), TEXT("LookYaw")))
            if (Yaw->IsFloatingPoint()) Yaw->SetFloatingPointPropertyValue(Yaw->ContainerPtrToValuePtr<void>(Viewer), ReturnRotation.Yaw);
        if (FNumericProperty* Pitch = FindFProperty<FNumericProperty>(Viewer->GetClass(), TEXT("LookPitch")))
            if (Pitch->IsFloatingPoint()) Pitch->SetFloatingPointPropertyValue(Pitch->ContainerPtrToValuePtr<void>(Viewer), ReturnRotation.Pitch);
    }
    SetViewerFocusing(ReturnViewer.Get(), false);
    ReturnViewer.Reset();
    // Back to free exploration: same input as BP_RoomViewer.BeginPlay, so Main HUD stays clickable.
    APlayerController* Controller = ReturnController.Get();
    UMainHUDTipsLibrary::ApplyRoomExploreInput(Controller);
    ReturnController.Reset();
    // The last level done: the ending plays once, right after the camera is back.
    if (Controller && ShouldPlayEnding()) URoomEndingOverlay::StartEnding(Controller);
}

bool URoomTestLevelWidget::Initialize()
{
    if (!Super::Initialize()) return false;
    if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
    UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
    Background->SetBrushColor(FLinearColor(0.035f, 0.035f, 0.045f, 1.f));
    Background->SetHorizontalAlignment(HAlign_Center);
    Background->SetVerticalAlignment(VAlign_Center);
    UVerticalBox* List = WidgetTree->ConstructWidget<UVerticalBox>();
    Background->SetContent(List);
    WidgetTree->RootWidget = Background;
    URoomLevelProgress* State = GetGameInstance()->GetSubsystem<URoomLevelProgress>();
    const FName Id = State->GetCurrentLevelId();
    const FRoomLevelDefinition* Def = State->FindLevel(Id);
    UFont* Font = LoadObject<UFont>(nullptr, TEXT("/Game/UI/Room/Fonts/IPix_HeiPunctuation_Font.IPix_HeiPunctuation_Font"));
    auto MakeText = [this, Font](const FString& Text)
    {
        UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
        Label->SetText(FText::FromString(Text));
        Label->SetFont(Font ? FSlateFontInfo(Font, 26) : Label->GetFont());
        Label->SetJustification(ETextJustify::Center);
        return Label;
    };
    Status = MakeText(Def ? FString::Printf(TEXT("%s  ·  当前完成度 %d%%"), *Def->Label.ToString(), State->GetCompletion(Id)) : TEXT("未配置测试关卡"));
    List->AddChildToVerticalBox(Status)->SetPadding(FMargin(20.f));
    Buttons.Reset();
    const TCHAR* Labels[] = { TEXT("未通关（0%）"), TEXT("完成50%目标"), TEXT("完成100%目标") };
    for (int32 Index = 0; Index < 3; ++Index)
    {
        UButton* Button = WidgetTree->ConstructWidget<UButton>();
        UTextBlock* Label = MakeText(Labels[Index]);
        Label->SetColorAndOpacity(FSlateColor(FLinearColor::Black));
        Button->SetContent(Label);
        Button->SetIsEnabled(State->CanSetTestCompletion(Id, Index * 50));
        List->AddChildToVerticalBox(Button)->SetPadding(FMargin(16.f, 10.f));
        Buttons.Add(Button);
    }
    Buttons[0]->OnClicked.AddDynamic(this, &URoomTestLevelWidget::SubmitZero);
    Buttons[1]->OnClicked.AddDynamic(this, &URoomTestLevelWidget::SubmitHalf);
    Buttons[2]->OnClicked.AddDynamic(this, &URoomTestLevelWidget::SubmitFull);
    return true;
}

void URoomTestLevelWidget::Submit(int32 Percent)
{
    URoomLevelProgress* State = GetGameInstance()->GetSubsystem<URoomLevelProgress>();
    if (!State->SetTestCompletion(State->GetCurrentLevelId(), Percent))
    {
        Status->SetText(FText::FromString(TEXT("无法保存：请检查解锁状态、进度和存档目录权限")));
        return;
    }
    for (UButton* Button : Buttons) Button->SetIsEnabled(false);
    URoomSoundSubsystem::Play(this, ERoomSound::TaskDone);
    // The page mosaics out first, then the room opens.
    TWeakObjectPtr<URoomTestLevelWidget> Weak = this;
    auto Return = [Weak]()
    {
        URoomTestLevelWidget* Self = Weak.Get();
        if (!Self) return;
        URoomLevelProgress* Progress = Self->GetGameInstance()->GetSubsystem<URoomLevelProgress>();
        if (Progress->FinishLevelAndReturn()) return;
        Self->Status->SetText(FText::FromString(TEXT("进度已保存，但返回地图不存在。请检查 DA_RoomLevels.DefaultRoom")));
        for (int32 Index = 0; Index < Self->Buttons.Num(); ++Index)
            Self->Buttons[Index]->SetIsEnabled(Progress->CanSetTestCompletion(Progress->GetCurrentLevelId(), Index * 50));
        Self->SetVisibility(ESlateVisibility::Visible);
        if (URoomMosaicTransition* Transition = Self->GetExtension<URoomMosaicTransition>()) Transition->PlayIn();
    };
    if (URoomMosaicTransition* Transition = GetExtension<URoomMosaicTransition>()) Transition->PlayOut(Return);
    else Return();
}
void URoomTestLevelWidget::SubmitZero() { Submit(0); }
void URoomTestLevelWidget::SubmitHalf() { Submit(50); }
void URoomTestLevelWidget::SubmitFull() { Submit(100); }

void ARoomTestLevelController::BeginPlay()
{
    Super::BeginPlay();
    if (!IsLocalController()) return;
    URoomLevelProgress* Progress = GetGameInstance()->GetSubsystem<URoomLevelProgress>();
    Progress->MarkLevelEntered(Progress->GetCurrentLevelId());
    TestUI = CreateWidget<URoomTestLevelWidget>(this);
    // The level's page appears with the comic mosaic (and leaves with it, see Submit).
    URoomMosaicTransition* Transition = URoomMosaicTransition::Ensure(TestUI);
    TestUI->AddToViewport();
    if (Transition) Transition->PlayIn();
    SetInputMode(FInputModeUIOnly());
    bShowMouseCursor = true;
}
ARoomTestLevelGameMode::ARoomTestLevelGameMode()
{
    PlayerControllerClass = ARoomTestLevelController::StaticClass();
    DefaultPawnClass = nullptr;
}

URoomLevelProgress* URoomLevelProgressLibrary::GetRoomLevelProgress(const UObject* WorldContextObject)
{
    UGameInstance* GI = UGameplayStatics::GetGameInstance(WorldContextObject);
    return GI ? GI->GetSubsystem<URoomLevelProgress>() : nullptr;
}

bool URoomLevelProgressLibrary::IsItemEntranceOpen(const AActor* Item)
{
    if (!IsValid(Item)) return false;
    const FNameProperty* Property = FindFProperty<FNameProperty>(Item->GetClass(), TEXT("EntranceId"));
    const FName EntranceId = Property ? Property->GetPropertyValue_InContainer(Item) : NAME_None;
    if (EntranceId.IsNone()) return true;  // ordinary interactables
    const URoomLevelProgress* Progress = GetRoomLevelProgress(Item);
    // The computer opens the menu at any time.
    if (EntranceId == URoomEndingOverlay::ComputerEntranceId) return true;
    return !Progress || Progress->IsEntranceOpen(EntranceId);
}

bool URoomLevelProgress::IsEntranceOpen(FName EntranceId) const
{
    if (EntranceId.IsNone() || !Catalog) return true;
    bool bHasLevels = false;
    for (const FRoomLevelDefinition& Level : Catalog->Levels)
    {
        if (Level.EntranceId != EntranceId) continue;
        if (IsLevelUnlocked(Level.LevelId)) return true;
        bHasLevels = true;
    }
    return !bHasLevels;
}

bool URoomLevelProgress::ShouldPlayRoomIntro() const
{
    // Saves from before this flag existed but with progress count as already past the intro.
    return Progress && !bReturning && !Progress->bRoomIntroPlayed
        && Progress->EnteredLevels.IsEmpty() && Progress->ObjectiveMasks.IsEmpty();
}

bool URoomLevelProgress::HasStartedGame() const
{
    return Progress && (Progress->bRoomIntroPlayed || !Progress->EnteredLevels.IsEmpty() || !Progress->ObjectiveMasks.IsEmpty());
}

bool URoomLevelProgress::MarkRoomIntroPlayed()
{
    if (!Progress || Progress->bRoomIntroPlayed) return true;
    Progress->bRoomIntroPlayed = true;
    if (UGameplayStatics::SaveGameToSlot(Progress, SaveSlot, 0)) return true;
    Progress->bRoomIntroPlayed = false;
    return false;
}

void URoomLevelProgress::GetEntranceObjectives(FName EntranceId, int32& Completed, int32& Total) const
{
    Completed = Total = 0;
    if (EntranceId.IsNone() || !Catalog) return;
    for (const FRoomLevelDefinition& Level : Catalog->Levels)
    {
        if (Level.EntranceId != EntranceId) continue;
        Total += ObjectiveCountOf(Level);
        if (Progress) Completed += FMath::CountBits(Progress->ObjectiveMasks.FindRef(Level.LevelId) & FullMaskOf(Level));
    }
}

bool URoomLevelProgress::HasNewLevel(FName EntranceId) const
{
    if (EntranceId.IsNone() || !Catalog) return false;
    for (const FRoomLevelDefinition& Level : Catalog->Levels)
        if (Level.EntranceId == EntranceId && IsLevelUnlocked(Level.LevelId) && !HasEnteredLevel(Level.LevelId)) return true;
    return false;
}

