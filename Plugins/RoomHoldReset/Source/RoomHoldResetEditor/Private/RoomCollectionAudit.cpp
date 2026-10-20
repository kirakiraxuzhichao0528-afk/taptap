// Read-only report on the collection-page textures: canvas size, the box that actually holds pixels,
// and whether the root 1..7 images duplicate Stars/1..7. Run: -run=RoomComicImport -AuditCollection

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/AssetData.h"
#include "Engine/Texture2D.h"
#include "Misc/Crc.h"
#include "Misc/PackageName.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomCollectionAudit, Log, All);

int32 AuditRoomCollectionAssets()
{
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.SearchAllAssets(true);
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(TEXT("/Game/UI/Room/UIAssets/Colletcion"), Assets, true);
    Assets.Sort([](const FAssetData& A, const FAssetData& B) { return A.PackageName.LexicalLess(B.PackageName); });

    for (const FAssetData& Asset : Assets)
    {
        UTexture2D* Texture = Cast<UTexture2D>(Asset.GetAsset());
        if (!Texture) continue;
        const int32 W = Texture->Source.GetSizeX(), H = Texture->Source.GetSizeY();
        TArray64<uint8> Mip;
        int32 MinX = W, MinY = H, MaxX = -1, MaxY = -1;
        uint32 Crc = 0;
        if (Texture->Source.GetFormat() == TSF_BGRA8 && Texture->Source.GetMipData(Mip, 0) && Mip.Num() >= int64(W) * H * 4)
        {
            Crc = FCrc::MemCrc32(Mip.GetData(), int32(Mip.Num()));
            for (int32 Y = 0; Y < H; ++Y)
                for (int32 X = 0; X < W; ++X)
                    if (Mip[(int64(Y) * W + X) * 4 + 3] > 8)
                    {
                        MinX = FMath::Min(MinX, X); MaxX = FMath::Max(MaxX, X);
                        MinY = FMath::Min(MinY, Y); MaxY = FMath::Max(MaxY, Y);
                    }
        }
        const FString Box = MaxX < 0 ? TEXT("(no alpha data / not BGRA8)")
            : FString::Printf(TEXT("content x %d-%d y %d-%d"), MinX, MaxX, MinY, MaxY);
        UE_LOG(LogRoomCollectionAudit, Display, TEXT("%s | canvas %dx%d | %s | crc %08x"),
            *Asset.PackageName.ToString(), W, H, *Box, Crc);
    }
    return 0;
}

#include "Materials/Material.h"
#include "Materials/MaterialExpressionSceneTexture.h"

// Read-only report on a material: domain, blendable location, scalar parameter defaults, node counts.
// Run: -run=RoomComicImport -AuditMaterial=/Game/Art/Level0/M_Transition/M_Memory.M_Memory
int32 AuditRoomMaterial(const FString& Path)
{
    UMaterial* Material = LoadObject<UMaterial>(nullptr, *Path);
    if (!Material)
    {
        UE_LOG(LogRoomCollectionAudit, Error, TEXT("Cannot load %s"), *Path);
        return 1;
    }
    UE_LOG(LogRoomCollectionAudit, Display, TEXT("%s | domain %d | blendable location %d | blend mode %d | priority %d"),
        *Path, int32(Material->MaterialDomain), int32(Material->BlendableLocation), int32(Material->BlendMode), Material->BlendablePriority);
    TArray<FMaterialParameterInfo> Infos;
    TArray<FGuid> Ids;
    Material->GetAllScalarParameterInfo(Infos, Ids);
    for (const FMaterialParameterInfo& Info : Infos)
    {
        float Value = 0.f;
        Material->GetScalarParameterDefaultValue(Info, Value);
        UE_LOG(LogRoomCollectionAudit, Display, TEXT("scalar %s = %f"), *Info.Name.ToString(), Value);
    }
    TMap<FString, int32> Counts;
    for (UMaterialExpression* Expression : Material->GetExpressions())
        if (Expression) Counts.FindOrAdd(Expression->GetClass()->GetName())++;
    for (const auto& Pair : Counts)
        UE_LOG(LogRoomCollectionAudit, Display, TEXT("node %s x%d"), *Pair.Key, Pair.Value);

    // Full graph: every node with its settings and what feeds each input, to reconstruct the formula.
    const TArray<TObjectPtr<UMaterialExpression>> Expressions(Material->GetExpressions());
    auto Id = [&Expressions](const UMaterialExpression* E) { return Expressions.IndexOfByKey(E); };
    for (int32 I = 0; I < Expressions.Num(); ++I)
    {
        UMaterialExpression* E = Expressions[I];
        if (!E) continue;
        FString Line = FString::Printf(TEXT("#%d %s"), I, *E->GetClass()->GetName().Replace(TEXT("MaterialExpression"), TEXT("")));
        for (TFieldIterator<FProperty> It(E->GetClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
        {
            if (It->IsA<FStructProperty>() || It->IsA<FArrayProperty>()) continue;
            FString Value;
            It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(E), nullptr, E, PPF_None);
            if (!Value.IsEmpty() && Value.Len() < 80) Line += FString::Printf(TEXT(" %s=%s"), *It->GetName(), *Value);
        }
        for (int32 In = 0; FExpressionInput* Input = E->GetInput(In); ++In)
            if (Input->Expression)
                Line += FString::Printf(TEXT(" | in[%s]<-#%d.o%d"), *E->GetInputName(In).ToString(), Id(Input->Expression), Input->OutputIndex);
        UE_LOG(LogRoomCollectionAudit, Display, TEXT("%s"), *Line);
    }
    UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
    if (Data && Data->EmissiveColor.Expression)
        UE_LOG(LogRoomCollectionAudit, Display, TEXT("Emissive <- #%d.o%d"), Id(Data->EmissiveColor.Expression), Data->EmissiveColor.OutputIndex);
    return 0;
}

// Read-only dump of a widget blueprint's tree: -run=RoomComicImport -AuditWidget=/Game/UI/Title/WBP_TitleScreen
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/PanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"

namespace
{
    FString SlotText(const UPanelSlot* Slot)
    {
        if (!Slot) return TEXT("");
        FString Out;
        for (TFieldIterator<FProperty> It(Slot->GetClass()); It; ++It)
        {
            if (It->GetOwnerClass() == UPanelSlot::StaticClass() || It->GetOwnerClass() == UVisual::StaticClass()) continue;
            FString Value;
            It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(Slot), nullptr, nullptr, PPF_None);
            Out += FString::Printf(TEXT(" %s=%s"), *It->GetName(), *Value);
        }
        return Out;
    }

    void DumpWidget(const UWidget* Widget, int32 Depth)
    {
        if (!Widget) return;
        FString Extra;
        if (const UImage* Image = Cast<UImage>(Widget))
            Extra = FString::Printf(TEXT(" brush=%s size=%s draw=%d tint=%s"), *GetNameSafe(Image->GetBrush().GetResourceObject()),
                *Image->GetBrush().ImageSize.ToString(), int32(Image->GetBrush().DrawAs.GetValue()), *Image->GetColorAndOpacity().ToString());
        else if (const UTextBlock* Text = Cast<UTextBlock>(Widget))
            Extra = FString::Printf(TEXT(" text=\"%s\" font=%s size=%.0f color=%s"), *Text->GetText().ToString(),
                *GetNameSafe(Text->GetFont().FontObject), Text->GetFont().Size,
                *Text->GetColorAndOpacity().GetSpecifiedColor().ToString());
        else if (const UButton* Button = Cast<UButton>(Widget))
            Extra = FString::Printf(TEXT(" normal=%s/%d hovered=%s/%d bg=%s focusable=%d"),
                *GetNameSafe(Button->GetStyle().Normal.GetResourceObject()), int32(Button->GetStyle().Normal.DrawAs.GetValue()),
                *GetNameSafe(Button->GetStyle().Hovered.GetResourceObject()), int32(Button->GetStyle().Hovered.DrawAs.GetValue()),
                *Button->GetBackgroundColor().ToString(), int32(Button->GetIsFocusable()));
        UE_LOG(LogRoomCollectionAudit, Display, TEXT("%s%s [%s] vis=%d op=%.2f xf=%s |%s%s"), *FString::ChrN(Depth * 2, TEXT(' ')),
            *Widget->GetName(), *Widget->GetClass()->GetName(), int32(Widget->GetVisibility()), Widget->GetRenderOpacity(),
            *Widget->GetRenderTransform().Translation.ToString(), *SlotText(Widget->Slot), *Extra);
        if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
            for (int32 I = 0; I < Panel->GetChildrenCount(); ++I) DumpWidget(Panel->GetChildAt(I), Depth + 1);
    }
}

int32 AuditRoomWidget(const FString& Path)
{
    const FString ClassPath = Path + TEXT(".") + FPackageName::GetShortName(Path) + TEXT("_C");
    UWidgetBlueprintGeneratedClass* Class = LoadObject<UWidgetBlueprintGeneratedClass>(nullptr, *ClassPath);
    if (!Class) { UE_LOG(LogRoomCollectionAudit, Error, TEXT("No widget class %s"), *ClassPath); return 1; }
    if (const UUserWidget* Defaults = Cast<UUserWidget>(Class->GetDefaultObject()))
        UE_LOG(LogRoomCollectionAudit, Display, TEXT("Design size %s mode %d"), *Defaults->DesignTimeSize.ToString(), int32(Defaults->DesignSizeMode));
    const UWidgetTree* Tree = Class->GetWidgetTreeArchetype();
    if (!Tree) { UE_LOG(LogRoomCollectionAudit, Error, TEXT("No widget tree")); return 1; }
    DumpWidget(Tree->RootWidget, 0);
    return 0;
}

// Read-only list of /Game packages nothing in the game reaches: -run=RoomComicImport -AuditUnused
// Roots: the startup / room map and its external actors, the RoomTests folder (catalog + test maps), and the
// folders / assets the plugin loads by path. Everything reachable from them through any dependency (hard or
// soft) is kept; the rest is printed with its size, grouped by top folder.
#include "HAL/FileManager.h"

int32 AuditRoomUnused()
{
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.SearchAllAssets(true);
    TArray<FAssetData> All;
    Registry.GetAssetsByPath(TEXT("/Game"), All, true, true);
    TSet<FName> Packages;
    for (const FAssetData& Asset : All) Packages.Add(Asset.PackageName);

    const TCHAR* RootPrefixes[] = {
        TEXT("/Game/Untitled"), TEXT("/Game/__ExternalActors__/Untitled/"), TEXT("/Game/__ExternalObjects__/Untitled/"),
        TEXT("/Game/RoomTests/"), TEXT("/Game/UI/Room/UIAssets/Colletcion/"), TEXT("/Game/UI/Room/UIAssets/WBP_ItemFocus/"),
        TEXT("/Game/UI/Room/Comic/Imported/"), TEXT("/Game/UI/Room/Fonts/"), TEXT("/Game/UI/Room/Comic/M_ComicMosaic"),
        TEXT("/Game/UI/Room/UIAssets/MainMenu/开机页占位图"), TEXT("/Game/UI/Room/UIAssets/anywhere"), TEXT("/Game/UI/Room/UIAssets/seat"),
        TEXT("/Game/UI/Room/WBP_CollectLevel"), TEXT("/Game/UI/Room/WBP_Collection"), TEXT("/Game/UI/Room/WBP_ItemFocus"),
        TEXT("/Game/UI/Title/M_ScreenGlass"), TEXT("/Game/UI/Title/WBP_TitleScreen"), TEXT("/Game/Materials/M_ItemOutline"),
        TEXT("/Game/Art/Level0/M_Transition/M_Memory"), TEXT("/Game/BP_InteractableItem"), TEXT("/Game/BP_RoomViewer"),
    };
    TArray<FName> Queue;
    TSet<FName> Kept;
    for (FName Package : Packages)
    {
        const FString Name = Package.ToString();
        for (const TCHAR* Prefix : RootPrefixes)
            if (Name == Prefix || (FString(Prefix).EndsWith(TEXT("/")) && Name.StartsWith(Prefix)))
            {
                Kept.Add(Package);
                Queue.Add(Package);
                break;
            }
    }
    while (!Queue.IsEmpty())
    {
        const FName Package = Queue.Pop();
        TArray<FName> Dependencies;
        Registry.GetDependencies(Package, Dependencies, UE::AssetRegistry::EDependencyCategory::Package);
        for (FName Dependency : Dependencies)
        {
            if (Dependency.ToString().StartsWith(TEXT("/Game/")) && !Packages.Contains(Dependency))
                UE_LOG(LogRoomCollectionAudit, Warning, TEXT("MISSING %s (needed by %s)"), *Dependency.ToString(), *Package.ToString());
            if (Packages.Contains(Dependency) && !Kept.Contains(Dependency))
            {
                Kept.Add(Dependency);
                Queue.Add(Dependency);
            }
        }
    }

    TMap<FString, TPair<int32, int64>> Folders;
    int64 TotalSize = 0;
    TArray<FString> Lines;
    for (FName Package : Packages)
    {
        if (Kept.Contains(Package)) continue;
        const FString Name = Package.ToString();
        FString File;
        int64 Size = 0;
        if (FPackageName::DoesPackageExist(Name, &File)) Size = IFileManager::Get().FileSize(*File);
        FString Top = Name.RightChop(6);
        int32 Slash;
        Top = Top.FindChar(TEXT('/'), Slash) ? Top.Left(Slash) : TEXT("(root)");
        TPair<int32, int64>& Folder = Folders.FindOrAdd(Top);
        ++Folder.Key;
        Folder.Value += Size;
        TotalSize += Size;
        Lines.Add(FString::Printf(TEXT("UNUSED %s | %.1f KB"), *Name, Size / 1024.0));
    }
    Lines.Sort();
    for (const FString& Line : Lines) UE_LOG(LogRoomCollectionAudit, Display, TEXT("%s"), *Line);
    for (const auto& Folder : Folders)
        UE_LOG(LogRoomCollectionAudit, Display, TEXT("FOLDER %s | %d packages | %.1f MB"), *Folder.Key, Folder.Value.Key, Folder.Value.Value / 1048576.0);
    UE_LOG(LogRoomCollectionAudit, Display, TEXT("TOTAL %d unused of %d packages | %.1f MB"), Lines.Num(), Packages.Num(), TotalSize / 1048576.0);
    return 0;
}

// Loads every /Game package once, so missing imports show up in the log (LogLinker "Failed import" etc.):
// -run=RoomComicImport -AuditLoad
int32 AuditRoomLoad()
{
    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.SearchAllAssets(true);
    TArray<FAssetData> All;
    Registry.GetAssetsByPath(TEXT("/Game"), All, true, true);
    TSet<FName> Done;
    int32 Failed = 0;
    for (const FAssetData& Asset : All)
    {
        if (Done.Contains(Asset.PackageName)) continue;
        Done.Add(Asset.PackageName);
        if (!LoadPackage(nullptr, *Asset.PackageName.ToString(), LOAD_None))
        {
            ++Failed;
            UE_LOG(LogRoomCollectionAudit, Error, TEXT("LOADFAIL %s"), *Asset.PackageName.ToString());
        }
        if (Done.Num() % 50 == 0) CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
    }
    UE_LOG(LogRoomCollectionAudit, Display, TEXT("LOADED %d packages, %d failed"), Done.Num(), Failed);
    return Failed ? 1 : 0;
}
