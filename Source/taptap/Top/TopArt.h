// 陀螺关：程序绘制的灰盒素材（俯视，陀螺顶部朝上）。画法与 GreyboxArt 相同，用它的 SDF 光栅器和贴图缓存。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxArt.h"
#include "Top/TopParts.h"

namespace TopArt
{
	/** 陀螺本体（俯视）：外圈攻击环带 3 个齿、配重盘、3 条辐条、中心盖。原点在圆心 */
	FGreyArt Body(const UObject* Ctx, float Radius, const FLinearColor& Color, const FLinearColor& RingColor = FLinearColor::Transparent);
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
	/** 经验碎片（小菱形） */
	FGreyArt Shard(const UObject* Ctx);
	/** 飞刃（三角刀片，尖朝 +X） */
	FGreyArt Blade(const UObject* Ctx);
	/** 敌人弹幕：红色亮球（深色描边，浅色地面上看得清） */
	FGreyArt EnemyBullet(const UObject* Ctx);
	/** 疾风尾迹的一团气流 */
	FGreyArt WindPuff(const UObject* Ctx);
	// ---- G-4 场地区块 ----
	/** 黑胶唱片（俯视，带纹路），旋转唱盘用 */
	FGreyArt Vinyl(const UObject* Ctx, float Radius);
	/** 碗形凹地：同心圆，中心最暗 */
	FGreyArt Bowl(const UObject* Ctx, float Radius);
	/** 跷跷板木板（长 × 宽，木纹） */
	FGreyArt Plank(const UObject* Ctx, float Length, float Width);
	/** 白色软边圆（用 SetTint 上色，泡泡区底色） */
	FGreyArt SoftDisc(const UObject* Ctx);
	/** 配件图标（96x96）：按槽位画形状，按配件上色 */
	FGreyArt PartIcon(const UObject* Ctx, ETopPart Part);
}
