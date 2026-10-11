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

	static const FClayUILayout& Get();
	static void Reload();
};
