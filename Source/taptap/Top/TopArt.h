// 陀螺关：程序绘制的灰盒素材（俯视，陀螺顶部朝上）。画法与 GreyboxArt 相同，用它的 SDF 光栅器和贴图缓存。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxArt.h"

namespace TopArt
{
	/** 陀螺本体（俯视）：外圈攻击环带 3 个齿、配重盘、3 条辐条、中心盖。原点在圆心 */
	FGreyArt Body(const UObject* Ctx, float Radius, const FLinearColor& Color);
	/** 陀螺下方的软影子 */
	FGreyArt Shadow(const UObject* Ctx, float Radius);
	/** 体型对比描边（白色，用 SetTint 上色） */
	FGreyArt Outline(const UObject* Ctx, float Radius);
	/** 地面贴片（512x512，铺满场地） */
	FGreyArt FloorTile(const UObject* Ctx);
	/** 立柱（俯视圆柱顶） */
	FGreyArt Pillar(const UObject* Ctx, float Radius);
	/** 撞击火花 */
	FGreyArt Spark(const UObject* Ctx);
	/** 纯白方块（用 SetTint 上色，画围墙） */
	FGreyArt Solid(const UObject* Ctx);
}
