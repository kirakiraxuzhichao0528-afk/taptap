// 游戏实例：按选关参数换 GameMode。关卡 3 → 陀螺关（ATopGameMode），其余 → 2D 关卡（AClayGameMode）。
// 选关：打开场景时带的选项 ?GreyboxLevel=N（F2 切关用）> 关卡入口地图（/Game/Levels/LV_*，3D 房间进关时打开的，决策 F11）> 命令行 -GreyboxLevel=N。
// 3D 房间（RoomHoldReset 插件）：一关结束时把完成的目标报给房间的进度存档，再回到房间（决策 F11～F14）。
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "TaptapGameInstance.generated.h"

/**
 * 一关结束、返回卧室时交给 3D 卧室的结果（设计文档 10-15 版「关卡状态」）：
 * 每关的完成目标统一为两个，完成度 = 完成数 / 总数（0 / 50 / 100%），用于收集页贴纸和后续关卡的解锁。
 */
struct FGreyboxLevelResult
{
	/** 关卡编号（0 引导关、1 套圈机、2 音乐关、3 陀螺关） */
	int32 LevelIndex = 0;
	/** 完成了几个目标 / 共几个目标 */
	int32 GoalsDone = 0;
	int32 GoalsTotal = 2;
	/** 哪几个目标完成了（第 i 位 = Mission 面板上第 i 个目标），报给 3D 房间时按位报 */
	int32 GoalMask = 0;

	float Percent() const { return GoalsTotal > 0 ? 100.f * GoalsDone / GoalsTotal : 0.f; }
	bool IsComplete() const { return GoalsTotal > 0 && GoalsDone >= GoalsTotal; }
};

UCLASS()
class TAPTAP_API UTaptapGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	static UTaptapGameInstance* Get(const UObject* WorldContext);

	/**
	 * 返回卧室（2D 关卡和陀螺关都从这里出去）：3D 卧室接这个事件，记录完成度、播放清灰、解锁下一关。
	 * 卧室还没接上（决策 F2）时没有人监听，调用方先重新开始本关。
	 */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnReturnToBedroom, const FGreyboxLevelResult& /*Result*/);
	FOnReturnToBedroom OnReturnToBedroom;
	/**
	 * 返回卧室：从 3D 房间进来的（当前地图是房间关卡表里的关卡）→ 把完成的目标报给房间、回到房间；
	 * 否则广播 OnReturnToBedroom。返回是否有人接（没人接 = 直接运行的关卡，调用方先重新开始本关）
	 */
	bool ReturnToBedroom(const FGreyboxLevelResult& Result);
	/** 只把完成的目标报给 3D 房间的进度存档（通关时先报一次，不回房间）；不是从房间进来的什么也不做 */
	void ReportGoals(const FGreyboxLevelResult& Result);

	virtual void Init() override;
	virtual void Shutdown() override;
	virtual TSubclassOf<AGameModeBase> OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const override;

	/** 陀螺关的编号 */
	static constexpr int32 TopLevelIndex = 3;
	/** 当前要进的关卡：场景选项优先，其次关卡入口地图（MapName），再其次命令行，都没有时返回 Default */
	static int32 ResolveLevelIndex(const FString& Options, int32 Default, const FString& MapName = FString());
	/** 关卡入口地图（LV_Tutorial、LV_Ring01……，不带路径、PIE 前缀已去掉）对应的关卡号；不是关卡入口地图返回 -1 */
	static int32 LevelIndexForMap(const FString& MapName);
	/** 重新打开场景并进入 Level（要换 GameMode 时用，例如 2D 关卡 ↔ 陀螺关） */
	static void OpenGreyboxLevel(const UObject* WorldContext, int32 Level);

private:
	/** -RoomReturnTest：回到 3D 房间后把每关的进度写进日志、截图、退出 */
	void OnPostLoadMap(UWorld* World);
};
