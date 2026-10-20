// 陀螺关：HUD。套关卡2 全屏稿的样式（决策 G32）：顶部栏（菜单按钮、按键提示、等级、转速）、Mission 面板、配件 NoteBook；
// 三选一卡片、Boss 指示、咬合界面（G-5）、结算界面（完成稿，G34）、开场水泡与操作教学（G33）；
// 暂停菜单和 2D 关卡共用（基类 AGreyboxHUD，决策 G31）。所有位置都是 1920x1080 参考坐标。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxHUD.h"
#include "TopHUD.generated.h"

class UTexture2D;
class ATop;
class ATopGameMode;
class ATopPlayerController;

UCLASS()
class TAPTAP_API ATopHUD : public AGreyboxHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawTopBar(const ATopGameMode& GM, const ATop& P, ATopPlayerController* PC);
	void DrawMission(const ATopGameMode& GM, const ATop& P);
	void DrawPartsNote(const ATopGameMode& GM, const ATop& P);
	void DrawCards(ATopGameMode& GM);
	void DrawDebug(const ATopGameMode& GM, const ATop& P);
	/** Boss 在场时：Boss 转速条 + 画面外的方向箭头 */
	void DrawBossField(const ATopGameMode& GM, const ATop& Boss);
	/** 咬合：两条转速条对拼、配件发动、连打提示 */
	void DrawDuel(const ATopGameMode& GM);
	/** 结算：完成稿的 Win-win.exe 窗口；bWin = 通关，否则失败 */
	void DrawEndWindow(const ATopGameMode& GM, bool bWin);
	void DrawIntro(const ATopGameMode& GM);
	void DrawTutorial(const ATopGameMode& GM);
	/** UI 稿配色的纸张窗口（米白底、深棕边框、标题条） */
	void DrawPaperWindow(const FBox2D& Rect, const FString& Title);
	/** 任务栏（Mission 面板）样式的窗口：紫色标题条写白字（开场目标、操作教学，决策 T30） */
	void DrawMissionWindow(const FBox2D& Rect, const FString& Title);

	// ---- 参考坐标（1920x1080）下的绘制 ----
	void RText(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX = 0.f);
	void RBox(float X, float Y, float W, float H, const FLinearColor& Color);
	void RFrame(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness);
	void RIcon(UTexture2D* Texture, float X, float Y, float Size, const FLinearColor& Tint = FLinearColor::White);
	/** 按宽度折行（中文按字折，数字 / 英文 / 百分号连在一起的不拆） */
	TArray<FString> Wrap(const FString& Str, int32 Size, float MaxWidth) const;
};
