// 2D 关卡灰盒：HUD（按关卡1 UI 稿）。
// 顶部栏（菜单按钮 / 按键提示 / 身体碎片）、Mission 任务面板、NoteBook 样式的提示消息与暂停菜单。
// 位置来自 Content/Art/UILayout.json（1920x1080 画面像素），图来自资源清单的 UI.* 贴图；缺图时退回灰盒样式。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ClayHUD.generated.h"

class AClayGameMode;
class AClayPlayerController;
class AClayPlayer;

UCLASS()
class TAPTAP_API AClayHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

private:
	// ---- 基础绘制（屏幕坐标） ----
	FSlateFontInfo Font(int32 Size) const;
	FVector2D TextSize(const FString& Text, int32 Size) const;
	void Text(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX = 0.f, bool bBackground = false);
	void Box(float X, float Y, float W, float H, const FLinearColor& Color);
	void Frame(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness = 2.f);
	FVector2D WorldToScreen(const FVector& World) const;

	// ---- 画面参考坐标（1920x1080 像素） ----
	FVector2D Ref(float Px, float Py) const;
	FBox2D RefBox(const FBox2D& R) const;
	/** 文字尺寸（参考像素） */
	FVector2D RefTextSize(const FString& Str, int32 Size) const;
	/** 在参考矩形里画一张资源清单里的图；没有这张图时返回 false */
	bool DrawArt(const FString& Key, const FBox2D& RefRect, const FLinearColor& Tint = FLinearColor::White);
	/** NoteBook 窗口（九宫格拉伸）；Title 为空时显示「NoteBook」标题图 */
	void DrawNoteBook(const FBox2D& RefRect, const FString& Title = FString());

	// ---- 各部分 ----
	void DrawTopBar(AClayGameMode* GM, AClayPlayerController* PC, AClayPlayer* Player);
	void DrawMission(AClayGameMode* GM, AClayPlayer* Player);
	void DrawNotice(const FString& Str, float CenterX, float Top, const FLinearColor& Color);
	void DrawPauseMenu(AClayPlayerController* PC);
	void DrawComplete(AClayGameMode* GM);
	/** 引导关：文本框（顶部栏下面）、剧情漫画（灰盒）、圆形转场 */
	void DrawDialog(AClayGameMode* GM);
	void DrawStory(AClayGameMode* GM);
	void DrawIris(AClayGameMode* GM, AClayPlayer* Player);
	/** 多行文字（按换行分行），参考坐标，以 (CenterX, Top) 为第一行的中上 */
	void RefLines(const FString& Str, float CenterX, float Top, int32 Size, const FLinearColor& Color, float LineGap = 1.1f);
	/** 半透明蒙版盖住可玩区 */
	void DrawPlayMask(const FLinearColor& Color);
	/** 选中 / 鼠标悬停的高亮 */
	void Highlight(const FBox2D& RefRect, bool bStrong);
	/** 登记一个可点区域（参考坐标），本帧结束时交给控制器 */
	void AddHit(const FName& Name, const FBox2D& RefRect);

	/** 本帧可点的区域（屏幕坐标），见 AClayPlayerController::SetUIRects */
	TMap<FName, FBox2D> HitRects;

	/** 运行时字体：IPix 像素字体（导入的 FontFace）+ DroidSansFallback 兜底 */
	UPROPERTY(Transient)
	TObjectPtr<class UFont> HudFont;

	float UIScale = 1.f;
};
