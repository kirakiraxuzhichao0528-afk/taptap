#include "RoomLevelProgress.h"
#include "RoomDialogueTestWidgets.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Components/Button.h"
#include "Components/VerticalBox.h"
#include "Components/TextBlock.h"
#include "Components/HorizontalBoxSlot.h"
#include "Blueprint/WidgetTree.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomProgressTest, "RoomInteraction.Progress.UnlockSaveAndNoRegression",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomProgressTest::RunTest(const FString&)
{
    UGameInstance* GI = NewObject<UGameInstance>(GEngine);
    GI->AddToRoot();
    GI->InitializeStandalone();
    TestNotNull(TEXT("level-entry mosaic cover uses a constructible widget class"),
        CreateWidget<URoomLevelTravelCover>(GI));
    URoomLevelProgress* State = GI->GetSubsystem<URoomLevelProgress>();
    URoomLevelCatalog* Catalog = NewObject<URoomLevelCatalog>(GI);
    const TCHAR* Ids[] = { TEXT("Tutorial"), TEXT("Ring01"), TEXT("Music01"), TEXT("Music02"), TEXT("Music03"), TEXT("Top01") };
    const TCHAR* Gates[] = { TEXT(""), TEXT("Tutorial"), TEXT("Ring01"), TEXT("Music01"), TEXT("Music02"), TEXT("Music01") };
    for (int32 Index = 0; Index < 6; ++Index)
    {
        FRoomLevelDefinition Def;
        Def.LevelId = Ids[Index];
        Def.EntranceId = Index >= 2 && Index <= 4 ? TEXT("Music") : Ids[Index];
        Def.Label = FText::FromName(Def.LevelId);
        Def.Map = TSoftObjectPtr<UWorld>(FSoftObjectPath(FString::Printf(TEXT("/Game/RoomTests/LV_Test_%s.LV_Test_%s"), Ids[Index], Ids[Index])));
        Def.bInitiallyUnlocked = Index == 0;
        if (Index) Def.Prerequisites.Add(Gates[Index]);
        Catalog->Levels.Add(Def);
    }
    const FString Slot = TEXT("RoomAutomation_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    State->Configure(Catalog, Slot, false);
    TestEqual(TEXT("unvisited shows NEW"), State->GetLevelStatusText(TEXT("Tutorial")).ToString(), FString(TEXT("NEW！")));
    TestEqual(TEXT("locked overrides NEW"), State->GetLevelStatusText(TEXT("Ring01")).ToString(), FString(TEXT("未解锁")));
    TestTrue(TEXT("actual visit recorded"), State->MarkLevelEntered(TEXT("Tutorial")));
    State->Configure(Catalog, Slot, true);
    TestEqual(TEXT("visit survives restart before any result"), State->GetLevelStatusText(TEXT("Tutorial")).ToString(), FString(TEXT("0%")));
    const TSoftObjectPtr<UWorld> OriginalMap = Catalog->Levels[0].Map;
    const FString TestMapName = UGameplayStatics::GetCurrentLevelName(GI, true);
    Catalog->Levels[0].Map = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Tests/") + TestMapName + TEXT(".") + TestMapName));
    auto CheckTestUI = [this, GI](bool ZeroEnabled, bool HalfEnabled)
    {
        URoomTestLevelWidget* Widget = CreateWidget<URoomTestLevelWidget>(GI);
        TestNotNull(TEXT("test widget root created before Slate rebuild"), Widget->WidgetTree->RootWidget.Get());
        TArray<UWidget*> All;
        Widget->WidgetTree->GetAllWidgets(All);
        TArray<UButton*> Buttons;
        for (UWidget* Child : All) if (UButton* Button = Cast<UButton>(Child)) Buttons.Add(Button);
        TestEqual(TEXT("test UI has exactly three buttons"), Buttons.Num(), 3);
        if (Buttons.Num() == 3)
        {
            TestEqual(TEXT("zero button enabled state"), Buttons[0]->GetIsEnabled(), ZeroEnabled);
            TestEqual(TEXT("half button enabled state"), Buttons[1]->GetIsEnabled(), HalfEnabled);
            TestTrue(TEXT("full button enabled"), Buttons[2]->GetIsEnabled());
        }
    };
    CheckTestUI(true, true);
    TestTrue(TEXT("tutorial initially unlocked"), State->IsLevelUnlocked(TEXT("Tutorial")));
    for (int32 Index = 1; Index < 6; ++Index) TestFalse(TEXT("later level locked"), State->IsLevelUnlocked(Ids[Index]));
    TestFalse(TEXT("locked completion rejected"), State->SetTestCompletion(TEXT("Music01"), 100));
    TestFalse(TEXT("unknown ID rejected"), State->SetTestCompletion(TEXT("Wrong"), 100));
    TestFalse(TEXT("invalid percentage rejected"), State->SetTestCompletion(TEXT("Tutorial"), 25));
    TestTrue(TEXT("0 at 0 supports failed attempt"), State->SetTestCompletion(TEXT("Tutorial"), 0));
    TestTrue(TEXT("second objective can complete first"), State->ReportObjective(TEXT("Tutorial"), 1));
    TestTrue(TEXT("repeat objective accepted idempotently"), State->ReportObjective(TEXT("Tutorial"), 1));
    TestEqual(TEXT("repeated objective does not become 100"), State->GetCompletion(TEXT("Tutorial")), 50);
    TestEqual(TEXT("half status"), State->GetLevelStatusText(TEXT("Tutorial")).ToString(), FString(TEXT("50%")));
    TestTrue(TEXT("any progress unlocks ring"), State->IsLevelUnlocked(TEXT("Ring01")));
    CheckTestUI(false, true);
    TestTrue(TEXT("repeat 50 preserves objective identity"), State->SetTestCompletion(TEXT("Tutorial"), 50));
    TestEqual(TEXT("still 50"), State->GetCompletion(TEXT("Tutorial")), 50);
    TestFalse(TEXT("cannot downgrade to zero"), State->SetTestCompletion(TEXT("Tutorial"), 0));
    TestTrue(TEXT("first objective completes tutorial"), State->ReportObjective(TEXT("Tutorial"), 0));
    TestTrue(TEXT("ring unlocked"), State->IsLevelUnlocked(TEXT("Ring01")));
    TestEqual(TEXT("completed status"), State->GetLevelStatusText(TEXT("Tutorial")).ToString(), FString(TEXT("100%！")));
    TestEqual(TEXT("newly unlocked still NEW"), State->GetLevelStatusText(TEXT("Ring01")).ToString(), FString(TEXT("NEW！")));
    CheckTestUI(false, false);
    Catalog->Levels[0].Map = OriginalMap;
    TestTrue(TEXT("ring 0 directly to 100"), State->SetTestCompletion(TEXT("Ring01"), 100));
    TestTrue(TEXT("music 1 unlocked"), State->IsLevelUnlocked(TEXT("Music01")));
    TestTrue(TEXT("music 1 completes"), State->SetTestCompletion(TEXT("Music01"), 100));
    TestTrue(TEXT("music 2 unlocked"), State->IsLevelUnlocked(TEXT("Music02")));
    TestTrue(TEXT("top unlocked in parallel"), State->IsLevelUnlocked(TEXT("Top01")));
    TestFalse(TEXT("music 3 still locked"), State->IsLevelUnlocked(TEXT("Music03")));
    State->Configure(Catalog, Slot, true);
    TestEqual(TEXT("save reload retains music1"), State->GetCompletion(TEXT("Music01")), 100);
    TestFalse(TEXT("100 disables lower button"), State->CanSetTestCompletion(TEXT("Music01"), 50));
    TestFalse(TEXT("backend also rejects regression"), State->SetTestCompletion(TEXT("Music01"), 50));
    TestTrue(TEXT("100 can replay and return"), State->CanSetTestCompletion(TEXT("Music01"), 100));

    ARoomDialogueTestItem* Item = GI->GetWorld()->SpawnActor<ARoomDialogueTestItem>();
    Item->EntranceId = TEXT("Music");
    UUserWidget* UI = CreateWidget<UUserWidget>(GI, URoomDialogueTestFocus::StaticClass());
    URoomItemDialogue* Dialogue = UI->AddExtension<URoomItemDialogue>();
    TestTrue(TEXT("data driven entrance starts"), Dialogue->StartForItem(Item));
    TestEqual(TEXT("all three levels plus return displayed"), Dialogue->Options.Num(), 4);
    UVerticalBox* Choices = Cast<UVerticalBox>(UI->GetWidgetFromName(TEXT("VB_Choices")));
    UUserWidget* Row = Cast<UUserWidget>(Choices->GetChildAt(2));
    UTextBlock* ProgressText = Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("TXT_Progress")));
    TestNotNull(TEXT("separate progress text exists"), ProgressText);
    if (ProgressText)
    {
        UHorizontalBoxSlot* StatusSlot = Cast<UHorizontalBoxSlot>(ProgressText->Slot);
        TestTrue(TEXT("status anchored at row right"), StatusSlot && StatusSlot->GetHorizontalAlignment() == HAlign_Right);
    }
    TestEqual(TEXT("name contains no status suffix"), Cast<UTextBlock>(Row->GetWidgetFromName(TEXT("TXT_Label")))->GetText().ToString(), FString(TEXT("Music03")));
    TestTrue(TEXT("locked music3 marked locked"), Dialogue->Options[2].bLocked);
    TestTrue(TEXT("locked music3 still clickable for the hint"), Row->GetWidgetFromName(TEXT("BTN_Choice"))->GetIsEnabled());
    Dialogue->CloseDialogue();
    TestTrue(TEXT("music2 completes"), State->SetTestCompletion(TEXT("Music02"), 100));
    TestTrue(TEXT("music3 now unlocked"), State->IsLevelUnlocked(TEXT("Music03")));
    TestTrue(TEXT("explicit reset succeeds"), State->ResetTestProgress());
    TestEqual(TEXT("reset clears completion"), State->GetCompletion(TEXT("Music01")), 0);
    TestEqual(TEXT("reset clears visits"), State->GetLevelStatusText(TEXT("Tutorial")).ToString(), FString(TEXT("NEW！")));
    TestFalse(TEXT("reset locks later levels"), State->IsLevelUnlocked(TEXT("Music01")));
    UGameplayStatics::DeleteGameInSlot(Slot, 0);
    UWorld* World = GI->GetWorld();
    GI->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    GI->RemoveFromRoot();
    return true;
}
#endif

