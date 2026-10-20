#include "MainHUDTips.h"
#include "RoomDialogueTestWidgets.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomCollectionTabsTest, "RoomInteraction.Collection.TabsAndInnerClose",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomCollectionTabsTest::RunTest(const FString&)
{
    UGameInstance* GI = NewObject<UGameInstance>(GEngine);
    GI->AddToRoot();
    GI->InitializeStandalone();
    UWorld* World = GI->GetWorld();
    UUserWidget* Panel = CreateWidget<UUserWidget>(GI, URoomDialogueTestFocus::StaticClass());
    UOverlay* Root = CastChecked<UOverlay>(Panel->WidgetTree->RootWidget);
    for (const TCHAR* Name : {TEXT("BTN_TabCollection"), TEXT("BTN_TabSettings"), TEXT("BTN_CloseCollection"), TEXT("BTN_CloseWindow")})
        Root->AddChildToOverlay(Panel->WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name));
    for (const TCHAR* Name : {TEXT("IMG_Frame"), TEXT("IMG_FrameDecoration"), TEXT("IMG_TabCollectionBG"), TEXT("IMG_TabSettingsBG"), TEXT("Overlay_Decration"),
        TEXT("Overlay_Stickers"), TEXT("VB_Categories"), TEXT("Overlay_Details"), TEXT("Overlay_Stars")})
        Root->AddChildToOverlay(Panel->WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name));
    UMainHUDTipsController* Controller = Panel->AddExtension<UMainHUDTipsController>();
    Controller->CollectionPanel = Panel;
    TestTrue(TEXT("bind buttons"), Controller->BindCollectionControls());
    TestTrue(TEXT("rebinding is safe"), Controller->BindCollectionControls());
    auto Click = [Panel](const TCHAR* Name) { CastChecked<UButton>(Panel->GetWidgetFromName(Name))->OnClicked.Broadcast(); };
    auto Visible = [Panel](const TCHAR* Name) {
        const ESlateVisibility V = Panel->GetWidgetFromName(Name)->GetVisibility();
        return V != ESlateVisibility::Hidden && V != ESlateVisibility::Collapsed;
    };
    Controller->SelectCollectionTab(1);
    TestTrue(TEXT("collection selected on entry"), Visible(TEXT("IMG_TabCollectionBG")));
    TestFalse(TEXT("settings initially off"), Visible(TEXT("IMG_TabSettingsBG")));
    Click(TEXT("BTN_TabCollection"));
    TestFalse(TEXT("second click deselects"), Visible(TEXT("IMG_TabCollectionBG")));
    TestFalse(TEXT("contents hidden"), Visible(TEXT("Overlay_Details")));
    Click(TEXT("BTN_TabSettings"));
    TestTrue(TEXT("settings selected"), Visible(TEXT("IMG_TabSettingsBG")));
    TestTrue(TEXT("shared settings controls shown"), Visible(TEXT("Room_SettingsContent")));
    TestFalse(TEXT("collection remains hidden"), Visible(TEXT("Overlay_Stickers")));
    Click(TEXT("BTN_TabCollection"));
    TestFalse(TEXT("switch clears settings"), Visible(TEXT("IMG_TabSettingsBG")));
    TestFalse(TEXT("switch hides settings controls"), Visible(TEXT("Room_SettingsContent")));
    TestTrue(TEXT("switch restores contents"), Visible(TEXT("Overlay_Details")));
    Click(TEXT("BTN_CloseCollection"));
    TestFalse(TEXT("inner close clears collection selection"), Visible(TEXT("IMG_TabCollectionBG")));
    TestFalse(TEXT("inner close hides its button"), Visible(TEXT("BTN_CloseCollection")));
    TestFalse(TEXT("inner close hides Frame2 background"), Visible(TEXT("IMG_FrameDecoration")));
    TestTrue(TEXT("inner close preserves outer frame"), Visible(TEXT("IMG_Frame")));
    TestTrue(TEXT("outer close stays available"), Visible(TEXT("BTN_CloseWindow")));
    Click(TEXT("BTN_TabCollection"));
    TestTrue(TEXT("can reopen contents"), Visible(TEXT("Overlay_Stickers")));
    TestTrue(TEXT("reopening restores Frame2 background"), Visible(TEXT("IMG_FrameDecoration")));
    Click(TEXT("BTN_CloseWindow"));
    TestEqual(TEXT("outer close resets selection state"), Controller->CollectionTab, 0);
    GI->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    GI->RemoveFromRoot();
    return true;
}
#endif
