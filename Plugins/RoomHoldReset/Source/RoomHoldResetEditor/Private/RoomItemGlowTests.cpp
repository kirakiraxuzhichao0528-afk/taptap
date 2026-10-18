#include "RoomItemGlow.h"
#include "RoomLevelProgress.h"
#include "RoomDialogueTestWidgets.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomOutlineSwitchTest, "RoomInteraction.Outline.DisableEnableAndCleanup",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomOutlineSwitchTest::RunTest(const FString&)
{
    IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("room.ItemOutline"));
    if (!TestNotNull(TEXT("outline switch registered"), Switch)) return false;
    const int32 Previous = Switch->GetInt();
    UGameInstance* GI = NewObject<UGameInstance>(GEngine);
    GI->AddToRoot();
    GI->InitializeStandalone();
    UWorld* World = GI->GetWorld();
    World->SetBegunPlay(true);
    URoomLevelCatalog* Catalog = NewObject<URoomLevelCatalog>(GI);
    FRoomLevelDefinition Level;
    Level.LevelId = TEXT("OutlineTest");
    Level.EntranceId = TEXT("Doll");
    Level.bInitiallyUnlocked = true;
    Catalog->Levels.Add(Level);
    GI->GetSubsystem<URoomLevelProgress>()->Configure(Catalog, TEXT("RoomOutline_NoSave"), false);
    ARoomDialogueTestItem* Item = World->SpawnActor<ARoomDialogueTestItem>();
    Item->EntranceId = TEXT("Doll");
    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Item);
    Item->AddInstanceComponent(Mesh);
    Mesh->RegisterComponent();
    URoomItemGlowSubsystem* Glow = World->GetSubsystem<URoomItemGlowSubsystem>();
    auto VolumeCount = [World]()
    {
        int32 Count = 0;
        for (TActorIterator<APostProcessVolume> It(World); It; ++It) ++Count;
        return Count;
    };
    Switch->Set(0, ECVF_SetByCode);
    Glow->Tick(0.1f);
    TestEqual(TEXT("default off creates no postprocess volume"), VolumeCount(), 0);
    TestFalse(TEXT("default off leaves Custom Depth disabled"), Mesh->bRenderCustomDepth);
    Switch->Set(1, ECVF_SetByCode);
    Glow->Tick(0.1f);
    TestEqual(TEXT("on creates one outline volume"), VolumeCount(), 1);
    TestTrue(TEXT("on enables item Custom Depth"), Mesh->bRenderCustomDepth);
    Switch->Set(0, ECVF_SetByCode);
    Glow->Tick(0.1f);
    TestEqual(TEXT("off removes outline volume"), VolumeCount(), 0);
    TestFalse(TEXT("off clears Custom Depth"), Mesh->bRenderCustomDepth);
    Glow->Tick(5.f);
    TestEqual(TEXT("off stays off after rescan interval"), VolumeCount(), 0);
    Switch->Set(1, ECVF_SetByCode);
    Glow->Tick(0.1f);
    TestTrue(TEXT("re-enable works without restarting game"), Mesh->bRenderCustomDepth);
    Switch->Set(0, ECVF_SetByCode);
    Glow->Tick(0.1f);
    World->SetBegunPlay(false);
    GI->Shutdown();
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    GI->RemoveFromRoot();
    Switch->Set(Previous, ECVF_SetByCode);
    return true;
}
#endif
