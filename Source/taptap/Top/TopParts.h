// 陀螺关：配件（G-2，决策 G6、G18）。4 个槽位，13 个配件，每个最多 5 星，满 5 星有质变效果。
// 数值和说明见 Docs/系统设计/陀螺关-G2成长与配件.md 第 4 节；这里的表就是那张表。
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
}
