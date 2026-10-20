#include "ComicLayerOrder.h"
#include "RoomItemDialogue.h"
#include "Engine/Texture2D.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomComicOrderTest, "RoomInteraction.Comic.NaturalLayerOrder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomComicOrderTest::RunTest(const FString&)
{
    TArray<FString> Files = { TEXT("10"), TEXT("2-10"), TEXT("1-2"), TEXT("2"), TEXT("1"), TEXT("1-1"), TEXT("2-2") };
    Files.Sort([](const FString& A, const FString& B) { return RoomComicImport::Less(A, B); });
    TestEqual(TEXT("numeric order, then nested text layers"), FString::Join(Files, TEXT(",")), FString(TEXT("1,1-1,1-2,2,2-2,2-10,10")));
    TArray<int32> Parts;
    TestFalse(TEXT("reject a missing segment"), RoomComicImport::ParseOrder(TEXT("1--2"), Parts));
    TestFalse(TEXT("reject unrelated PNGs"), RoomComicImport::ParseOrder(TEXT("cover"), Parts));
    TestTrue(TEXT("allow multi-digit text index"), RoomComicImport::ParseOrder(TEXT("4-10"), Parts));
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomComic1ImportedTest, "RoomInteraction.Comic.Comic1ImportedOrder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRoomComic1ImportedTest::RunTest(const FString&)
{
    const URoomComicSequence* Sequence = LoadObject<URoomComicSequence>(nullptr,
        TEXT("/Game/UI/Room/Comic/Imported/Comic1/DA_Comic1.DA_Comic1"));
    if (!TestNotNull(TEXT("Comic1 data asset"), Sequence)) return false;
    const TArray<FString> MainNames = { TEXT("S_01"), TEXT("1"), TEXT("1_1"), TEXT("1_2"),
        TEXT("2"), TEXT("3"), TEXT("3_1"), TEXT("4") };
    TestEqual(TEXT("main comic layer count"), Sequence->Layers.Num(), MainNames.Num());
    for (int32 I = 0; I < FMath::Min(Sequence->Layers.Num(), MainNames.Num()); ++I)
        TestEqual(TEXT("main layer order"), GetNameSafe(Sequence->Layers[I].Get()), FString(TEXT("T_Comic1_")) + MainNames[I]);
    TestEqual(TEXT("post-choice animation frame count"), Sequence->LevelEntryFrames.Num(), 9);
    for (int32 I = 0; I < Sequence->LevelEntryFrames.Num(); ++I)
        TestEqual(TEXT("post-choice frame order"), GetNameSafe(Sequence->LevelEntryFrames[I].Get()),
            FString::Printf(TEXT("T_Comic1_S_%02d"), I + 2));
    return true;
}
#endif
