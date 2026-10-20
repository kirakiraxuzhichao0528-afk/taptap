#pragma once
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/SaveGame.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Blueprint/UserWidget.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RoomLevelProgress.generated.h"

class UCameraComponent;
class UButton;
class UTextBlock;

/** Concrete widget used for the black mosaic cover while entering a level. */
UCLASS(Transient)
class ROOMHOLDRESET_API URoomLevelTravelCover : public UUserWidget
{
    GENERATED_BODY()
};

USTRUCT(BlueprintType)
struct ROOMHOLDRESET_API FRoomLevelDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName LevelId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName EntranceId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Label;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UWorld> Map;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bInitiallyUnlocked = false;
    // Unlocks once every listed predecessor has any progress (above 0%).
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> Prerequisites;
    // Number of objectives; completion = finished / count, e.g. 1 of 3 = 33%.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1", ClampMax="30", UIMin="1", UIMax="10"))
    int32 ObjectiveCount = 2;
};

USTRUCT(BlueprintType)
struct ROOMHOLDRESET_API FRoomEntranceDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName EntranceId;
    // Series title shown at the top of the choice panel, e.g. 音乐关. Independent of map names.
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
};

UCLASS(BlueprintType)
class ROOMHOLDRESET_API URoomLevelCatalog : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FRoomEntranceDefinition> Entrances;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FRoomLevelDefinition> Levels;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftObjectPtr<UWorld> DefaultRoom;
};

UCLASS()
class ROOMHOLDRESET_API URoomProgressSave : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Version = 1;
    // Bit N records objective N as done (distinct objectives, not a repeatable counter).
    UPROPERTY() TMap<FName, int32> ObjectiveMasks;
    UPROPERTY() TSet<FName> EnteredLevels;
    // The new-game room intro (computer close-up) has been played for this save.
    UPROPERTY() bool bRoomIntroPlayed = false;
    // The ending played automatically once (set when its window first appears).
    UPROPERTY() bool bEndingPlayed = false;
    // Items whose first dialogue / comic has been seen (map:interaction key), so it plays only once per save.
    UPROPERTY() TSet<FString> SeenInteractions;
};

UCLASS()
class ROOMHOLDRESET_API URoomLevelProgress : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    UFUNCTION(BlueprintPure, Category="Room Progress") bool HasEnteredLevel(FName LevelId) const;
    UFUNCTION(BlueprintPure, Category="Room Progress") FText GetLevelStatusText(FName LevelId) const;
    bool MarkLevelEntered(FName LevelId);
    UFUNCTION(BlueprintPure, Category="Room Progress") URoomLevelCatalog* GetCatalog() const { return Catalog; }
    UFUNCTION(BlueprintPure, Category="Room Progress") int32 GetCompletion(FName LevelId) const;
    UFUNCTION(BlueprintPure, Category="Room Progress") bool IsLevelUnlocked(FName LevelId) const;
    // An entrance opens once any of its levels is unlocked. Entrances without catalog levels stay open.
    UFUNCTION(BlueprintPure, Category="Room Progress") bool IsEntranceOpen(FName EntranceId) const;
    // True while the entrance has an unlocked level the player has never entered (shown as NEW！).
    UFUNCTION(BlueprintPure, Category="Room Progress") bool HasNewLevel(FName EntranceId) const;
    // Objectives finished / total across every level of an entrance (the collection page uses these).
    UFUNCTION(BlueprintPure, Category="Room Progress") void GetEntranceObjectives(FName EntranceId, int32& Completed, int32& Total) const;
    UFUNCTION(BlueprintPure, Category="Room Progress") bool CanSetTestCompletion(FName LevelId, int32 Percent) const;
    UFUNCTION(BlueprintCallable, Category="Room Progress") bool SetTestCompletion(FName LevelId, int32 Percent);
    UFUNCTION(BlueprintCallable, Category="Room Progress") bool ReportObjective(FName LevelId, int32 ObjectiveIndex);
    // Explicit testing operation; never called by a level button.
    UFUNCTION(BlueprintCallable, Category="Room Progress") bool ResetTestProgress();
    // GM/testing: mark levels entered and 100% complete in one save, ignoring unlock order.
    bool DebugCompleteLevels(const TArray<FName>& LevelIds);
    // Room intro: only a brand-new save (no progress at all) that has not seen it, never when returning from a level.
    bool ShouldPlayRoomIntro() const;
    // True while the room is being re-entered from a level (until RestoreRoomAfterLevel).
    bool IsReturningFromLevel() const { return bReturning; }
    bool MarkRoomIntroPlayed();
    // Ending: every catalog level at 100%; it plays automatically once, afterwards the computer reopens it.
    UFUNCTION(BlueprintPure, Category="Room Progress") bool IsGameComplete() const;
    UFUNCTION(BlueprintPure, Category="Room Progress") bool HasPlayedEnding() const;
    bool ShouldPlayEnding() const { return IsGameComplete() && !HasPlayedEnding(); }
    bool MarkEndingPlayed();
    // First dialogue / comic of an item: once per save. An entrance whose levels were already entered or
    // played (e.g. set by GM commands) counts as seen as well.
    bool HasSeenInteraction(const FString& Key, FName EntranceId) const;
    bool MarkInteractionSeen(const FString& Key);
    // True once the save has started (intro seen or any progress): the title screen's Continue.
    UFUNCTION(BlueprintPure, Category="Room Progress") bool HasStartedGame() const;
    UFUNCTION(BlueprintCallable, Category="Room Progress") bool EnterRoomLevel(FName LevelName, UUserWidget* FocusUI,
        UCameraComponent* Camera, FRotator SavedRotation, float SavedFOV);
    UFUNCTION(BlueprintCallable, Category="Room Progress") bool FinishLevelAndReturn();
    // Call from BP_RoomViewer.BeginPlay after its normal camera initialization.
    UFUNCTION(BlueprintCallable, Category="Room Progress") bool RestoreRoomAfterLevel(UCameraComponent* Camera);
    const FRoomLevelDefinition* FindLevel(FName IdOrMap) const;
    FName GetCurrentLevelId() const;
    // Test contexts use an isolated slot and catalog, never the player's real save.
    void Configure(URoomLevelCatalog* InCatalog, const FString& InSlot, bool bLoad);
private:
    UPROPERTY() TObjectPtr<URoomLevelCatalog> Catalog;
    UPROPERTY() TObjectPtr<URoomProgressSave> Progress;
    FString SaveSlot = TEXT("RoomLevelProgress_v1");
    FName ReturnMap;
    FRotator ReturnRotation = FRotator::ZeroRotator;
    FRotator FocusRotation = FRotator::ZeroRotator;
    float ReturnFOV = 90.f;
    float FocusFOV = 90.f;
    bool bHasCameraReturn = false;
    bool bReturning = false;
    bool bTravelling = false;
    bool bEnterMosaicPending = false;  // EnterRoomLevel -> the level opens behind a mosaic-out black cover
    TWeakObjectPtr<UUserWidget> PendingTravelDialogue;  // Keep the comic visible until the destination cover is ready.
    TWeakObjectPtr<APlayerController> ReturnController;
    TWeakObjectPtr<AActor> ReturnViewer;
    bool CommitMask(FName Id, int32 Mask);
    void OnMapLoaded(UWorld* World);
    void ShowEnterMosaic(UWorld* World);
    UFUNCTION() void OnCameraReturned(int32 Linkage);
};

UCLASS()
class ROOMHOLDRESET_API URoomTestLevelWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual bool Initialize() override;
private:
    UPROPERTY() TObjectPtr<UTextBlock> Status;
    UPROPERTY() TArray<TObjectPtr<UButton>> Buttons;
    void Submit(int32 Percent);
    UFUNCTION() void SubmitZero();
    UFUNCTION() void SubmitHalf();
    UFUNCTION() void SubmitFull();
};

UCLASS()
class ROOMHOLDRESET_API ARoomTestLevelController : public APlayerController
{
    GENERATED_BODY()
protected:
    virtual void BeginPlay() override;
    UPROPERTY() TObjectPtr<URoomTestLevelWidget> TestUI;
};

UCLASS()
class ROOMHOLDRESET_API ARoomTestLevelGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ARoomTestLevelGameMode();
    // These maps are UI-only; do not ask GameMode to spawn a pawn or find a PlayerStart.
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override {}
};

UCLASS()
class ROOMHOLDRESET_API URoomLevelProgressLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure, Category="Room Progress", meta=(WorldContext="WorldContextObject"))
    static URoomLevelProgress* GetRoomLevelProgress(const UObject* WorldContextObject);

    /**
     * False while the item's EntranceId has no unlocked level, so the room shows no prompt and ignores E.
     * Items without an EntranceId (or without catalog levels) are always open. Use in BP_InteractableItem.CanInteract.
     */
    UFUNCTION(BlueprintPure, Category="Room Progress")
    static bool IsItemEntranceOpen(const AActor* Item);
};

