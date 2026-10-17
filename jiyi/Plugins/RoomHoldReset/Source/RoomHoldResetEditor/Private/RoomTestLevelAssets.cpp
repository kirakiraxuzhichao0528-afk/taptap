#include "RoomLevelProgress.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

int32 BuildRoomTestLevels()
{
    const FString Root = TEXT("/Game/RoomTests/");
    const TCHAR* Ids[] = { TEXT("Tutorial"), TEXT("Ring01"), TEXT("Ring02"), TEXT("Ring03"), TEXT("Music01"), TEXT("Music02"), TEXT("Music03"), TEXT("Top01") };
    const TCHAR* Entrances[] = { TEXT("Doll"), TEXT("Ring"), TEXT("Ring"), TEXT("Ring"), TEXT("Music"), TEXT("Music"), TEXT("Music"), TEXT("Top") };
    const TCHAR* Labels[] = { TEXT("玩偶引导关"), TEXT("套圈关卡1"), TEXT("套圈关卡2"), TEXT("套圈关卡3"), TEXT("音乐关卡1"), TEXT("音乐关卡2"), TEXT("音乐关卡3"), TEXT("陀螺关卡1") };
    const TCHAR* Prerequisites[] = { TEXT(""), TEXT("Tutorial"), TEXT("Ring01"), TEXT("Ring02"), TEXT("Ring01"), TEXT("Music01"), TEXT("Music02"), TEXT("Music01") };
    auto Save = [](UObject* Asset, const FString& Extension)
    {
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        Args.SaveFlags = SAVE_NoError;
        const FString Filename = FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(), Extension);
        return UPackage::SavePackage(Asset->GetOutermost(), Asset, *Filename, Args);
    };
    const FString CatalogPath = Root + TEXT("DA_RoomLevels");
    // This generator never overwrites an already configured catalog or existing maps.
    URoomLevelCatalog* Catalog = FPackageName::DoesPackageExist(CatalogPath)
        ? LoadObject<URoomLevelCatalog>(nullptr, *(CatalogPath + TEXT(".DA_RoomLevels"))) : nullptr;
    const bool NewCatalog = !Catalog;
    if (!Catalog)
    {
        Catalog = NewObject<URoomLevelCatalog>(CreatePackage(*CatalogPath), TEXT("DA_RoomLevels"), RF_Public | RF_Standalone);
        Catalog->DefaultRoom = TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Untitled.Untitled")));
        FAssetRegistryModule::AssetCreated(Catalog);
    }
    bool CatalogChanged = NewCatalog;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Ids); ++Index)
    {
        const FString Name = FString(TEXT("LV_Test_")) + Ids[Index];
        const FString PackageName = Root + Name;
        if (!FPackageName::DoesPackageExist(PackageName))
        {
            UPackage* Package = CreatePackage(*PackageName);
            UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, *Name, Package);
            World->ClearFlags(RF_Transient);
            World->SetFlags(RF_Public | RF_Standalone);
            World->GetWorldSettings()->DefaultGameMode = ARoomTestLevelGameMode::StaticClass();
            FAssetRegistryModule::AssetCreated(World);
            const bool Saved = Save(World, FPackageName::GetMapPackageExtension());
            World->DestroyWorld(false);
            if (!Saved) return 1;
        }
        const bool IsNewRing = Index == 2 || Index == 3;
        if (NewCatalog || (IsNewRing && !Catalog->Levels.ContainsByPredicate([&](const FRoomLevelDefinition& L) { return L.LevelId == FName(Ids[Index]); })))
        {
            FRoomLevelDefinition Level;
            Level.LevelId = Ids[Index];
            Level.EntranceId = Entrances[Index];
            Level.Label = FText::FromString(Labels[Index]);
            Level.Map = TSoftObjectPtr<UWorld>(FSoftObjectPath(PackageName + TEXT(".") + Name));
            Level.bInitiallyUnlocked = Index == 0;
            if (Index != 0) Level.Prerequisites.Add(Prerequisites[Index]);
            if (!NewCatalog && IsNewRing)
            {
                const int32 Previous = Catalog->Levels.IndexOfByPredicate([&](const FRoomLevelDefinition& L) { return L.LevelId == FName(Prerequisites[Index]); });
                if (Previous == INDEX_NONE) return 2;
                Catalog->Levels.Insert(Level, Previous + 1);
            }
            else Catalog->Levels.Add(Level);
            CatalogChanged = true;
        }
    }
    if (CatalogChanged && !Save(Catalog, FPackageName::GetAssetPackageExtension())) return 1;
    for (const FRoomLevelDefinition& Level : Catalog->Levels)
        UE_LOG(LogTemp, Display, TEXT("RoomCatalog: %s entrance=%s map=%s objectives=%d"), *Level.LevelId.ToString(), *Level.EntranceId.ToString(), *Level.Map.ToString(), Level.ObjectiveCount);
    UE_LOG(LogTemp, Display, TEXT("RoomTests: eight test maps and DA_RoomLevels are ready; existing level data preserved."));
    return 0;
}
