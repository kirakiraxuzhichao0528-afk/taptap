#include "Engine/Blueprint.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "GameFramework/Actor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "UObject/UObjectIterator.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

int32 AuditRoomWiring()
{
    FString Report;
    for (const TCHAR* Path : {TEXT("/Game/BP_RoomViewer.BP_RoomViewer"), TEXT("/Game/BP_InteractableItem.BP_InteractableItem")})
    {
        UBlueprint* BP = LoadObject<UBlueprint>(nullptr, Path);
        if (!BP) return 1;
        Report += FString::Printf(TEXT("BLUEPRINT %s\n"), Path);
        for (const FBPVariableDescription& V : BP->NewVariables)
            Report += FString::Printf(TEXT(" VAR %s %s\n"), *V.VarName.ToString(), *V.VarType.PinCategory.ToString());
        for (UEdGraph* Graph : BP->UbergraphPages)
            for (UEdGraphNode* Node : Graph->Nodes)
            {
                Report += FString::Printf(TEXT(" NODE %s %s\n"), *Node->GetName(), *Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString().Replace(TEXT("\n"), TEXT(" ")));
                for (UEdGraphPin* Pin : Node->Pins)
                {
                    Report += FString::Printf(TEXT("  PIN %s %s default=%s object=%s"), Pin->Direction == EGPD_Input ? TEXT("IN") : TEXT("OUT"), *Pin->PinName.ToString(), *Pin->DefaultValue, *GetPathNameSafe(Pin->DefaultObject));
                    for (UEdGraphPin* Link : Pin->LinkedTo)
                        Report += FString::Printf(TEXT(" -> %s.%s"), *Link->GetOwningNode()->GetName(), *Link->PinName.ToString());
                    Report += TEXT("\n");
                }
            }
    }
    UWorld* World = LoadObject<UWorld>(nullptr, TEXT("/Game/Untitled.Untitled"));
    if (!World) return 1;
    TArray<FString> Packages;
    FFileHelper::LoadFileToStringArray(Packages, *(FPaths::ProjectSavedDir() / TEXT("RoomEntrancePackages.txt")));
    for (const FString& Filename : Packages)
    {
        FString Name;
        if (Filename.StartsWith(TEXT("/Game/"))) LoadPackage(nullptr, *Filename, LOAD_None);
        else if (FPackageName::TryConvertFilenameToLongPackageName(Filename, Name)) LoadPackage(nullptr, *Name, LOAD_None);
    }
    for (TObjectIterator<AActor> ActorIt; ActorIt; ++ActorIt)
    {
        AActor* Actor = *ActorIt;
        if (Actor->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)) continue;
        if (!Actor || !Actor->GetClass()->GetName().Contains(TEXT("BP_InteractableItem"))) continue;
        Report += FString::Printf(TEXT("ACTOR %s label=%s\n"), *Actor->GetName(), *Actor->GetActorLabel());
        for (TFieldIterator<FProperty> It(Actor->GetClass()); It; ++It)
        {
            FProperty* P = *It;
            if (P->GetOwnerClass() != Actor->GetClass()) continue;
            FString Value;
            P->ExportText_InContainer(0, Value, Actor, Actor, Actor, PPF_None);
            Report += FString::Printf(TEXT(" %s=%s\n"), *P->GetName(), *Value);
        }
    }
    return FFileHelper::SaveStringToFile(Report, *(FPaths::ProjectSavedDir() / TEXT("RoomWiringAudit.txt"))) ? 0 : 1;
}

int32 ConfigureDollEntrance()
{
    // Load only packages listed by the read-only audit, then match the confirmed actor label.
    if (AuditRoomWiring() != 0) return 1;
    int32 Changed = 0;
    for (TObjectIterator<AActor> ActorIt; ActorIt; ++ActorIt)
    {
        AActor* Actor = *ActorIt;
        if (Actor->HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)
            || Actor->GetActorLabel() != TEXT("BP_InteractableItem_Doll")) continue;
        FNameProperty* Property = FindFProperty<FNameProperty>(Actor->GetClass(), TEXT("EntranceId"));
        UPackage* Package = Actor->GetExternalPackage();
        if (!Property || !Package) return 2;
        const FName Previous = Property->GetPropertyValue_InContainer(Actor);
        if (!Previous.IsNone() && Previous != TEXT("Doll")) return 3;
        Actor->Modify();
        Property->SetPropertyValue_InContainer(Actor, TEXT("Doll"));
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Standalone;
        const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
        if (!UPackage::SavePackage(Package, nullptr, *Filename, Args)) return 4;
        ++Changed;
    }
    UE_LOG(LogTemp, Display, TEXT("Configured %d confirmed Doll entrance(s); other entrances left unchanged."), Changed);
    return Changed == 1 ? 0 : 5;
}

