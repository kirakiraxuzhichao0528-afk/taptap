// 陀螺关：玩家输入。和 2D 关卡一样每帧查询按键（决策 T8）。
// WASD / 方向键 推动，空格 冲刺，Shift 稳住，Esc 暂停菜单（和 2D 关卡共用，决策 G31），H 重看教学，
// R 重来，F5 重读布局，F2 下一关（回到引导关），F1 调试面板。
// 教学 / 三选一 / 结算界面 / 咬合各有自己的按键（见 PlayerTick）。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Greybox/GreyboxPauseMenu.h"
#include "TopPlayerController.generated.h"

UCLASS()
class TAPTAP_API ATopPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ATopPlayerController();
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;

	// ---- 给 HUD ----
	const FGreyboxPauseMenu& GetPauseMenu() const { return PauseMenu; }
	/** HUD 每帧把可点区域（暂停菜单的各项、结算 / 教学按钮）和菜单按钮的位置交回来 */
	void SetUIRects(TMap<FName, FBox2D>&& Rects) { PauseMenu.SetUIRects(MoveTemp(Rects)); }
	void SetMenuButtonRect(const FBox2D& Rect) { PauseMenu.SetMenuButtonRect(Rect); }
	bool IsMenuOpen() const { return PauseMenu.IsOpen(); }

	// ---- 自动测试用 ----
	/** Page：0 / 1 = 目录，2 = 设置，3 = 重启确认，4 = 关机确认 */
	void DebugSetMenu(bool bOpen, int32 Page = 0);

private:
	void SetMenuOpen(bool bOpen);
	FGreyboxPauseMenu::FHooks MenuHooks();
	/** 这一帧点了 HUD 登记的某个按钮 */
	bool Clicked(const FName& Name) const;

	FGreyboxPauseMenu PauseMenu;
};
