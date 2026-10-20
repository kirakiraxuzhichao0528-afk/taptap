#include "Modules/ModuleManager.h"
#include "RoomItemDialogue.h"
#include "RoomComicImportCommandlet.h"
#include "Blueprint/UserWidget.h"
#include "ComicLayerOrder.h"
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "ToolMenus.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomComicImport, Log, All);

int32 BuildRoomPunctuationFont();
int32 BuildRoomItemOutlineMaterial();
int32 BuildRoomComicMosaicMaterial();

namespace
{
    bool SaveAsset(UObject* Asset)
    {
        UPackage* Package = Asset->GetOutermost();
        Package->MarkPackageDirty();
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        return UPackage::SavePackage(Package, Asset,
            *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
    }

    int32 ImportComics()
    {
        const FString Source = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("UI/Room/Comic"));
        TArray<FString> Directories;
        IFileManager::Get().FindFiles(Directories, *(Source / TEXT("Comic*")), false, true);
        Directories.Sort();
        FScopedSlowTask Progress(Directories.Num(), FText::FromString(TEXT("导入漫画图层")));
        if (!IsRunningCommandlet()) Progress.MakeDialog();
        int32 Imported = 0, Failed = 0;
        FAssetToolsModule& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools"));
        for (const FString& Folder : Directories)
        {
            Progress.EnterProgressFrame(1.f, FText::FromString(Folder));
            TArray<FString> Files;
            IFileManager::Get().FindFiles(Files, *(Source / Folder / TEXT("*.png")), true, false);
            Files.RemoveAll([](const FString& File)
            {
                TArray<int32> Parts;
                return !RoomComicImport::ParseOrder(FPaths::GetBaseFilename(File), Parts);
            });
            Files.Sort([](const FString& A, const FString& B)
                { return RoomComicImport::Less(FPaths::GetBaseFilename(A), FPaths::GetBaseFilename(B)); });
            if (Files.IsEmpty()) continue;
            const FString Destination = TEXT("/Game/UI/Room/Comic/Imported/") + Folder;
            TArray<UAssetImportTask*> Tasks;
            for (const FString& File : Files)
            {
                UAssetImportTask* Task = NewObject<UAssetImportTask>();
                Task->Filename = Source / Folder / File;
                Task->DestinationPath = Destination;
                Task->DestinationName = TEXT("T_") + Folder + TEXT("_") + FPaths::GetBaseFilename(File).Replace(TEXT("-"), TEXT("_"));
                Task->bAutomated = true;
                Task->bReplaceExisting = true;
                Task->bReplaceExistingSettings = false;
                Task->bSave = true;
                Task->bAsync = false;
                Tasks.Add(Task);
            }
            AssetTools.Get().ImportAssetTasks(Tasks);
            TArray<TObjectPtr<UTexture2D>> Layers;
            FIntPoint CanvasSize = FIntPoint::ZeroValue;
            bool Valid = true;
            for (UAssetImportTask* Task : Tasks)
            {
                UTexture2D* Texture = nullptr;
                for (UObject* Object : Task->GetObjects()) if (UTexture2D* T = Cast<UTexture2D>(Object)) { Texture = T; break; }
                if (!Texture)
                {
                    UE_LOG(LogRoomComicImport, Error, TEXT("Could not import %s"), *Task->Filename);
                    Valid = false;
                    break;
                }
                const FIntPoint Size(Texture->Source.GetSizeX(), Texture->Source.GetSizeY());
                if (CanvasSize == FIntPoint::ZeroValue) CanvasSize = Size;
                if (Size != CanvasSize)
                {
                    UE_LOG(LogRoomComicImport, Error, TEXT("%s canvas size differs from earlier layers; export the full transparent canvas."), *Task->Filename);
                    Valid = false;
                    break;
                }
                Texture->CompressionSettings = TC_EditorIcon;
                Texture->LODGroup = TEXTUREGROUP_UI;
                Texture->MipGenSettings = TMGS_NoMipmaps;
                Texture->SRGB = true;
                Texture->PostEditChange();
                if (!SaveAsset(Texture)) { Valid = false; break; }
                Layers.Add(Texture);
            }
            // Never replace a working sequence with a partial import.
            if (!Valid || Layers.Num() != Files.Num()) { ++Failed; continue; }
            const FString AssetName = TEXT("DA_") + Folder;
            const FString PackageName = Destination / AssetName;
            URoomComicSequence* Sequence = FPackageName::DoesPackageExist(PackageName)
                ? LoadObject<URoomComicSequence>(nullptr, *(PackageName + TEXT(".") + AssetName)) : nullptr;
            if (!Sequence)
            {
                UPackage* Package = CreatePackage(*PackageName);
                Sequence = NewObject<URoomComicSequence>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
                FAssetRegistryModule::AssetCreated(Sequence);
            }
            Sequence->Modify();
            Sequence->ComicId = *Folder;
            Sequence->Layers = MoveTemp(Layers);
            if (SaveAsset(Sequence)) ++Imported;
            else ++Failed;
        }
        const FString Summary = FString::Printf(
            TEXT("漫画导入完成：成功 %d 组，失败 %d 组。\n资源位置：/Game/UI/Room/Comic/Imported\n在物品实例的 ComicSequence 中选择 DA_Comic0 / DA_Comic1 等。\n详情见 Output Log（LogRoomComicImport）。"), Imported, Failed);
        UE_LOG(LogRoomComicImport, Display, TEXT("%s"), *Summary);
        if (!IsRunningCommandlet()) FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Summary));
        return Failed > 0 || Imported == 0 ? 1 : 0;
    }
}

class FRoomHoldResetEditorModule : public IModuleInterface
{
    void RegisterMenus()
    {
        FToolMenuOwnerScoped Owner(this);
        UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
        Menu->FindOrAddSection(TEXT("RoomInteraction")).AddMenuEntry(
            TEXT("ImportRoomComics"), FText::FromString(TEXT("导入房间漫画 / Import Room Comics")),
            FText::FromString(TEXT("按数字顺序导入 Content/UI/Room/Comic/Comic* 中的 PNG，并生成漫画数据资源。")),
            FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { ImportComics(); })));
        Menu->FindOrAddSection(TEXT("RoomInteraction")).AddMenuEntry(
            TEXT("BuildItemOutline"), FText::FromString(TEXT("生成物品描边材质 / Build Item Outline")),
            FText::FromString(TEXT("生成 /Game/Materials/M_ItemOutline（白色呼吸发光描边）。运行时自动应用到有新关卡的入口物品。")),
            FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]()
            {
                const bool bOk = BuildRoomItemOutlineMaterial() == 0;
                FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(bOk
                    ? TEXT("已生成 /Game/Materials/M_ItemOutline。")
                    : TEXT("生成失败，详情见 Output Log（LogRoomItemOutline）。")));
            })));
        Menu->FindOrAddSection(TEXT("RoomInteraction")).AddMenuEntry(
            TEXT("BuildComicMosaic"), FText::FromString(TEXT("生成漫画马赛克材质 / Build Comic Mosaic")),
            FText::FromString(TEXT("生成 /Game/UI/Room/Comic/M_ComicMosaic，漫画每层出现时播放马赛克入场。")),
            FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]()
            {
                const bool bOk = BuildRoomComicMosaicMaterial() == 0;
                FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(bOk
                    ? TEXT("已生成 /Game/UI/Room/Comic/M_ComicMosaic。")
                    : TEXT("生成失败，详情见 Output Log（LogRoomComicMosaic）。")));
            })));
    }
public:
    virtual void StartupModule() override
    {
        if (!IsRunningCommandlet())
            UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FRoomHoldResetEditorModule::RegisterMenus));
    }
    virtual void ShutdownModule() override
    {
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
    }
};
IMPLEMENT_MODULE(FRoomHoldResetEditorModule, RoomHoldResetEditor)

URoomComicImportCommandlet::URoomComicImportCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 URoomComicImportCommandlet::Main(const FString& Params)
{
    if (FParse::Param(*Params, TEXT("ConfigureDollEntrance")))
    {
        extern int32 ConfigureDollEntrance();
        return ConfigureDollEntrance();
    }
    if (FParse::Param(*Params, TEXT("FlipRoomLookPitch")))
    {
        extern int32 FlipRoomLookPitch();
        return FlipRoomLookPitch();
    }
    if (FParse::Param(*Params, TEXT("ConnectRoomLevels")))
    {
        extern int32 ConnectRoomLevels();
        return ConnectRoomLevels();
    }
    if (FParse::Param(*Params, TEXT("AddRepeatDialogueLines")))
    {
        extern int32 AddRepeatDialogueLines();
        return AddRepeatDialogueLines();
    }
    if (FParse::Param(*Params, TEXT("AuditRoomWiring")))
    {
        extern int32 AuditRoomWiring();
        return AuditRoomWiring();
    }
    if (FParse::Param(*Params, TEXT("BuildTestLevels")))
    {
        extern int32 BuildRoomTestLevels();
        return BuildRoomTestLevels();
    }
    if (FParse::Param(*Params, TEXT("BuildPunctuationFont"))) return BuildRoomPunctuationFont();
    if (FParse::Param(*Params, TEXT("BuildItemOutline"))) return BuildRoomItemOutlineMaterial();
    if (FParse::Param(*Params, TEXT("BuildComicMosaic"))) return BuildRoomComicMosaicMaterial();
    if (FParse::Param(*Params, TEXT("BuildScreenGlass")))
    {
        extern int32 BuildRoomScreenGlassMaterial();
        return BuildRoomScreenGlassMaterial();
    }
    FString MaterialPath;
    if (FParse::Value(*Params, TEXT("AuditMaterial="), MaterialPath))
    {
        extern int32 AuditRoomMaterial(const FString& Path);
        return AuditRoomMaterial(MaterialPath);
    }
    FString WidgetPath;
    if (FParse::Value(*Params, TEXT("AuditWidget="), WidgetPath))
    {
        extern int32 AuditRoomWidget(const FString& Path);
        return AuditRoomWidget(WidgetPath);
    }
    if (FParse::Param(*Params, TEXT("AuditLoad")))
    {
        extern int32 AuditRoomLoad();
        return AuditRoomLoad();
    }
    if (FParse::Param(*Params, TEXT("AuditUnused")))
    {
        extern int32 AuditRoomUnused();
        return AuditRoomUnused();
    }
    if (FParse::Param(*Params, TEXT("AuditCollection")))
    {
        extern int32 AuditRoomCollectionAssets();
        return AuditRoomCollectionAssets();
    }
    // Interchange's default browser-sync CVar overrides ImportTask's bAutomated setting.
    // A commandlet has no Slate application; trying to open Content Browser would assert.
    if (IConsoleVariable* SyncBrowser = IConsoleManager::Get().FindConsoleVariable(TEXT("Interchange.FeatureFlags.Import.SyncToBrowser")))
        SyncBrowser->Set(0, ECVF_SetByCommandline);
    const int32 Result = ImportComics();
    if (Result != 0 || !FParse::Param(*Params, TEXT("ValidateUI"))) return Result;
    UClass* FocusClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/Room/WBP_ItemFocus.WBP_ItemFocus_C"));
    if (!FocusClass) return 1;
    UUserWidget* Widget = NewObject<UUserWidget>(GetTransientPackage(), FocusClass);
    Widget->Initialize();
    URoomItemDialogue* Dialogue = Widget->AddExtension<URoomItemDialogue>();
    if (!Dialogue->Start({}, {}, true)) return 1;
    UE_LOG(LogRoomComicImport, Display, TEXT("Saved WBP_ItemFocus and ChoiceButtonClass passed the runtime binding check; no Blueprint assets were changed."));
    return 0;
}
