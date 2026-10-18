#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RoomHoldResetLibrary.generated.h"

class UWidgetComponent;
UCLASS()
class ROOMHOLDRESET_API URoomHoldResetLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Returns true only if the current target has a visible prompt and usable progress bar. */
    UFUNCTION(BlueprintCallable, Category="Room Interaction", meta=(DisplayName="Begin Hold Interaction"))
    static bool BeginHoldInteraction(
        AActor* CurrentInteractable,
        bool IsFocusing,
        UPARAM(ref) bool& IsHoldingInteract,
        UPARAM(ref) float& HoldElapsed,
        FName PromptComponentName = TEXT("InteractionPrompt"),
        FName ProgressBarName = TEXT("PB_Hold"));

    /** Call after selection on Tick. True is emitted only on the frame the hold completes. */
    UFUNCTION(BlueprintCallable, Category="Room Interaction", meta=(DisplayName="Tick Hold Interaction"))
    static bool TickHoldInteraction(
        float DeltaSeconds,
        float HoldDuration,
        AActor* CurrentInteractable,
        AActor* HoldingItem,
        bool IsFocusing,
        UPARAM(ref) bool& IsHoldingInteract,
        UPARAM(ref) float& HoldElapsed,
        FName PromptComponentName = TEXT("InteractionPrompt"),
        FName ProgressBarName = TEXT("PB_Hold"));

    /** Release/cancel the hold. Returns the empty reference to assign to HoldingItem. */
    UFUNCTION(BlueprintCallable, Category="Room Interaction", meta=(DisplayName="Reset Hold On Release"))
    static AActor* ResetHoldOnRelease(
        UPARAM(ref) bool& IsHoldingInteract,
        UPARAM(ref) float& HoldElapsed,
        AActor* HoldingItem,
        FName PromptComponentName = TEXT("InteractionPrompt"),
        FName ProgressBarName = TEXT("PB_Hold"));
};
