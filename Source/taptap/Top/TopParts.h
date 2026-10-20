// 陀螺关：配件（G-2，决策 G6、G18；G-8 加标签和 9 个新配件，决策 G43、G44）。4 个槽位，22 个配件，每个最多 5 星，满 5 星有质变效果。
// 数值和说明见 Docs/系统设计/陀螺关-G2成长与配件.md 第 4 节、陀螺关-G8流派与场地组件.md 第 2～3 节；这里的表就是那几张表。
#pragma once

#include "CoreMinimal.h"

enum class ETopSlot : uint8
{
	Ring, // 攻击环
	Disc, // 配重盘
	Tip,  // 轴尖
	Core, // 核心
	Count
};

enum class ETopPart : uint8
{
	Saw, Blade, Magnet,         // 攻击环
	Heavy, Wide, Eccentric,     // 配重盘
	Sharp, Flat, Rubber, Ball,  // 轴尖
	Regen, Dash, Shield,        // 核心
	// ---- G-8 新配件（决策 G44） ----
	Turbine, Bulwark,           // 攻击环：涡轮环、护甲环
	Flywheel, Spring,           // 配重盘：飞轮盘、弹簧盘
	Drill, MagTip,              // 轴尖：钻头轴、磁轴
	Counter, Fury, Rebound,     // 核心：反旋核、怒核、弹芯
	Count
};

/** 配件标签（G-8，决策 G43）：装着的配件里同一个标签有 2 / 3 / 4 件，各解锁一档效果 */
enum class ETopTag : uint8
{
	Impact,  // 撞击
	Guard,   // 守势
	Stamina, // 回旋
	Speed,   // 疾驰
	Bounce,  // 弹射
	Harvest, // 收割
	Count
};

/** 玩家装了哪些配件、各几星 */
struct FTopLoadout
{
	static constexpr int32 MaxStar = 5;

	/** 每个槽位装的配件（-1 = 空） */
	int8 Part[(int32)ETopSlot::Count] = { -1, -1, -1, -1 };
	uint8 Star[(int32)ETopSlot::Count] = { 0, 0, 0, 0 };

	/** 这个配件现在几星（没装 = 0） */
	int32 StarOf(ETopPart P) const;
	bool Is5(ETopPart P) const { return StarOf(P) >= MaxStar; }
	/** 选了这个配件：已装就升一星，没装就装上（同槽有别的就替换，旧配件的星级没了） */
	void Apply(ETopPart P);
	/** 这个配件所在槽位上现在装的别的配件（没有 / 就是它自己时返回 false） */
	bool WouldReplace(ETopPart P, ETopPart& OutOld, int32& OutOldStar) const;
	bool IsSlotEmpty(ETopSlot S) const { return Part[(int32)S] < 0; }
	/** 装着的配件里带这个标签的件数（0～4） */
	int32 TagCount(ETopTag T) const;
};

namespace TopParts
{
	ETopSlot SlotOf(ETopPart P);
	const TCHAR* Name(ETopPart P);
	/** 5 星质变的名字 */
	const TCHAR* Star5Name(ETopPart P);
	const TCHAR* SlotName(ETopSlot S);
	FLinearColor Color(ETopPart P);
	/** 这个配件在 Star 星时的效果说明（1～4 星是数值，5 星是质变） */
	FString Describe(ETopPart P, int32 Star);

	// ---- 数值表（下标 = 星级，0 = 没装） ----
	float SawDamageMul(int32 S);
	float BladeInterval(int32 S);
	int32 BladeCount(int32 S);
	float MagnetRangeMul(int32 S);
	float HeavyMassMul(int32 S);
	float HeavySpeedMul(int32 S);
	float WideRadiusMul(int32 S);
	float EccentricChance(int32 S);
	float SharpDecayMul(int32 S);
	float FlatAccelMul(int32 S);
	float FlatDampingMul(int32 S);
	float RubberKnockMul(int32 S);
	float BallBounceBonus(int32 S);
	float RegenBonus(int32 S);
	float DashCooldownMul(int32 S);
	float DashCostMul(int32 S);
	float ShieldInterval(int32 S);
	// G-8 新配件
	float TurbineRegen(int32 S);
	float BulwarkCut(int32 S);
	float FlywheelCapMul(int32 S);
	float SpringBounce(int32 S);
	float DrillDamageMul(int32 S);
	float MagTipSlopeMul(int32 S);
	float CounterSteal(int32 S);
	float FuryDamageMul(int32 S);
	float ReboundCut(int32 S);

	// ---- 标签（G-8） ----
	/** 这个配件带的标签（按位：1 << ETopTag） */
	uint8 Tags(ETopPart P);
	bool HasTag(ETopPart P, ETopTag T);
	const TCHAR* TagName(ETopTag T);
	FLinearColor TagColor(ETopTag T);
	/** 标签 Count 件时的效果说明（Count = 2 / 3 / 4，只说这一档新增的） */
	const TCHAR* TagEffect(ETopTag T, int32 Count);
}
