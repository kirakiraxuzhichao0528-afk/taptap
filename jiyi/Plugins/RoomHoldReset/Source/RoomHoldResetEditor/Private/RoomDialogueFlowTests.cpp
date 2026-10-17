#include "RoomDialogueTestWidgets.h"
#include "RoomCameraReturnLibrary.h"
#include "Camera/CameraComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"

bool URoomDialogueTestChoice::Initialize()
{
    const bool Result = Super::Initialize();
    if (!WidgetTree->RootWidget)
    {
        UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("BTN_Choice"));
        UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TXT_Label"));
        Button->SetContent(Text);
        WidgetTree->RootWidget = Button;
    }
    return Result;
}

bool URoomDialogueTestFocus::Initialize()
{
    const bool Result = Super::Initialize();
    if (WidgetTree->RootWidget) return Result;
    ChoiceButtonClass = URoomDialogueTestChoice::StaticClass();
    UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
    WidgetTree->RootWidget = Root;
    UOverlay* Dialogue = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Panel_Dialogue"));
    Dialogue->AddChildToOverlay(WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("TXT_Dialogue")));
    Root->AddChildToOverlay(Dialogue);
    UOverlay* Comic = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Panel_Comic"));
    Comic->AddChildToOverlay(WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_ComicLayers")));
    for (int32 I = 1; I <= 3; ++I)
        Comic->AddChildToOverlay(WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), *FString::Printf(TEXT("IMG_Bubble%d"), I)));
    Root->AddChildToOverlay(Comic);
    UOverlay* Choices = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Panel_Choices"));
    Choices->AddChildToOverlay(WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IMG_ChoiceBG_Stretch")))->SetPadding(FMargin(1.f, 30.f, 2.f, 3.f));
    UVerticalBox* Backgrounds = WidgetTree->ConstructWidget<UVerticalBox>();
    Choices->AddChildToOverlay(Backgrounds);
    Backgrounds->AddChildToVerticalBox(WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IMG_ChoiceBG_Bottom")))->SetPadding(FMargin(4.f, 0.f, 5.f, 6.f));
    Choices->AddChildToOverlay(WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("VB_Choices")));
    Root->AddChildToOverlay(Choices);
    Root->AddChildToOverlay(WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IMG_AdvanceHint")));
    Root->AddChildToOverlay(WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("IMG_AdvanceInstruction")));
    return Result;
}

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
    struct FRoomTestContext
    {
        UGameInstance* GI;
        UWorld* World;
        FRoomTestContext()
        {
            GI = NewObject<UGameInstance>(GEngine);
            GI->AddToRoot();
            GI->InitializeStandalone();
            World = GI->GetWorld();
        }
        ~FRoomTestContext()
        {
            GI->Shutdown();
            GEngine->DestroyWorldContext(World);
            World->DestroyWorld(false);
            GI->RemoveFromRoot();
        }
    };

    FRoomItemDialogueOption Level(FName Name)
    {
        FRoomItemDialogueOption O;
        O.Label = FText::FromName(Name);
        O.LevelName = Name;
        return O;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomStarsTest, "RoomInteraction.Dialogue.StarsLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomStarsTest::RunTest(const FString&)
{
    FRoomTestContext Context;
    ARoomDialogueTestItem* Item = Context.World->SpawnActor<ARoomDialogueTestItem>();
    Item->DialogueLines = { FText::FromString(TEXT("stars")) };
    UUserWidget* Widget = CreateWidget<UUserWidget>(Context.GI, URoomDialogueTestFocus::StaticClass());
    UOverlay* Overlay = Widget->WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("Overlay_Stars"));
    CastChecked<UOverlay>(Widget->WidgetTree->RootWidget)->AddChildToOverlay(Overlay);
    URoomItemDialogue* D = Widget->AddExtension<URoomItemDialogue>();
    if (!TestTrue(TEXT("start"), D->StartForItem(Item))) return false;
    TestEqual(TEXT("all six texture layers created"), Overlay->GetChildrenCount(), 6);
    UImage* Image = Cast<UImage>(Widget->GetWidgetFromName(TEXT("RoomRuntimeStars1")));
    if (!TestNotNull(TEXT("star image created from supplied texture"), Image)) return false;
    TestEqual(TEXT("parent is stars overlay"), Image->GetParent(), static_cast<UPanelWidget*>(Overlay));
    TestEqual(TEXT("starts transparent"), Image->GetRenderOpacity(), 0.f);
    TestTrue(TEXT("decoration does not block input"), Image->GetVisibility() == ESlateVisibility::HitTestInvisible);
    D->Tick(FGeometry(), 2.f);
    TestTrue(TEXT("fully visible at two seconds"), FMath::IsNearlyEqual(Image->GetRenderOpacity(), 1.f));
    for (int32 Layer = 2; Layer <= 6; ++Layer)
    {
        UImage* Other = Cast<UImage>(Widget->GetWidgetFromName(*FString::Printf(TEXT("RoomRuntimeStars%d"), Layer)));
        if (!TestNotNull(TEXT("independent layer exists"), Other)) return false;
        TestFalse(TEXT("layers do not blink in sync"), FMath::IsNearlyEqual(Other->GetRenderOpacity(), Image->GetRenderOpacity()));
    }
    D->Tick(FGeometry(), 2.f);
    TestTrue(TEXT("transparent at four seconds"), FMath::IsNearlyZero(Image->GetRenderOpacity()));
    D->Tick(FGeometry(), 1.f);
    TestTrue(TEXT("cycle repeats"), FMath::IsNearlyEqual(Image->GetRenderOpacity(), 0.5f));
    D->StartForItem(Item);
    TestEqual(TEXT("restarting does not duplicate images"), Overlay->GetChildrenCount(), 6);
    D->CloseDialogue();
    D->Tick(FGeometry(), 2.f);
    TestEqual(TEXT("closed dialogue stops star animation"), Image->GetRenderOpacity(), 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomRepeatLinesTest, "RoomInteraction.Dialogue.RepeatLinesSkipAutomaticComic",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomRepeatLinesTest::RunTest(const FString&)
{
    FRoomTestContext Context;
    ARoomDialogueTestItem* Item = Context.World->SpawnActor<ARoomDialogueTestItem>();
    Item->DialogueLines = { FText::FromString(TEXT("first visit")) };
    Item->RepeatDialogueLines = { FText::FromString(TEXT("welcome back")), FText::FromString(TEXT("choose again")) };
    Item->HasTriggeredBefore = true;
    Item->ComicSequence = NewObject<URoomComicSequence>();
    Item->ComicSequence->Layers = { NewObject<UTexture2D>() };
    UUserWidget* Widget = CreateWidget<UUserWidget>(Context.GI, URoomDialogueTestFocus::StaticClass());
    URoomItemDialogue* D = Widget->AddExtension<URoomItemDialogue>();
    TestTrue(TEXT("repeat starts"), D->StartForItem(Item));
    TestTrue(TEXT("repeat starts with dialogue"), D->Phase == ERoomDialoguePhase::Dialogue);
    D->Tick(FGeometry(), 10.f);
    UTextBlock* Text = CastChecked<UTextBlock>(Widget->GetWidgetFromName(TEXT("TXT_Dialogue")));
    TestEqual(TEXT("reads repeat lines, not first lines"), Text->GetText().ToString(), FString(TEXT("welcome back")));
    D->ContinueDialogue();
    D->Tick(FGeometry(), 10.f);
    TestEqual(TEXT("second repeat line"), Text->GetText().ToString(), FString(TEXT("choose again")));
    D->ContinueDialogue();
    TestTrue(TEXT("repeat ends in choices"), D->Phase == ERoomDialoguePhase::Choices);
    TestEqual(TEXT("comic not automatically started"), CastChecked<UOverlay>(Widget->GetWidgetFromName(TEXT("Overlay_ComicLayers")))->GetChildrenCount(), 0);
    TestTrue(TEXT("replay option retained"), D->Options.ContainsByPredicate([](const FRoomItemDialogueOption& O) { return O.bReplayComic; }));
    D->ReplayComic();
    TestTrue(TEXT("manual replay still works"), D->Phase == ERoomDialoguePhase::Comic);
    Item->RepeatDialogueLines.Reset();
    D->StartForItem(Item);
    TestTrue(TEXT("empty repeat lines skip directly to choices"), D->Phase == ERoomDialoguePhase::Choices);
    D->CloseDialogue();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomDialogueFlowTest, "RoomInteraction.Dialogue.FirstRepeatReplayAndInput",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomDialogueFlowTest::RunTest(const FString&)
{
    FRoomTestContext Context;
    ARoomDialogueTestItem* Item = Context.World->SpawnActor<ARoomDialogueTestItem>();
    Item->DialogueLines = { FText::FromString(TEXT("first")), FText::FromString(TEXT("second")) };
    Item->ComicSequence = NewObject<URoomComicSequence>();
    Item->ComicSequence->ComicId = TEXT("Comic0");
    Item->ComicSequence->Layers = { NewObject<UTexture2D>(), NewObject<UTexture2D>() };
    Item->FirstDialogueOptions = { Level(TEXT("Tutorial")) };
    UUserWidget* Widget = CreateWidget<UUserWidget>(Context.GI, URoomDialogueTestFocus::StaticClass());
    URoomItemDialogue* D = Widget->AddExtension<URoomItemDialogue>();
    if (!TestTrue(TEXT("start first interaction"), D->StartForItem(Item))) return false;
    TestTrue(TEXT("starts in dialogue"), D->Phase == ERoomDialoguePhase::Dialogue);
    UWidget* Instruction = Widget->GetWidgetFromName(TEXT("IMG_AdvanceInstruction"));
    TestTrue(TEXT("instruction visible without intercepting clicks"), Instruction->GetVisibility() == ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("instruction starts transparent"), Instruction->GetRenderOpacity(), 0.f);
    constexpr float HalfFade = 1.6f / 1.5f / 2.f;
    D->Tick(FGeometry(), HalfFade);
    TestTrue(TEXT("instruction fades in halfway"), FMath::IsNearlyEqual(Instruction->GetRenderOpacity(), 0.5f, 0.0001f));
    D->Tick(FGeometry(), HalfFade);
    TestTrue(TEXT("instruction reaches full opacity"), FMath::IsNearlyEqual(Instruction->GetRenderOpacity(), 1.f, 0.0001f));
    D->Tick(FGeometry(), 1.f);
    TestEqual(TEXT("instruction holds fully visible after one second"), Instruction->GetRenderOpacity(), 1.f);
    D->Tick(FGeometry(), 1.f);
    TestTrue(TEXT("instruction holds fully visible for two seconds"), FMath::IsNearlyEqual(Instruction->GetRenderOpacity(), 1.f, 0.0001f));
    D->Tick(FGeometry(), HalfFade);
    TestTrue(TEXT("instruction fades out halfway"), FMath::IsNearlyEqual(Instruction->GetRenderOpacity(), 0.5f, 0.0001f));
    D->Tick(FGeometry(), HalfFade);
    TestTrue(TEXT("instruction returns to transparent"), FMath::IsNearlyZero(Instruction->GetRenderOpacity()));
    D->Tick(FGeometry(), HalfFade);
    TestTrue(TEXT("instruction repeats fade in"), FMath::IsNearlyEqual(Instruction->GetRenderOpacity(), 0.5f, 0.0001f));
    TestFalse(TEXT("not marked seen on opening"), Item->HasTriggeredBefore);
    UOverlay* Layers = CastChecked<UOverlay>(Widget->GetWidgetFromName(TEXT("Overlay_ComicLayers")));
    TestEqual(TEXT("no comic images during dialogue"), Layers->GetChildrenCount(), 0);
    UWidget* Advance = Widget->GetWidgetFromName(TEXT("RoomRuntimeAdvanceSurface"));
    Advance->TakeWidget()->OnKeyDown(FGeometry(), FKeyEvent(EKeys::SpaceBar, FModifierKeysState(), 0, true, 0, 0));
    TestEqual(TEXT("holding Space does not advance"), CastChecked<UTextBlock>(Widget->GetWidgetFromName(TEXT("TXT_Dialogue")))->GetText().ToString(), FString(TEXT("first")));
    Advance->TakeWidget()->OnKeyDown(FGeometry(), FKeyEvent(EKeys::SpaceBar, FModifierKeysState(), 0, false, 0, 0));
    TestEqual(TEXT("Space advances one line"), CastChecked<UTextBlock>(Widget->GetWidgetFromName(TEXT("TXT_Dialogue")))->GetText().ToString(), FString(TEXT("second")));
    D->ContinueDialogue();
    TestTrue(TEXT("dialogue transitions into comic"), D->Phase == ERoomDialoguePhase::Comic);
    TestTrue(TEXT("instruction also visible in comic"), Instruction->GetVisibility() == ESlateVisibility::HitTestInvisible);
    TestEqual(TEXT("first layer on entry"), Layers->GetChildrenCount(), 1);
    D->ContinueDialogue();
    TestEqual(TEXT("layers accumulate"), Layers->GetChildrenCount(), 2);
    TestTrue(TEXT("last layer remains before next click"), D->Phase == ERoomDialoguePhase::Comic);
    D->ContinueDialogue();
    TestTrue(TEXT("choices after all images"), D->bChoicesVisible);
    TestTrue(TEXT("instruction collapsed in choices"), Instruction->GetVisibility() == ESlateVisibility::Collapsed);
    TestTrue(TEXT("completion marks seen"), Item->HasTriggeredBefore);
    TestEqual(TEXT("one level plus return"), D->Options.Num(), 2);
    TestTrue(TEXT("restart same extension"), D->StartForItem(Item));
    TestTrue(TEXT("repeat skips all dialogue and comic"), D->bChoicesVisible);
    TestTrue(TEXT("repeat choices keep instruction hidden"), Instruction->GetVisibility() == ESlateVisibility::Collapsed);
    TestEqual(TEXT("repeat includes replay option"), D->Options.Num(), 3);
    TestEqual(TEXT("no previous images on reopening"), Layers->GetChildrenCount(), 0);
    D->ReplayComic();
    TestTrue(TEXT("replay goes into comic"), D->Phase == ERoomDialoguePhase::Comic);
    TestEqual(TEXT("replay rebuilds from first image"), Layers->GetChildrenCount(), 1);
    D->Tick(FGeometry(), 0.3f);
    TestTrue(TEXT("slower second bubble waits at old timing"), Widget->GetWidgetFromName(TEXT("IMG_Bubble2"))->GetVisibility() == ESlateVisibility::Hidden);
    D->Tick(FGeometry(), 0.3f);
    TestTrue(TEXT("second bubble appears"), Widget->GetWidgetFromName(TEXT("IMG_Bubble2"))->GetVisibility() == ESlateVisibility::HitTestInvisible);
    TestTrue(TEXT("third bubble waits"), Widget->GetWidgetFromName(TEXT("IMG_Bubble3"))->GetVisibility() == ESlateVisibility::Hidden);
    D->Tick(FGeometry(), 0.5f);
    TestTrue(TEXT("third bubble appears"), Widget->GetWidgetFromName(TEXT("IMG_Bubble3"))->GetVisibility() == ESlateVisibility::HitTestInvisible);
    D->Tick(FGeometry(), 1.f);
    for (int32 I = 1; I <= 3; ++I)
        TestTrue(TEXT("all bubbles hide between cycles"), Widget->GetWidgetFromName(*FString::Printf(TEXT("IMG_Bubble%d"), I))->GetVisibility() == ESlateVisibility::Hidden);
    D->Tick(FGeometry(), 0.5f);
    TestTrue(TEXT("first bubble reappears next cycle"), Widget->GetWidgetFromName(TEXT("IMG_Bubble1"))->GetVisibility() == ESlateVisibility::HitTestInvisible);
    TestTrue(TEXT("second bubble waits next cycle"), Widget->GetWidgetFromName(TEXT("IMG_Bubble2"))->GetVisibility() == ESlateVisibility::Hidden);
    D->Tick(FGeometry(), 0.5f);
    TestTrue(TEXT("second bubble reappears next cycle"), Widget->GetWidgetFromName(TEXT("IMG_Bubble2"))->GetVisibility() == ESlateVisibility::HitTestInvisible);
    D->ContinueDialogue(); D->ContinueDialogue();
    TestTrue(TEXT("replay returns to choices"), D->bChoicesVisible);
    TestEqual(TEXT("replay does not duplicate options"), CastChecked<UVerticalBox>(Widget->GetWidgetFromName(TEXT("VB_Choices")))->GetChildrenCount(), 3);
    Item->ComicSequence->ComicId = TEXT("Comic1");
    TestTrue(TEXT("Comic1 restarts"), D->StartForItem(Item));
    D->ReplayComic();
    D->Tick(FGeometry(), 2.1f);
    TestTrue(TEXT("Comic1 also has a blank beat"), Widget->GetWidgetFromName(TEXT("IMG_Bubble1"))->GetVisibility() == ESlateVisibility::Hidden);
    D->Tick(FGeometry(), 0.5f);
    TestTrue(TEXT("Comic1 also loops"), Widget->GetWidgetFromName(TEXT("IMG_Bubble1"))->GetVisibility() == ESlateVisibility::HitTestInvisible);
    D->CloseDialogue();
    TestTrue(TEXT("close hides instruction"), Instruction->GetVisibility() == ESlateVisibility::Collapsed);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomChoiceLayoutTest, "RoomInteraction.Dialogue.BackgroundPaddingAndComic2",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomChoiceLayoutTest::RunTest(const FString&)
{
    FRoomTestContext Context;
    UUserWidget* Widget = CreateWidget<UUserWidget>(Context.GI, URoomDialogueTestFocus::StaticClass());
    URoomItemDialogue* D = Widget->AddExtension<URoomItemDialogue>();
    UOverlaySlot* Stretch = CastChecked<UOverlaySlot>(Widget->GetWidgetFromName(TEXT("IMG_ChoiceBG_Stretch"))->Slot);
    UVerticalBoxSlot* Bottom = CastChecked<UVerticalBoxSlot>(Widget->GetWidgetFromName(TEXT("IMG_ChoiceBG_Bottom"))->Slot);
    TestTrue(TEXT("five rows"), D->Start({}, { Level(TEXT("A")), Level(TEXT("B")), Level(TEXT("C")), Level(TEXT("D")) }, true));
    TestEqual(TEXT("five stretch retains four-row value"), Stretch->GetPadding().Top, 90.f);
    TestEqual(TEXT("five bottom top"), Bottom->GetPadding().Top, 90.f);
    TestEqual(TEXT("five preserves bottom side padding"), Bottom->GetPadding().Left, 4.f);
    TestTrue(TEXT("four rows after five"), D->Start({}, { Level(TEXT("A")), Level(TEXT("B")), Level(TEXT("C")) }, true));
    TestEqual(TEXT("four stretch top"), Stretch->GetPadding().Top, 90.f);
    TestEqual(TEXT("four bottom top"), Bottom->GetPadding().Top, 70.f);
    TestTrue(TEXT("three rows"), D->Start({}, { Level(TEXT("A")), Level(TEXT("B")) }, true));
    TestEqual(TEXT("three stretch top"), Stretch->GetPadding().Top, 50.f);
    TestEqual(TEXT("three restores bottom"), Bottom->GetPadding().Top, 0.f);
    TestTrue(TEXT("two rows"), D->Start({}, { Level(TEXT("A")) }, true));
    TestEqual(TEXT("two restores original stretch"), Stretch->GetPadding().Top, 30.f);
    TestEqual(TEXT("other padding preserved"), Stretch->GetPadding().Left, 1.f);
    ARoomDialogueTestItem* Item = Context.World->SpawnActor<ARoomDialogueTestItem>();
    Item->ComicSequence = NewObject<URoomComicSequence>();
    Item->ComicSequence->ComicId = TEXT("Comic2");
    Item->ComicSequence->Layers.Add(NewObject<UTexture2D>());
    TestTrue(TEXT("Comic2 starts"), D->StartForItem(Item));
    D->Tick(FGeometry(), 2.f);
    TestTrue(TEXT("Comic2 hides bubbles"), Widget->GetWidgetFromName(TEXT("IMG_Bubble1"))->GetVisibility() == ESlateVisibility::Hidden);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomCameraReturnTest, "RoomInteraction.Dialogue.ReturnCameraAndCloseUI",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomCameraReturnTest::RunTest(const FString&)
{
    FRoomTestContext Context;
    ARoomDialogueTestItem* Viewer = Context.World->SpawnActor<ARoomDialogueTestItem>();
    UCameraComponent* Camera = NewObject<UCameraComponent>(Viewer);
    Viewer->SetRootComponent(Camera);
    Camera->RegisterComponent();
    Camera->SetRelativeRotation(FRotator(-40.f, 170.f, 0.f));
    Camera->SetFieldOfView(40.f);
    UUserWidget* Widget = CreateWidget<UUserWidget>(Context.GI, URoomDialogueTestFocus::StaticClass());
    URoomItemDialogue* Dialogue = Widget->AddExtension<URoomItemDialogue>();
    if (!TestTrue(TEXT("return test opens choices"), Dialogue->Start({}, {}, true))) return false;
    const FRotator Saved(-10.f, -170.f, 0.f);
    FLatentActionInfo Info(0, 100, TEXT("OnReturnFinished"), Viewer);
    URoomCameraReturnLibrary::ReturnToRoom(Viewer, Info, Widget, Camera, Saved, 80.f, 0.8f);
    TestTrue(TEXT("return immediately hides focus UI"), Widget->GetVisibility() == ESlateVisibility::Collapsed);
    TestEqual(TEXT("camera does not snap at start"), Camera->FieldOfView, 40.f);
    auto Step = [&](float Delta)
    {
        Context.World->GetLatentActionManager().BeginFrame();
        Context.World->GetLatentActionManager().ProcessLatentActions(Viewer, Delta);
    };
    Step(0.4f);
    TestTrue(TEXT("camera FOV halfway through return"), FMath::IsNearlyEqual(Camera->FieldOfView, 60.f));
    TestTrue(TEXT("rotation follows short path across 180 degrees"), FMath::Abs(Camera->GetRelativeRotation().Yaw) > 160.f);
    TestEqual(TEXT("return not completed early"), Viewer->ReturnCompletionCount, 0);
    // Re-entering the same latent node must not restart the return or change its destination.
    URoomCameraReturnLibrary::ReturnToRoom(Viewer, Info, Widget, Camera, FRotator::ZeroRotator, 100.f, 3.f);
    Step(0.4f);
    TestTrue(TEXT("exact saved rotation restored"), Camera->GetRelativeRotation().Equals(Saved, 0.001f));
    TestEqual(TEXT("exact saved FOV restored"), Camera->FieldOfView, 80.f);
    TestEqual(TEXT("return completed once"), Viewer->ReturnCompletionCount, 1);
    TestTrue(TEXT("dialogue closed at completion"), Dialogue->Phase == ERoomDialoguePhase::Closed);
    Step(0.4f);
    TestEqual(TEXT("no duplicate completion"), Viewer->ReturnCompletionCount, 1);

    Info.UUID = 101;
    URoomCameraReturnLibrary::ReturnToRoom(Viewer, Info, nullptr, Camera, FRotator::ZeroRotator, 90.f, 0.f);
    Step(0.f);
    TestEqual(TEXT("zero duration returns immediately"), Camera->FieldOfView, 90.f);
    TestEqual(TEXT("zero duration still completes"), Viewer->ReturnCompletionCount, 2);
    Info.UUID = 102;
    URoomCameraReturnLibrary::ReturnToRoom(Viewer, Info, Widget, nullptr, Saved, 80.f, 0.8f);
    Step(0.f);
    TestEqual(TEXT("missing camera cannot strand execution"), Viewer->ReturnCompletionCount, 3);
    return true;
}
#endif
