#include "RoomLevelProgress.h"
#include "Engine/Blueprint.h"
#include "EdGraphSchema_K2.h"
#include "K2Node_CallFunction.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

int32 ConnectRoomLevels()
{
    UBlueprint* Viewer = LoadObject<UBlueprint>(nullptr, TEXT("/Game/BP_RoomViewer.BP_RoomViewer"));
    UBlueprint* Item = LoadObject<UBlueprint>(nullptr, TEXT("/Game/BP_InteractableItem.BP_InteractableItem"));
    if (!Viewer || !Item || Viewer->UbergraphPages.Num() != 1) return 1;
    UEdGraph* Graph = Viewer->UbergraphPages[0];
    auto Find = [Graph](const TCHAR* Name) -> UEdGraphNode*
    {
        for (UEdGraphNode* N : Graph->Nodes) if (N->GetName() == Name) return N;
        return nullptr;
    };
    // Refuse to patch an unexpected layout. Named generated nodes make reruns idempotent.
    if (!Find(TEXT("RoomProgress_Enter")))
    {
        UK2Node_CallFunction* Old = Cast<UK2Node_CallFunction>(Find(TEXT("K2Node_CallFunction_33")));
        UEdGraphNode* Selected = Find(TEXT("K2Node_CustomEvent_1"));
        UEdGraphNode* Return = Find(TEXT("K2Node_CallFunction_30"));
        UEdGraphNode* InitEnd = Find(TEXT("K2Node_CallFunction_11"));
        if (!Old || Old->FunctionReference.GetMemberName() != TEXT("OpenLevel") || !Selected || !Return || !InitEnd
            || Old->GetExecPin()->LinkedTo.Num() != 1 || !InitEnd->FindPin(TEXT("then"))->LinkedTo.IsEmpty()) return 2;
        auto AddCall = [Graph](UClass* Class, FName Function, const TCHAR* Name, int32 X, int32 Y)
        {
            UK2Node_CallFunction* Node = NewObject<UK2Node_CallFunction>(Graph, Name, RF_Transactional);
            Node->SetFromFunction(Class->FindFunctionByName(Function));
            Node->CreateNewGuid();
            Graph->AddNode(Node, false, false);
            Node->PostPlacedNewNode();
            Node->AllocateDefaultPins();
            Node->NodePosX = X;
            Node->NodePosY = Y;
            return Node;
        };
        bool Valid = true;
        const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
        auto Link = [&](UEdGraphPin* A, UEdGraphPin* B)
        {
            if (!A || !B || !Schema->TryCreateConnection(A, B)) Valid = false;
        };
        UK2Node_CallFunction* Getter = AddCall(URoomLevelProgressLibrary::StaticClass(), TEXT("GetRoomLevelProgress"), TEXT("RoomProgress_GetForEnter"), Old->NodePosX - 330, Old->NodePosY + 180);
        UK2Node_CallFunction* Enter = AddCall(URoomLevelProgress::StaticClass(), TEXT("EnterRoomLevel"), TEXT("RoomProgress_Enter"), Old->NodePosX, Old->NodePosY);
        Link(Getter->GetReturnValuePin(), Enter->FindPin(TEXT("self")));
        Link(Selected->FindPin(TEXT("LevelName")), Enter->FindPin(TEXT("LevelName")));
        for (const TCHAR* Pin : {TEXT("FocusUI"), TEXT("Camera"), TEXT("SavedRotation"), TEXT("SavedFOV")})
        {
            UEdGraphPin* Source = Return->FindPin(Pin);
            if (!Source || Source->LinkedTo.Num() != 1) return 3;
            Link(Source->LinkedTo[0], Enter->FindPin(Pin));
        }
        UEdGraphPin* ExecSource = Old->GetExecPin()->LinkedTo[0];
        Old->BreakAllNodeLinks();
        Graph->RemoveNode(Old);
        Link(ExecSource, Enter->GetExecPin());
        UK2Node_CallFunction* RestoreGetter = AddCall(URoomLevelProgressLibrary::StaticClass(), TEXT("GetRoomLevelProgress"), TEXT("RoomProgress_GetForRestore"), InitEnd->NodePosX + 350, InitEnd->NodePosY + 220);
        UK2Node_CallFunction* Restore = AddCall(URoomLevelProgress::StaticClass(), TEXT("RestoreRoomAfterLevel"), TEXT("RoomProgress_Restore"), InitEnd->NodePosX + 680, InitEnd->NodePosY);
        Link(RestoreGetter->GetReturnValuePin(), Restore->FindPin(TEXT("self")));
        Link(Return->FindPin(TEXT("Camera"))->LinkedTo[0], Restore->FindPin(TEXT("Camera")));
        Link(InitEnd->FindPin(TEXT("then")), Restore->GetExecPin());
        if (!Valid) return 4;
    }
    if (FBlueprintEditorUtils::FindNewVariableIndex(Item, TEXT("EntranceId")) == INDEX_NONE)
    {
        FEdGraphPinType Type;
        Type.PinCategory = UEdGraphSchema_K2::PC_Name;
        if (!FBlueprintEditorUtils::AddMemberVariable(Item, TEXT("EntranceId"), Type)) return 5;
        FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(Item, TEXT("EntranceId"), false);
    }
    for (UBlueprint* BP : { Item, Viewer })
    {
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
        FCompilerResultsLog Results;
        FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
        if (Results.NumErrors != 0 || BP->Status == BS_Error) return 6;
    }
    for (UBlueprint* BP : { Item, Viewer })
    {
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        Args.SaveFlags = SAVE_NoError;
        const FString Filename = FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
        if (!UPackage::SavePackage(BP->GetOutermost(), BP, *Filename, Args)) return 7;
    }
    UE_LOG(LogTemp, Display, TEXT("Room wiring saved: EnterRoomLevel, RestoreRoomAfterLevel, EntranceId. Both Blueprints compiled."));
    return 0;
}

int32 AddRepeatDialogueLines()
{
    UBlueprint* BP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/BP_InteractableItem.BP_InteractableItem"));
    if (!BP) return 1;
    const FName Name(TEXT("RepeatDialogueLines"));
    if (FBlueprintEditorUtils::FindNewVariableIndex(BP, Name) == INDEX_NONE)
    {
        FEdGraphPinType Type;
        Type.PinCategory = UEdGraphSchema_K2::PC_Text;
        Type.ContainerType = EPinContainerType::Array;
        if (!FBlueprintEditorUtils::AddMemberVariable(BP, Name, Type)) return 2;
    }
    FBlueprintEditorUtils::SetBlueprintOnlyEditableFlag(BP, Name, false);
    FBlueprintEditorUtils::SetBlueprintVariableCategory(BP, Name, nullptr, FText::FromString(TEXT("Dialogue")));
    FBlueprintEditorUtils::SetBlueprintVariableMetaData(BP, Name, nullptr, TEXT("ToolTip"), TEXT("Dialogue for the second and later visits. Empty skips directly to choices. Does not automatically replay the comic."));
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
    if (Results.NumErrors || BP->Status == BS_Error) return 3;
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    const FString Filename = FPackageName::LongPackageNameToFilename(BP->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
    return UPackage::SavePackage(BP->GetOutermost(), BP, *Filename, Args) ? 0 : 4;
}
