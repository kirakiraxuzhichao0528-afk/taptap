// 2D 关卡：HUD 布局数据。读取 Content/Art/UILayout.json（由 Tools/prepare_ui.py 从 UI 稿导出数据生成）。
// 所有矩形都是 1920x1080 画面像素坐标（左上为原点）。
#pragma once

#include "CoreMinimal.h"

struct FClayUILayout
{
	/** 轮盘的一格：相对弧圆心的矩形（x, y, w, h，y 向下） */
	struct FWheelCell
	{
		FVector4f Normal = FVector4f(0.f);
		FVector4f Selected = FVector4f(0.f);
	};

	bool bValid = false;

	FBox2D TopBar = FBox2D(ForceInit);
	FBox2D MenuButton = FBox2D(ForceInit);
	FBox2D KeyHints = FBox2D(ForceInit);
	FBox2D BodyLabel = FBox2D(ForceInit);
	FBox2D BodyIcon = FBox2D(ForceInit);
	FBox2D CountBox = FBox2D(ForceInit);
	TArray<FBox2D> CellSlots;

	FBox2D MissionPanel = FBox2D(ForceInit);
	FBox2D MissionIcons = FBox2D(ForceInit);
	FBox2D MissionTitle = FBox2D(ForceInit);
	/** title / item1Line1 / item1Line2 / item2Line1 / item2Line2 / footer */
	TMap<FString, FBox2D> MissionText;
	TArray<FBox2D> MissionChecks;

	/** 顺序：长条 / 方块 / 三角 / ×（与分裂轮盘的格子顺序一致） */
	TArray<FWheelCell> Wheel;

	/** NoteBook 窗口九宫格边距（贴图像素）：左、上、右、下 */
	FVector4f NoteBookSlice = FVector4f(16.f, 40.f, 50.f, 40.f);
	FVector2D NoteBookTitleOffset = FVector2D(24.0, 20.0);

	/** 门前「E Enter」按键提示（关卡2 稿） */
	FBox2D EnterKey = FBox2D(ForceInit);

	// ---- 暂停目录 / 警告确认框（暂停.psd，决策 U12） ----
	FBox2D PauseMenu = FBox2D(ForceInit);
	TArray<FBox2D> PauseRows;           // 系统设置 / 重启游戏 / 关机
	FLinearColor PauseMask = FLinearColor(0.f, 0.f, 0.f, 0.68f);
	FBox2D Confirm = FBox2D(ForceInit);
	FBox2D ConfirmOk = FBox2D(ForceInit);
	FBox2D ConfirmCancel = FBox2D(ForceInit);
	FBox2D ConfirmQuestion = FBox2D(ForceInit);

	// ---- 系统设置（决策 U13） ----
	FBox2D Settings = FBox2D(ForceInit);
	/** 9 行，顺序：总音量、背景音乐、音效、互动物品音量、亮度、画质、全屏、恢复默认、返回游戏 */
	TArray<FBox2D> SettingsRows;
	/** 5 根滑条：总音量、背景音乐、音效、互动物品音量、亮度 */
	TArray<FBox2D> Sliders;
	FVector4f TrackFill = FVector4f(0.f);   // 滑条图里深色填充区（图内像素）
	FLinearColor TrackEmpty = FLinearColor(0.93f, 0.91f, 0.86f, 1.f);
	FVector2D KnobSize = FVector2D(25.0, 25.0);
	FBox2D QualityText = FBox2D(ForceInit);
	FBox2D QualityLeft = FBox2D(ForceInit);
	FBox2D QualityRight = FBox2D(ForceInit);
	FBox2D RadioYes = FBox2D(ForceInit);
	FBox2D RadioNo = FBox2D(ForceInit);

	// ---- 完成界面（完成.psd，决策 U16） ----
	FBox2D Complete = FBox2D(ForceInit);
	FBox2D CompleteButton = FBox2D(ForceInit);
	FLinearColor CompleteMask = FLinearColor(0.f, 0.f, 0.f, 0.68f);
	FString CompleteArt;

	static const FClayUILayout& Get();
	/** 布局 JSON 的 "completeArt" 覆盖完成界面的图；空字符串 = 用灰盒通关窗口（引导关没有完成稿） */
	static void OverrideCompleteArt(const FString& Art);
	/** RelPath 相对 Content 目录：关卡1 = Art/UILayout.json（掌机边框里），关卡2 = Art/UILayout_L2.json（全屏） */
	static void Reload(const FString& RelPath = TEXT("Art/UILayout.json"));
};
