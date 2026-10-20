// 2D 关卡和陀螺关共用的 HUD 基类（决策 G31）：像素字体、参考坐标（1920x1080 画面像素）、资源清单贴图、
// NoteBook 窗口、提示框、可点区域，以及暂停目录 / 警告确认框 / 系统设置窗口的绘制。
// 子类覆盖 Ref（参考坐标 → 屏幕）和 DrawPlayMask（蒙版盖哪里）；位置来自 FClayUILayout（各关自己的 UI 布局 JSON）。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Fonts/SlateFontInfo.h"
#include "GreyboxHUD.generated.h"

class FGreyboxPauseMenu;
class UFont;

UCLASS(Abstract)
class TAPTAP_API AGreyboxHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;

protected:
	/** 每帧开头调用：算好缩放、清空可点区域（默认：16:9 等比缩放居中） */
	virtual void BeginFrame();

	// ---- 基础绘制（屏幕坐标） ----
	FSlateFontInfo Font(int32 Size) const;
	FVector2D TextSize(const FString& Text, int32 Size) const;
	void Text(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX = 0.f, bool bBackground = false);
	void Box(float X, float Y, float W, float H, const FLinearColor& Color);
	void Frame(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness = 2.f);
	FVector2D WorldToScreen(const FVector& World) const;

	// ---- 画面参考坐标（1920x1080 像素） ----
	virtual FVector2D Ref(float Px, float Py) const;
	FBox2D RefBox(const FBox2D& R) const;
	/** 文字尺寸（参考像素） */
	FVector2D RefTextSize(const FString& Str, int32 Size) const;
	/** 在参考矩形里画一张资源清单里的图；没有这张图时返回 false */
	bool DrawArt(const FString& Key, const FBox2D& RefRect, const FLinearColor& Tint = FLinearColor::White);
	/** NoteBook 窗口（九宫格拉伸）；Title 为空时显示「NoteBook」标题图 */
	void DrawNoteBook(const FBox2D& RefRect, const FString& Title = FString());
	/** NoteBook 样式的一行提示，(CenterX, Top) 为窗口中上（参考坐标）；bMissionNotice 时改用任务栏样式（陀螺关，决策 T30） */
	void DrawNotice(const FString& Str, float CenterX, float Top, const FLinearColor& Color);
	/**
	 * 任务栏（Mission 面板）样式的底：紫色顶条 + 带横线和圆孔的黄纸 + 右下角折角，任意大小（决策 T29、T30）。
	 * 用 UI.MissionPanel 拼：上 / 中间按 39 像素一行重复 / 下，每块再分左（圆孔那一列）/ 中间拉伸 / 右；没有图时画纸色方块
	 */
	void DrawMissionBox(const FBox2D& RefRect, float Opacity = 1.f);
	bool bMissionNotice = false;
	/** 半透明蒙版（默认盖住整个画面；关卡1 只盖掌机屏幕） */
	virtual void DrawPlayMask(const FLinearColor& Color);
	/** 选中 / 鼠标悬停的高亮 */
	void Highlight(const FBox2D& RefRect, bool bStrong);
	/** 登记一个可点区域（参考坐标），本帧结束时交给控制器 */
	void AddHit(const FName& Name, const FBox2D& RefRect);

	/** 暂停目录 / 警告确认框 / 系统设置（决策 U12、U13） */
	void DrawPauseMenu(const FGreyboxPauseMenu& Menu);

	/** 本帧可点的区域（屏幕坐标），交给 FGreyboxPauseMenu::SetUIRects */
	TMap<FName, FBox2D> HitRects;

	/** 运行时字体：IPix 像素字体（导入的 FontFace）+ DroidSansFallback 兜底 */
	UPROPERTY(Transient)
	TObjectPtr<UFont> HudFont;

	/** 参考像素 → 屏幕像素的缩放；默认 Ref 的左上偏移 */
	float UIScale = 1.f;
	FVector2D RefOffset = FVector2D::ZeroVector;
};
