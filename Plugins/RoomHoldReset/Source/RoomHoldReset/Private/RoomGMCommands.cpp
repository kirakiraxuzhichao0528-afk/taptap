// GM console commands for testing. Open the console in Play with ~ and type a jiyi.GM.* command.
// Compiled out of Shipping builds.

#include "RoomLevelProgress.h"
#include "RoomEnding.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING

DEFINE_LOG_CATEGORY_STATIC(LogRoomGM, Log, All);

namespace
{
    void Report(const FString& Message, bool bSuccess)
    {
        if (bSuccess) { UE_LOG(LogRoomGM, Display, TEXT("%s"), *Message); }
        else { UE_LOG(LogRoomGM, Warning, TEXT("%s"), *Message); }
        if (GEngine) GEngine->AddOnScreenDebugMessage(-1, 6.f, bSuccess ? FColor::Green : FColor::Red, Message);
    }

    URoomLevelProgress* GetProgress(UWorld* World)
    {
        UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
        URoomLevelProgress* Progress = GameInstance ? GameInstance->GetSubsystem<URoomLevelProgress>() : nullptr;
        if (!Progress || !Progress->GetCatalog())
        {
            Report(TEXT("GM: run this during Play, with /Game/RoomTests/DA_RoomLevels present."), false);
            return nullptr;
        }
        return Progress;
    }

    void ResetProgress(UWorld* World)
    {
        URoomLevelProgress* Progress = GetProgress(World);
        if (!Progress) return;
        if (Progress->ResetTestProgress()) Report(TEXT("GM: progress cleared. Reopen an item's choices to see it."), true);
        else Report(TEXT("GM: failed to save the cleared progress."), false);
    }

    /** Clears progress, then completes (100%) every level of every series the target series depends on. */
    void StartFrom(UWorld* World, FName Entrance)
    {
        URoomLevelProgress* Progress = GetProgress(World);
        if (!Progress) return;
        const TArray<FRoomLevelDefinition>& Levels = Progress->GetCatalog()->Levels;

        TArray<FName> Stack;
        for (const FRoomLevelDefinition& Level : Levels)
            if (Level.EntranceId == Entrance) Stack.Add(Level.LevelId);
        if (Stack.IsEmpty())
        {
            TSet<FName> Known;
            for (const FRoomLevelDefinition& Level : Levels) Known.Add(Level.EntranceId);
            Report(FString::Printf(TEXT("GM: no levels with EntranceId '%s'. Known: %s"), *Entrance.ToString(),
                *FString::JoinBy(Known, TEXT(", "), [](FName Id) { return Id.ToString(); })), false);
            return;
        }

        // Walk prerequisites upward; every other series reached must be fully complete.
        TSet<FName> Visited, Series;
        while (!Stack.IsEmpty())
        {
            const FName Id = Stack.Pop();
            if (Visited.Contains(Id)) continue;
            Visited.Add(Id);
            const FRoomLevelDefinition* Def = Progress->FindLevel(Id);
            if (!Def) continue;
            if (Def->EntranceId != Entrance) Series.Add(Def->EntranceId);
            Stack.Append(Def->Prerequisites);
        }

        // All levels of those series, not just the ones on the prerequisite chain.
        TArray<FName> ToComplete;
        for (const FRoomLevelDefinition& Level : Levels)
            if (Series.Contains(Level.EntranceId)) ToComplete.Add(Level.LevelId);

        if (!Progress->ResetTestProgress() || !Progress->DebugCompleteLevels(ToComplete))
        {
            Report(TEXT("GM: failed to save progress."), false);
            return;
        }
        Report(FString::Printf(TEXT("GM: start from %s. 100%%: %s"), *Entrance.ToString(),
            ToComplete.IsEmpty() ? TEXT("(nothing, no prerequisites)")
                : *FString::JoinBy(ToComplete, TEXT(", "), [](FName Id) { return Id.ToString(); })), true);
    }

    FAutoConsoleCommandWithWorldAndArgs GResetProgress(
        TEXT("jiyi.GM.ResetProgress"),
        TEXT("Clear all level progress (completion and entered records)."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { ResetProgress(World); }));

    FAutoConsoleCommandWithWorldAndArgs GStartFrom(
        TEXT("jiyi.GM.StartFrom"),
        TEXT("jiyi.GM.StartFrom <EntranceId>: clear progress, then set every level of all prerequisite series to 100%."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (Args.IsEmpty()) { Report(TEXT("GM: usage jiyi.GM.StartFrom <EntranceId>, e.g. Music"), false); return; }
            StartFrom(World, FName(*Args[0]));
        }));

    // Shortcuts for the current series.
    FAutoConsoleCommandWithWorldAndArgs GStartFromRing(TEXT("jiyi.GM.StartFromRing"), TEXT("Start from the Ring series."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { StartFrom(World, TEXT("Ring")); }));
    FAutoConsoleCommandWithWorldAndArgs GStartFromMusic(TEXT("jiyi.GM.StartFromMusic"), TEXT("Start from the Music series."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { StartFrom(World, TEXT("Music")); }));
    FAutoConsoleCommandWithWorldAndArgs GStartFromTop(TEXT("jiyi.GM.StartFromTop"), TEXT("Start from the Top series."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { StartFrom(World, TEXT("Top")); }));

    // Ending tests.
    FAutoConsoleCommandWithWorldAndArgs GCompleteAll(TEXT("jiyi.GM.CompleteAll"),
        TEXT("Clear progress, then set every level to 100% (ending not yet played). Finish any test level to trigger the ending."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
        {
            URoomLevelProgress* Progress = GetProgress(World);
            if (!Progress) return;
            TArray<FName> All;
            for (const FRoomLevelDefinition& Level : Progress->GetCatalog()->Levels) All.Add(Level.LevelId);
            const bool bOk = Progress->ResetTestProgress() && Progress->DebugCompleteLevels(All);
            Report(bOk ? TEXT("GM: every level at 100%. Enter and finish any level (or jiyi.GM.PlayEnding) to see the ending.")
                : TEXT("GM: failed to save progress."), bOk);
        }));
    FAutoConsoleCommandWithWorldAndArgs GPlayEnding(TEXT("jiyi.GM.PlayEnding"), TEXT("Play the ending now (in the room)."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
        {
            APlayerController* PC = World ? UGameplayStatics::GetPlayerController(World, 0) : nullptr;
            const bool bOk = URoomEndingOverlay::StartEnding(PC);
            Report(bOk ? TEXT("GM: ending started.") : TEXT("GM: ending could not start (WBP_Ending / RoomIntro camera?)."), bOk);
        }));
}

#endif
