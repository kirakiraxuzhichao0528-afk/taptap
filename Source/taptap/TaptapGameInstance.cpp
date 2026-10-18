#include "TaptapGameInstance.h"
#include "Top/TopGameMode.h"
#include "Greybox/ClayGameMode.h"
#include "RoomLevelProgress.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "GameMapsSettings.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

UTaptapGameInstance* UTaptapGameInstance::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? Cast<UTaptapGameInstance>(World->GetGameInstance()) : nullptr;
}

namespace
{
	/**
	 * 3D 房间的关卡表（/Game/RoomTests/DA_RoomLevels 的 Level Id）↔ 我们的关卡号 ↔ 关卡入口地图（/Game/Levels/）。
	 * 入口地图是空场景，打开后由 OverrideGameModeClass 按地图名选 GameMode、按地图名选关（决策 F11、F12）
	 */
	struct FRoomLevelSlot { const TCHAR* LevelId; int32 Index; const TCHAR* Map; };
	const FRoomLevelSlot RoomLevels[] = {
		{ TEXT("Tutorial"), 0, TEXT("LV_Tutorial") },
		{ TEXT("Ring01"), 1, TEXT("LV_Ring01") },
		{ TEXT("Ring02"), 6, TEXT("LV_Ring02") },
		{ TEXT("Ring03"), 7, TEXT("LV_Ring03") },
		{ TEXT("Music01"), 2, TEXT("LV_Music01") },
		{ TEXT("Music02"), 4, TEXT("LV_Music02") },
		{ TEXT("Music03"), 5, TEXT("LV_Music03") },
		{ TEXT("Top01"), UTaptapGameInstance::TopLevelIndex, TEXT("LV_Top01") },
	};

	/** 地图名去掉路径和 PIE 前缀 */
	FString ShortMapName(const FString& MapName)
	{
		return UWorld::RemovePIEPrefix(FPackageName::GetShortName(MapName));
	}
}

void UTaptapGameInstance::Init()
{
	Super::Init();
	// 启动地图是 3D 房间（决策 F11）；命令行带 -GreyboxLevel=N（直接测某一关、自动测试）时照旧进空场景 Entry 生成关卡
	int32 Level = -1;
	if (FParse::Value(FCommandLine::Get(), TEXT("GreyboxLevel="), Level))
	{
		UGameMapsSettings::SetGameDefaultMap(TEXT("/Engine/Maps/Entry"));
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("RoomReturnTest")))
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UTaptapGameInstance::OnPostLoadMap);
	}
}

void UTaptapGameInstance::Shutdown()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	Super::Shutdown();
}

void UTaptapGameInstance::OnPostLoadMap(UWorld* World)
{
	if (!World || World->GetGameInstance() != this)
	{
		return;
	}
	const FString Map = ShortMapName(World->GetMapName());
	if (LevelIndexForMap(Map) >= 0 || Map.Equals(TEXT("Entry"), ESearchCase::IgnoreCase))
	{
		return;
	}
	// 回到了 3D 房间
	if (URoomLevelProgress* Room = GetSubsystem<URoomLevelProgress>())
	{
		for (const FRoomLevelSlot& Slot : RoomLevels)
		{
			UE_LOG(LogTemp, Display, TEXT("[Flow] 房间进度：%s 完成度 %d%% 解锁=%d"), Slot.LevelId, Room->GetCompletion(Slot.LevelId), Room->IsLevelUnlocked(Slot.LevelId) ? 1 : 0);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[Flow] 回到房间地图 %s"), *Map);
	FTimerHandle Shot, Quit;
	World->GetTimerManager().SetTimer(Shot, [] { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GreyboxTest/shot_room_return.png"), false, false); }, 6.f, false);
	World->GetTimerManager().SetTimer(Quit, [] { FPlatformMisc::RequestExit(false); }, 7.5f, false);
}

int32 UTaptapGameInstance::LevelIndexForMap(const FString& MapName)
{
	const FString Short = ShortMapName(MapName);
	for (const FRoomLevelSlot& Slot : RoomLevels)
	{
		if (Short.Equals(Slot.Map, ESearchCase::IgnoreCase))
		{
			return Slot.Index;
		}
	}
	return -1;
}

void UTaptapGameInstance::ReportGoals(const FGreyboxLevelResult& Result)
{
	URoomLevelProgress* Room = GetSubsystem<URoomLevelProgress>();
	const FName Id = Room ? Room->GetCurrentLevelId() : NAME_None;
	if (Id.IsNone())
	{
		return;
	}
	for (int32 i = 0; i < Result.GoalsTotal; ++i)
	{
		if (Result.GoalMask & (1 << i))
		{
			const bool bSaved = Room->ReportObjective(Id, i);
			UE_LOG(LogTemp, Display, TEXT("[Flow] 报给房间：%s 目标 %d %s"), *Id.ToString(), i, bSaved ? TEXT("已保存") : TEXT("没保存（已经报过 / 超出目标数）"));
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[Flow] 房间进度：%s 完成度 %d%%"), *Id.ToString(), Room->GetCompletion(Id));
}

bool UTaptapGameInstance::ReturnToBedroom(const FGreyboxLevelResult& Result)
{
	UE_LOG(LogTemp, Display, TEXT("[Flow] 返回卧室：关卡 %d，完成目标 %d / %d（%.0f%%）"), Result.LevelIndex, Result.GoalsDone, Result.GoalsTotal, Result.Percent());
	// 从 3D 房间进来的：报完成的目标，回房间（成功失败都一样，决策 F13）
	URoomLevelProgress* RoomCheck = GetSubsystem<URoomLevelProgress>();
	UE_LOG(LogTemp, Display, TEXT("[Flow] 房间进度系统=%d 关卡表=%d 当前地图=%s 对应关卡=%s"), RoomCheck ? 1 : 0, RoomCheck && RoomCheck->GetCatalog() ? RoomCheck->GetCatalog()->Levels.Num() : -1,
		*UGameplayStatics::GetCurrentLevelName(GetWorld(), true), RoomCheck ? *RoomCheck->GetCurrentLevelId().ToString() : TEXT("-"));
	if (URoomLevelProgress* Room = RoomCheck)
	{
		if (!Room->GetCurrentLevelId().IsNone())
		{
			ReportGoals(Result);
			if (Room->FinishLevelAndReturn())
			{
				UE_LOG(LogTemp, Display, TEXT("[Flow] 回到 3D 房间"));
				return true;
			}
			UE_LOG(LogTemp, Warning, TEXT("[Flow] 回房间失败（房间地图不存在？）"));
		}
	}
	const bool bHandled = OnReturnToBedroom.IsBound();
	OnReturnToBedroom.Broadcast(Result);
	return bHandled;
}

int32 UTaptapGameInstance::ResolveLevelIndex(const FString& Options, int32 Default, const FString& MapName)
{
	if (UGameplayStatics::HasOption(Options, TEXT("GreyboxLevel")))
	{
		return UGameplayStatics::GetIntOption(Options, TEXT("GreyboxLevel"), Default);
	}
	const int32 FromMap = LevelIndexForMap(MapName);
	if (FromMap >= 0)
	{
		return FromMap;
	}
	int32 LevelIndex = Default;
	FParse::Value(FCommandLine::Get(), TEXT("GreyboxLevel="), LevelIndex);
	return LevelIndex;
}

void UTaptapGameInstance::OpenGreyboxLevel(const UObject* WorldContext, int32 Level)
{
	// 所有关卡都在同一张空场景里由代码生成；带上选项重新打开它，GameMode 会按关卡号重新选
	UGameplayStatics::OpenLevel(WorldContext, FName(TEXT("/Engine/Maps/Entry")), true, FString::Printf(TEXT("GreyboxLevel=%d"), Level));
}

TSubclassOf<AGameModeBase> UTaptapGameInstance::OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const
{
	// 只管我们的关卡：关卡入口地图、灰盒用的空场景 Entry（命令行 / F2 切关）；3D 房间的地图用它自己的 GameMode
	const FString Short = ShortMapName(MapName);
	if (LevelIndexForMap(Short) >= 0 || Short.Equals(TEXT("Entry"), ESearchCase::IgnoreCase))
	{
		if (ResolveLevelIndex(Options, 1, Short) == TopLevelIndex)
		{
			return ATopGameMode::StaticClass();
		}
		return AClayGameMode::StaticClass();
	}
	return Super::OverrideGameModeClass(GameModeClass, MapName, Options, Portal);
}
