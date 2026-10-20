// 暂停目录（系统设置 / 重启游戏 / 关机）、警告确认框、系统设置窗口的状态与输入（决策 U12、U13、G31）。
// 2D 关卡和陀螺关共用：各自的控制器持有一个 FGreyboxPauseMenu，每帧调 Tick；重来 / 返回卧室 / 刷新画面设置通过回调交给各自的 GameMode。
// 画面由 AGreyboxHUD::DrawPauseMenu 画，HUD 每帧把可点区域交回来（SetUIRects）。
#pragma once

#include "CoreMinimal.h"

class APlayerController;

class TAPTAP_API FGreyboxPauseMenu
{
public:
	enum class EPage : uint8 { Closed, Menu, Settings, ConfirmRestart, ConfirmQuit };
	/** 设置窗口的 9 行：总音量、背景音乐、音效、互动物品音量、亮度、画质、全屏、恢复默认、返回游戏 */
	static constexpr int32 NumSettingsRows = 9;
	static constexpr int32 NumSliders = 5;

	struct FHooks
	{
		/** 打开 / 关闭菜单（调用方负责暂停世界、收起自己的操作状态，再调 SetPage） */
		TFunction<void(bool)> SetOpen;
		/** 警告框确认「重启游戏」 */
		TFunction<void()> Restart;
		/** 警告框确认「关机」（返回卧室） */
		TFunction<void()> Quit;
		/** 亮度 / 画质 / 全屏改了 */
		TFunction<void()> DisplayChanged;
	};

	bool IsOpen() const { return Page != EPage::Closed; }
	EPage GetPage() const { return Page; }
	/** 当前页面里选中的项：目录 0～2；确认框 0 确认 / 1 取消；设置 0～8 */
	int32 GetIndex() const { return Index; }
	void SetPage(EPage NewPage, int32 NewIndex);

	/** HUD 每帧把可点的区域（屏幕坐标）交回来：item_<n>、slider_<n>、sliderfill_<n>、qualityL / qualityR、radioYes / radioNo，以及各关自己的按钮 */
	void SetUIRects(TMap<FName, FBox2D>&& Rects) { UIRects = MoveTemp(Rects); }
	/** HUD 每帧把顶部栏「菜单」按钮的屏幕矩形交回来 */
	void SetMenuButtonRect(const FBox2D& Rect) { MenuButtonRect = Rect; }
	/** 鼠标是否在某个可点区域里 */
	bool MouseIn(const APlayerController& PC, const FName& Name, FVector2D* OutMouse = nullptr) const;
	/** 这一帧点了顶部栏的「菜单」按钮 */
	bool ClickedMenuButton(const APlayerController& PC) const;

	/** 菜单打开时每帧调用：键盘 / 鼠标导航、调设置、确认 */
	void Tick(APlayerController& PC, const FHooks& Hooks);

private:
	int32 ItemCount() const;
	void Activate(int32 Item, const FHooks& Hooks);
	void AdjustSetting(int32 Row, int32 Dir, const FHooks& Hooks);

	EPage Page = EPage::Closed;
	int32 Index = 0;
	int32 DragSlider = INDEX_NONE;
	TMap<FName, FBox2D> UIRects;
	FBox2D MenuButtonRect = FBox2D(ForceInit);
};
