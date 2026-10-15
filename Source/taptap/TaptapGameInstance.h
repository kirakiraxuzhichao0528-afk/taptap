// 游戏实例：按选关参数换 GameMode。关卡 3 → 陀螺关（ATopGameMode），其余（0 引导关、1、2）→ 2D 关卡（AClayGameMode）。
// 选关参数先看打开场景时带的选项 ?GreyboxLevel=N（F2 切关用），没有再看命令行 -GreyboxLevel=N。
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "TaptapGameInstance.generated.h"

UCLASS()
class TAPTAP_API UTaptapGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual TSubclassOf<AGameModeBase> OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const override;

	/** 陀螺关的编号 */
	static constexpr int32 TopLevelIndex = 3;
	/** 当前要进的关卡：场景选项优先，其次命令行，都没有时返回 Default */
	static int32 ResolveLevelIndex(const FString& Options, int32 Default);
	/** 重新打开场景并进入 Level（要换 GameMode 时用，例如 2D 关卡 ↔ 陀螺关） */
	static void OpenGreyboxLevel(const UObject* WorldContext, int32 Level);
};
