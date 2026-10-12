// 陀螺关：玩家输入。和 2D 关卡一样每帧查询按键（决策 T8）。
// WASD / 方向键 推动，空格 冲刺，Shift 稳住，R 重来，F5 重读布局，F1 调试面板。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TopPlayerController.generated.h"

UCLASS()
class TAPTAP_API ATopPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATopPlayerController();
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
};
