// 游戏实例：按选关参数换 GameMode。关卡 3 → 陀螺关（ATopGameMode），其余（0 引导关、1、2）→ 2D 关卡（AClayGameMode）。
// 选关参数先看打开场景时带的选项 ?GreyboxLevel=N（F2 切关用），没有再看命令行 -GreyboxLevel=N。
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
	/** 广播 OnReturnToBedroom；返回是否有人接（没人接 = 卧室还没做好） */
	bool ReturnToBedroom(const FGreyboxLevelResult& Result);

	virtual TSubclassOf<AGameModeBase> OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const override;

	/** 陀螺关的编号 */
	static constexpr int32 TopLevelIndex = 3;
	/** 当前要进的关卡：场景选项优先，其次命令行，都没有时返回 Default */
	static int32 ResolveLevelIndex(const FString& Options, int32 Default);
	/** 重新打开场景并进入 Level（要换 GameMode 时用，例如 2D 关卡 ↔ 陀螺关） */
	static void OpenGreyboxLevel(const UObject* WorldContext, int32 Level);
};
