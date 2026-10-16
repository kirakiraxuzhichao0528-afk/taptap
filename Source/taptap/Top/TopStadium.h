// 陀螺关 G-7：陀螺盘（圆形的盆，中间最低，外面一圈护栏，决策 G35）。
// 只管形状：高度、坡度、护栏、在盆里取点。坡度怎么作用在陀螺上（陀螺效应）在 ATopGameMode::StepTop。
// 设计见 Docs/系统设计/陀螺关-G7陀螺盘战场.md。
#pragma once

#include "CoreMinimal.h"

namespace TopStadium
{
	/** 盆的中心 = 场地外框的正中 */
	FVector2D Center();
	/** 护栏半径 */
	float Radius();
	/** 高度 0（中心）～ 1（护栏边），画等高线和明暗用 */
	float Height01(float Dist);
	/** 坡度 0～1（画面用：护栏边最陡） */
	float Slope01(float Dist);
	/** 这里往中心的坡度加速度大小 */
	float SlopeAccel(float Dist);
	/** 从中心指向 P 的单位向量（在中心时为 0） */
	FVector2D Outward(const FVector2D& P);
	/** 逆时针方向的切线（俯视）：右旋陀螺绕盆走的方向 */
	FVector2D TangentCCW(const FVector2D& P);
	/** P 在盆里的角度（度，0 = 右，逆时针为正，0～360） */
	float AngleOf(const FVector2D& P);
	FVector2D PointAt(float AngleDeg, float Dist);
	/** 把 P 限制在护栏里（离护栏至少 Margin）；被挪动了返回 true */
	bool ClampInside(FVector2D& P, float Margin);
	/** 在半径 MinR～MaxR 的圆环里随机取一点 */
	FVector2D RandomPoint(float MinR, float MaxR);
}
