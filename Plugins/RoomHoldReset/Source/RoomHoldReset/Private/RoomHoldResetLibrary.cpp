#include "RoomHoldResetLibrary.h"
#include "RoomLevelProgress.h"
#include "RoomSound.h"
#include "RoomEnding.h"
#include "RoomItemDialogue.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UnrealType.h"
#include "Blueprint/UserWidget.h"
#include "Components/ProgressBar.h"
#include "Components/WidgetComponent.h"
#include "GameFramework/Actor.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, RoomHoldReset)

namespace
{
    UWidgetComponent* FindPrompt(AActor* Item, FName Name)
    {
        if (!IsValid(Item)) return nullptr;
        TInlineComponentArray<UWidgetComponent*> Prompts;
        Item->GetComponents(Prompts);
        for (UWidgetComponent* Prompt : Prompts)
        {
            if (IsValid(Prompt) && Prompt->GetFName() == Name) return Prompt;
        }
        return nullptr;
    }

    UProgressBar* FindBar(UWidgetComponent* Prompt, FName Name)
    {
        UUserWidget* Widget = Prompt ? Prompt->GetUserWidgetObject() : nullptr;
        return Widget ? Cast<UProgressBar>(Widget->GetWidgetFromName(Name)) : nullptr;
    }

    bool PromptIsVisible(UWidgetComponent* Prompt)
    {
        return Prompt && Prompt->IsVisible() && !Prompt->bHiddenInGame
            && !Prompt->GetOwner()->IsHidden();
    }
}

bool URoomHoldResetLibrary::BeginHoldInteraction(AActor* CurrentInteractable, bool IsFocusing,
    bool& IsHoldingInteract, float& HoldElapsed, FName PromptComponentName, FName ProgressBarName)
{
    // A repeated start must not restart an already running hold.
    if (IsHoldingInteract) return false;
    HoldElapsed = 0.f;
    // Safety net if CanInteract was not updated: closed entrances never start a hold.
    if (!URoomLevelProgressLibrary::IsItemEntranceOpen(CurrentInteractable)) return false;
    UWidgetComponent* Prompt = FindPrompt(CurrentInteractable, PromptComponentName);
    UProgressBar* Bar = FindBar(Prompt, ProgressBarName);
    IsHoldingInteract = !IsFocusing && PromptIsVisible(Prompt) && Bar;
    if (Bar) Bar->SetPercent(0.f);
    return IsHoldingInteract;
}

bool URoomHoldResetLibrary::TickHoldInteraction(float DeltaSeconds, float HoldDuration,
    AActor* CurrentInteractable, AActor* HoldingItem, bool IsFocusing,
    bool& IsHoldingInteract, float& HoldElapsed, FName PromptComponentName, FName ProgressBarName)
{
    if (!IsHoldingInteract) return false;
    UWidgetComponent* Prompt = FindPrompt(HoldingItem, PromptComponentName);
    UProgressBar* Bar = FindBar(Prompt, ProgressBarName);
    if (IsFocusing || !IsValid(CurrentInteractable) || CurrentInteractable != HoldingItem
        || !PromptIsVisible(Prompt) || !Bar || !FMath::IsFinite(HoldDuration) || HoldDuration <= 0.f)
    {
        ResetHoldOnRelease(IsHoldingInteract, HoldElapsed, HoldingItem, PromptComponentName, ProgressBarName);
        return false;
    }

    if (FMath::IsFinite(DeltaSeconds) && DeltaSeconds > 0.f)
    {
        HoldElapsed += DeltaSeconds;
    }
    Bar->SetPercent(FMath::Clamp(HoldElapsed / HoldDuration, 0.f, 1.f));
    if (HoldElapsed >= HoldDuration)
    {
        HoldElapsed = HoldDuration;
        IsHoldingInteract = false;
        // The computer skips BP_RoomViewer's item focus: its menu opens straight from CAM_RoomIntro.
        const FNameProperty* Entrance = FindFProperty<FNameProperty>(HoldingItem->GetClass(), TEXT("EntranceId"));
        if (Entrance && Entrance->GetPropertyValue_InContainer(HoldingItem) == URoomEndingOverlay::ComputerEntranceId)
        {
            ResetHoldOnRelease(IsHoldingInteract, HoldElapsed, HoldingItem, PromptComponentName, ProgressBarName);
            if (APlayerController* PC = HoldingItem->GetWorld()->GetFirstPlayerController())
                URoomEndingOverlay::OpenComputerMenu(PC, nullptr);
            return false;
        }
        // First time with a comic: the long transition sound (white memory transition follows);
        // otherwise (repeat visit / no comic) the short one. taptap 10-19
        URoomSoundSubsystem::Play(HoldingItem, URoomItemDialogue::WillPlayComic(HoldingItem)
            ? ERoomSound::InteractTransition : ERoomSound::InteractTransitionQuick);
        return true;
    }
    return false;
}

AActor* URoomHoldResetLibrary::ResetHoldOnRelease(bool& IsHoldingInteract, float& HoldElapsed,
    AActor* HoldingItem, FName PromptComponentName, FName ProgressBarName)
{
    IsHoldingInteract = false;
    HoldElapsed = 0.f;
    if (IsValid(HoldingItem))
    {
        TInlineComponentArray<UWidgetComponent*> Prompts;
        HoldingItem->GetComponents(Prompts);
        for (UWidgetComponent* Prompt : Prompts)
        {
            if (IsValid(Prompt) && Prompt->GetFName() == PromptComponentName)
            {
                if (UUserWidget* Widget = Prompt->GetUserWidgetObject())
                {
                    if (UProgressBar* Bar = Cast<UProgressBar>(Widget->GetWidgetFromName(ProgressBarName)))
                    {
                        Bar->SetPercent(0.f);
                    }
                    else
                    {
                        UE_LOG(LogTemp, Warning, TEXT("Hold reset: progress bar %s not found in %s"),
                            *ProgressBarName.ToString(), *Widget->GetName());
                    }
                }
                break;
            }
        }
    }
    return nullptr;
}
