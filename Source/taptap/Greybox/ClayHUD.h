// 2D 关卡灰盒：HUD（按关卡1 UI 稿）。
// 顶部栏（菜单按钮 / 按键提示 / 身体碎片）、Mission 任务面板、NoteBook 样式的提示消息与暂停菜单。
// 位置来自 Content/Art/UILayout.json（1920x1080 画面像素），图来自资源清单的 UI.* 贴图；缺图时退回灰盒样式。
// 字体、NoteBook、暂停菜单等和陀螺关共用的部分在基类 AGreyboxHUD（决策 G31）。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxHUD.h"
#include "ClayHUD.generated.h"

class AClayGameMode;
class AClayPlayerController;
class AClayPlayer;

UCLASS()
class TAPTAP_API AClayHUD : public AGreyboxHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

protected:
	/** 参考坐标走相机投影：自动处理窗口缩放和黑边；横向卷轴时加上相机的滚动距离 */
	virtual FVector2D Ref(float Px, float Py) const override;
	/** 蒙版只盖可玩区（关卡1 是掌机屏幕，边框露在外面；关卡2 全屏） */
	virtual void DrawPlayMask(const FLinearColor& Color) override;

private:
	// ---- 各部分 ----
	void DrawTopBar(AClayGameMode* GM, AClayPlayerController* PC, AClayPlayer* Player);
	void DrawMission(AClayGameMode* GM, AClayPlayer* Player);
	/** Mission 面板在屏幕上有没有压住角色或平台（决策 T22） */
	bool IsMissionCovering(AClayGameMode* GM, AClayPlayer* Player) const;
	/** 参考坐标的一块矩形在屏幕上有没有压住角色或平台（任务栏、外壳装饰共用） */
	bool IsRectCovering(const FBox2D& RefRect, AClayGameMode* GM, AClayPlayer* Player) const;
	/** 游戏机外壳上的装饰（贝壳、沙钱、海星，决策 L25）：压住角色 / 平台时变成 75% 透明 */
	void DrawFrameDecor(AClayGameMode* GM, AClayPlayer* Player);
	TArray<float> DecorAlpha;
	/** Mission 面板的不透明度：压住角色 / 平台时 0.3（70% 透明），否则 1；平滑过渡 */
	float MissionAlpha = 1.f;
	double MissionAlphaTime = -1.0;
	void DrawPauseMenu(AClayPlayerController* PC);
	void DrawComplete(AClayGameMode* GM);
	/** 引导关：文本框（顶部栏下面）、剧情漫画（有美术图画图，否则灰盒）、圆形转场 */
	void DrawDialog(AClayGameMode* GM);
	void DrawStory(AClayGameMode* GM);
	void DrawStoryArt(AClayGameMode* GM);
	/** 进关气泡：中间显示文字，时间到了缩进 Mission 面板（决策 S2） */
	void DrawIntro(AClayGameMode* GM);
	void DrawIris(AClayGameMode* GM, AClayPlayer* Player);
	/** 多行文字（按换行分行），参考坐标，以 (CenterX, Top) 为第一行的中上 */
	void RefLines(const FString& Str, float CenterX, float Top, int32 Size, const FLinearColor& Color, float LineGap = 1.1f);
	using AGreyboxHUD::DrawPauseMenu;
};
