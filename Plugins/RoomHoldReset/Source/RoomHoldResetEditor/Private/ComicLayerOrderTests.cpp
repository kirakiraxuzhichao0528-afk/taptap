#include "ComicLayerOrder.h"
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
