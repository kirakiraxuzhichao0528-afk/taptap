#include "Top/TopParts.h"

namespace
{
	float At(const float (&Table)[6], int32 S) { return Table[FMath::Clamp(S, 0, 5)]; }

	// 下标 = 星级（0 = 没装）；5 星的数值和 4 星相同，另外多一个质变效果
	const float SawDmg[6]     = { 1.f, 1.2f, 1.4f, 1.6f, 1.8f, 1.8f };
	const float BladeInt[6]   = { 0.f, 2.5f, 2.2f, 1.9f, 1.6f, 1.6f };
	const float BladeNum[6]   = { 0.f, 6.f, 6.f, 8.f, 8.f, 8.f };
	const float MagnetMul[6]  = { 1.f, 1.6f, 2.2f, 2.8f, 3.4f, 3.4f };
	const float HeavyMass[6]  = { 1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.f };
	const float HeavySpd[6]   = { 1.f, 0.95f, 0.92f, 0.9f, 0.88f, 0.88f };
	const float WideMul[6]    = { 1.f, 1.06f, 1.12f, 1.18f, 1.24f, 1.24f };
	const float EccChance[6]  = { 0.f, 0.15f, 0.2f, 0.25f, 0.3f, 0.3f };
	const float SharpDecay[6] = { 1.f, 0.8f, 0.65f, 0.5f, 0.35f, 0.f };
	const float FlatAccel[6]  = { 1.f, 1.12f, 1.24f, 1.36f, 1.48f, 1.48f };
	const float FlatDamp[6]   = { 1.f, 0.9f, 0.85f, 0.8f, 0.75f, 0.75f };
	const float RubberKnock[6]= { 1.f, 0.9f, 0.8f, 0.7f, 0.6f, 0.3f };
	const float BallBonus[6]  = { 0.f, 0.2f, 0.4f, 0.6f, 0.8f, 0.8f };
	const float RegenAdd[6]   = { 0.f, 4.f, 8.f, 12.f, 16.f, 16.f };
	const float DashCd[6]     = { 1.f, 0.85f, 0.7f, 0.55f, 0.4f, 0.4f };
	const float DashCost[6]   = { 1.f, 0.9f, 0.8f, 0.7f, 0.6f, 0.6f };
	const float ShieldInt[6]  = { 0.f, 12.f, 10.f, 8.f, 6.f, 6.f };
	// G-8 新配件
	const float TurbineAdd[6] = { 0.f, 3.f, 6.f, 9.f, 12.f, 12.f };
	const float BulwarkPct[6] = { 0.f, 0.08f, 0.16f, 0.24f, 0.32f, 0.32f };
	const float FlyCap[6]     = { 1.f, 1.05f, 1.1f, 1.15f, 1.2f, 1.2f };
	const float SpringAdd[6]  = { 0.f, 0.15f, 0.3f, 0.45f, 0.6f, 0.6f };
	const float DrillDmg[6]   = { 1.f, 1.2f, 1.4f, 1.6f, 1.8f, 1.8f };
	const float MagSlope[6]   = { 1.f, 0.85f, 0.7f, 0.55f, 0.4f, 0.4f };
	const float CounterPct[6] = { 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.8f };
	const float FuryDmg[6]    = { 1.f, 1.2f, 1.3f, 1.4f, 1.5f, 1.5f };
	const float ReboundSec[6] = { 0.f, 0.3f, 0.45f, 0.6f, 0.75f, 0.75f };

	int32 Pct(float V) { return FMath::RoundToInt(V * 100.f); }
}

// ============================================================================
// FTopLoadout
// ============================================================================

int32 FTopLoadout::StarOf(ETopPart P) const
{
	const int32 S = (int32)TopParts::SlotOf(P);
	return Part[S] == (int8)P ? Star[S] : 0;
}

int32 FTopLoadout::TagCount(ETopTag T) const
{
	int32 N = 0;
	for (int32 S = 0; S < (int32)ETopSlot::Count; ++S)
	{
		N += Part[S] >= 0 && TopParts::HasTag((ETopPart)Part[S], T) ? 1 : 0;
	}
	return N;
}

void FTopLoadout::Apply(ETopPart P)
{
	const int32 S = (int32)TopParts::SlotOf(P);
	if (Part[S] == (int8)P)
	{
		Star[S] = (uint8)FMath::Min<int32>(Star[S] + 1, MaxStar);
	}
	else
	{
		Part[S] = (int8)P;
		Star[S] = 1;
	}
}

bool FTopLoadout::WouldReplace(ETopPart P, ETopPart& OutOld, int32& OutOldStar) const
{
	const int32 S = (int32)TopParts::SlotOf(P);
	if (Part[S] < 0 || Part[S] == (int8)P)
	{
		return false;
	}
	OutOld = (ETopPart)Part[S];
	OutOldStar = Star[S];
	return true;
}

// ============================================================================
// 定义
// ============================================================================

ETopSlot TopParts::SlotOf(ETopPart P)
{
	switch (P)
	{
	case ETopPart::Saw: case ETopPart::Blade: case ETopPart::Magnet: case ETopPart::Turbine: case ETopPart::Bulwark: return ETopSlot::Ring;
	case ETopPart::Heavy: case ETopPart::Wide: case ETopPart::Eccentric: case ETopPart::Flywheel: case ETopPart::Spring: return ETopSlot::Disc;
	case ETopPart::Sharp: case ETopPart::Flat: case ETopPart::Rubber: case ETopPart::Ball: case ETopPart::Drill: case ETopPart::MagTip: return ETopSlot::Tip;
	default: return ETopSlot::Core;
	}
}

const TCHAR* TopParts::Name(ETopPart P)
{
	switch (P)
	{
	case ETopPart::Saw: return TEXT("锯齿环");
	case ETopPart::Blade: return TEXT("飞刃环");
	case ETopPart::Magnet: return TEXT("磁环");
	case ETopPart::Heavy: return TEXT("重盘");
	case ETopPart::Wide: return TEXT("宽盘");
	case ETopPart::Eccentric: return TEXT("偏心盘");
	case ETopPart::Sharp: return TEXT("尖轴");
	case ETopPart::Flat: return TEXT("平轴");
	case ETopPart::Rubber: return TEXT("橡胶轴");
	case ETopPart::Ball: return TEXT("球轴");
	case ETopPart::Regen: return TEXT("回转核");
	case ETopPart::Dash: return TEXT("冲刺核");
	case ETopPart::Shield: return TEXT("护盾核");
	case ETopPart::Turbine: return TEXT("涡轮环");
	case ETopPart::Bulwark: return TEXT("护甲环");
	case ETopPart::Flywheel: return TEXT("飞轮盘");
	case ETopPart::Spring: return TEXT("弹簧盘");
	case ETopPart::Drill: return TEXT("钻头轴");
	case ETopPart::MagTip: return TEXT("磁轴");
	case ETopPart::Counter: return TEXT("反旋核");
	case ETopPart::Fury: return TEXT("怒核");
	case ETopPart::Rebound: return TEXT("弹芯");
	default: return TEXT("?");
	}
}

const TCHAR* TopParts::Star5Name(ETopPart P)
{
	switch (P)
	{
	case ETopPart::Saw: return TEXT("震荡");
	case ETopPart::Blade: return TEXT("刃旋风");
	case ETopPart::Magnet: return TEXT("黑洞");
	case ETopPart::Heavy: return TEXT("不动如山");
	case ETopPart::Wide: return TEXT("碾压");
	case ETopPart::Eccentric: return TEXT("一击必杀");
	case ETopPart::Sharp: return TEXT("永动");
	case ETopPart::Flat: return TEXT("疾风");
	case ETopPart::Rubber: return TEXT("抓地");
	case ETopPart::Ball: return TEXT("弹球");
	case ETopPart::Regen: return TEXT("吞噬");
	case ETopPart::Dash: return TEXT("连闪");
	case ETopPart::Shield: return TEXT("反甲");
	case ETopPart::Turbine: return TEXT("涡轮增压");
	case ETopPart::Bulwark: return TEXT("圆盾");
	case ETopPart::Flywheel: return TEXT("储能");
	case ETopPart::Spring: return TEXT("弹簧床");
	case ETopPart::Drill: return TEXT("钻穿");
	case ETopPart::MagTip: return TEXT("吸地");
	case ETopPart::Counter: return TEXT("逆流");
	case ETopPart::Fury: return TEXT("背水");
	case ETopPart::Rebound: return TEXT("无限弹");
	default: return TEXT("?");
	}
}

const TCHAR* TopParts::SlotName(ETopSlot S)
{
	switch (S)
	{
	case ETopSlot::Ring: return TEXT("攻击环");
	case ETopSlot::Disc: return TEXT("配重盘");
	case ETopSlot::Tip: return TEXT("轴尖");
	default: return TEXT("核心");
	}
}

FLinearColor TopParts::Color(ETopPart P)
{
	auto C = [](uint32 Hex) { return FLinearColor::FromSRGBColor(FColor((Hex >> 16) & 0xFF, (Hex >> 8) & 0xFF, Hex & 0xFF)); };
	switch (P)
	{
	case ETopPart::Saw: return C(0xD0573F);
	case ETopPart::Blade: return C(0xC9D3DC);
	case ETopPart::Magnet: return C(0x8A63C9);
	case ETopPart::Heavy: return C(0x6E6A66);
	case ETopPart::Wide: return C(0xD9A441);
	case ETopPart::Eccentric: return C(0xC2477A);
	case ETopPart::Sharp: return C(0x5FB0C9);
	case ETopPart::Flat: return C(0x7CC46A);
	case ETopPart::Rubber: return C(0x3D3A36);
	case ETopPart::Ball: return C(0xE88A3A);
	case ETopPart::Regen: return C(0x4CC08F);
	case ETopPart::Dash: return C(0x4F8FE0);
	case ETopPart::Shield: return C(0x7FD4F0);
	case ETopPart::Turbine: return C(0xF0B23A);
	case ETopPart::Bulwark: return C(0x5A78B0);
	case ETopPart::Flywheel: return C(0x58B8A0);
	case ETopPart::Spring: return C(0xB07AE0);
	case ETopPart::Drill: return C(0xC8A060);
	case ETopPart::MagTip: return C(0xE0C040);
	case ETopPart::Counter: return C(0x22C8E0);
	case ETopPart::Fury: return C(0xE04848);
	case ETopPart::Rebound: return C(0x9A70E0);
	default: return FLinearColor::White;
	}
}

FString TopParts::Describe(ETopPart P, int32 S)
{
	S = FMath::Clamp(S, 1, 5);
	if (S >= 5)
	{
		switch (P)
		{
		case ETopPart::Saw: return TEXT("每次撞击，周围 200 以内的其他陀螺受到一半伤害，并被推开");
		case ETopPart::Blade: return TEXT("另外多 3 片飞刃一直绕着自己转，碰到就掉转速");
		case ETopPart::Magnet: return TEXT("比自己小 0.7 倍以下的陀螺被吸住贴在身上，每秒被磨掉 15% 转速");
		case ETopPart::Heavy: return TEXT("按住 Shift 时完全不会被撞开，对方按全额反弹");
		case ETopPart::Wide: return TEXT("撞倒比自己小的陀螺时，碎片翻倍");
		case ETopPart::Eccentric: return TEXT("暴击撞到比自己小的陀螺，直接撞倒");
		case ETopPart::Sharp: return TEXT("转速不再自然下降，转速上限 +20%");
		case ETopPart::Flat: return TEXT("速度超过 600 时留下气流尾迹，碰到的敌人掉转速");
		case ETopPart::Rubber: return TEXT("被撞飞的距离再减半；不受场地的负面效果影响");
		case ETopPart::Ball: return TEXT("撞墙 / 立柱后自动向反弹方向冲刺一次，不耗转速");
		case ETopPart::Regen: return TEXT("转速可以超过上限，最多到 150%");
		case ETopPart::Dash: return TEXT("冲刺可以连按两次，第二次不耗转速");
		case ETopPart::Shield: return TEXT("护盾挡下的伤害按 2 倍还给对方");
		case ETopPart::Turbine: return TEXT("速度超过 700 时转速不掉，撞击伤害 +50%");
		case ETopPart::Bulwark: return TEXT("被撞时 30% 几率完全弹开：不掉转速、不被撞歪，对方被弹飞 1.5 倍");
		case ETopPart::Flywheel: return TEXT("转速在 80% 以上时冲刺不耗转速");
		case ETopPart::Spring: return TEXT("撞墙后弹起来腾空 0.4 秒，落地砸出冲击波");
		case ETopPart::Drill: return TEXT("冲刺撞到比自己小的陀螺直接穿过去，不减速");
		case ETopPart::MagTip: return TEXT("钢珠、磁铁、冰面、漩涡对你无效");
		case ETopPart::Counter: return TEXT("左旋；撞到右旋的敌人，让它歪一下、额外掉 15% 转速");
		case ETopPart::Fury: return TEXT("转速低于 30% 时不会晃，受到的伤害 -50%");
		case ETopPart::Rebound: return TEXT("撞墙后 1 秒内冲刺不耗转速、不进冷却");
		default: return FString();
		}
	}
	switch (P)
	{
	case ETopPart::Saw: return FString::Printf(TEXT("撞击伤害 +%d%%"), Pct(SawDamageMul(S) - 1.f));
	case ETopPart::Blade: return FString::Printf(TEXT("每 %.1f 秒向四周甩出 %d 片飞刃"), BladeInterval(S), BladeCount(S));
	case ETopPart::Magnet: return FString::Printf(TEXT("拾取范围 +%d%%，比自己小的陀螺会被慢慢拉过来"), Pct(MagnetRangeMul(S) - 1.f));
	case ETopPart::Heavy: return FString::Printf(TEXT("质量 +%d%%，最高速度 -%d%%"), Pct(HeavyMassMul(S) - 1.f), Pct(1.f - HeavySpeedMul(S)));
	case ETopPart::Wide: return FString::Printf(TEXT("体型额外 +%d%%"), Pct(WideRadiusMul(S) - 1.f));
	case ETopPart::Eccentric: return FString::Printf(TEXT("撞击有 %d%% 几率暴击，伤害 ×2"), Pct(EccentricChance(S)));
	case ETopPart::Sharp: return FString::Printf(TEXT("转速自然下降 -%d%%"), Pct(1.f - SharpDecayMul(S)));
	case ETopPart::Flat: return FString::Printf(TEXT("加速度 +%d%%，更滑（阻尼 -%d%%）"), Pct(FlatAccelMul(S) - 1.f), Pct(1.f - FlatDampingMul(S)));
	case ETopPart::Rubber: return FString::Printf(TEXT("被撞飞的距离 -%d%%"), Pct(1.f - RubberKnockMul(S)));
	case ETopPart::Ball: return FString::Printf(TEXT("撞墙 / 立柱反弹速度 +%d%%，撞墙不掉转速"), Pct(BallBounceBonus(S)));
	case ETopPart::Regen: return FString::Printf(TEXT("每颗碎片多回 %.0f 转速"), RegenBonus(S));
	case ETopPart::Dash: return FString::Printf(TEXT("冲刺冷却 -%d%%，消耗 -%d%%"), Pct(1.f - DashCooldownMul(S)), Pct(1.f - DashCostMul(S)));
	case ETopPart::Shield: return FString::Printf(TEXT("每 %.0f 秒生成一层护盾，挡掉一次撞击伤害"), ShieldInterval(S));
	case ETopPart::Turbine: return FString::Printf(TEXT("绕盆 / 擦护栏 / 走加速道时每秒回 %.0f 转速"), TurbineRegen(S));
	case ETopPart::Bulwark: return FString::Printf(TEXT("受到的撞击伤害 -%d%%，撞人时对方多弹开 15%%"), Pct(BulwarkCut(S)));
	case ETopPart::Flywheel: return FString::Printf(TEXT("转速上限 +%d%%，被撞歪后站回来更快"), Pct(FlywheelCapMul(S) - 1.f));
	case ETopPart::Spring: return FString::Printf(TEXT("撞墙 / 撞人后自己的反弹 +%d%%，撞墙不掉转速"), Pct(SpringBounce(S)));
	case ETopPart::Drill: return FString::Printf(TEXT("冲刺中撞击伤害 +%d%%，冲刺中不会被撞歪"), Pct(DrillDamageMul(S) - 1.f));
	case ETopPart::MagTip: return FString::Printf(TEXT("坡度对你的影响 -%d%%，碎片顺坡往你这边滑"), Pct(1.f - MagTipSlopeMul(S)));
	case ETopPart::Counter: return FString::Printf(TEXT("装上变左旋；和右旋对撞偷 %d%% 转速"), Pct(CounterSteal(S)));
	case ETopPart::Fury: return FString::Printf(TEXT("转速低于 50%% 时撞击伤害 +%d%%"), Pct(FuryDamageMul(S) - 1.f));
	case ETopPart::Rebound: return FString::Printf(TEXT("撞墙 / 保险杠后冲刺冷却 -%.2f 秒"), ReboundCut(S));
	default: return FString();
	}
}

float TopParts::SawDamageMul(int32 S) { return At(SawDmg, S); }
float TopParts::BladeInterval(int32 S) { return At(BladeInt, S); }
int32 TopParts::BladeCount(int32 S) { return (int32)At(BladeNum, S); }
float TopParts::MagnetRangeMul(int32 S) { return At(MagnetMul, S); }
float TopParts::HeavyMassMul(int32 S) { return At(HeavyMass, S); }
float TopParts::HeavySpeedMul(int32 S) { return At(HeavySpd, S); }
float TopParts::WideRadiusMul(int32 S) { return At(WideMul, S); }
float TopParts::EccentricChance(int32 S) { return At(EccChance, S); }
float TopParts::SharpDecayMul(int32 S) { return At(SharpDecay, S); }
float TopParts::FlatAccelMul(int32 S) { return At(FlatAccel, S); }
float TopParts::FlatDampingMul(int32 S) { return At(FlatDamp, S); }
float TopParts::RubberKnockMul(int32 S) { return At(RubberKnock, S); }
float TopParts::BallBounceBonus(int32 S) { return At(BallBonus, S); }
float TopParts::RegenBonus(int32 S) { return At(RegenAdd, S); }
float TopParts::DashCooldownMul(int32 S) { return At(DashCd, S); }
float TopParts::DashCostMul(int32 S) { return At(DashCost, S); }
float TopParts::ShieldInterval(int32 S) { return At(ShieldInt, S); }
float TopParts::TurbineRegen(int32 S) { return At(TurbineAdd, S); }
float TopParts::BulwarkCut(int32 S) { return At(BulwarkPct, S); }
float TopParts::FlywheelCapMul(int32 S) { return At(FlyCap, S); }
float TopParts::SpringBounce(int32 S) { return At(SpringAdd, S); }
float TopParts::DrillDamageMul(int32 S) { return At(DrillDmg, S); }
float TopParts::MagTipSlopeMul(int32 S) { return At(MagSlope, S); }
float TopParts::CounterSteal(int32 S) { return At(CounterPct, S); }
float TopParts::FuryDamageMul(int32 S) { return At(FuryDmg, S); }
float TopParts::ReboundCut(int32 S) { return At(ReboundSec, S); }

// ============================================================================
// 标签（G-8，决策 G43）
// ============================================================================

uint8 TopParts::Tags(ETopPart P)
{
	auto B = [](ETopTag T) { return (uint8)(1u << (uint32)T); };
	using E = ETopTag;
	switch (P)
	{
	case ETopPart::Saw: return B(E::Impact);
	case ETopPart::Blade: return B(E::Impact) | B(E::Harvest);
	case ETopPart::Magnet: return B(E::Harvest);
	case ETopPart::Heavy: return B(E::Guard);
	case ETopPart::Wide: return B(E::Impact) | B(E::Harvest);
	case ETopPart::Eccentric: return B(E::Impact);
	case ETopPart::Sharp: return B(E::Stamina);
	case ETopPart::Flat: return B(E::Speed);
	case ETopPart::Rubber: return B(E::Guard) | B(E::Speed);
	case ETopPart::Ball: return B(E::Bounce) | B(E::Stamina);
	case ETopPart::Regen: return B(E::Stamina) | B(E::Harvest);
	case ETopPart::Dash: return B(E::Speed) | B(E::Impact);
	case ETopPart::Shield: return B(E::Guard);
	case ETopPart::Turbine: return B(E::Speed) | B(E::Stamina);
	case ETopPart::Bulwark: return B(E::Guard) | B(E::Bounce);
	case ETopPart::Flywheel: return B(E::Stamina) | B(E::Speed);
	case ETopPart::Spring: return B(E::Bounce) | B(E::Guard);
	case ETopPart::Drill: return B(E::Impact) | B(E::Speed);
	case ETopPart::MagTip: return B(E::Harvest) | B(E::Guard);
	case ETopPart::Counter: return B(E::Stamina) | B(E::Harvest);
	case ETopPart::Fury: return B(E::Impact);
	case ETopPart::Rebound: return B(E::Bounce) | B(E::Speed);
	default: return 0;
	}
}

bool TopParts::HasTag(ETopPart P, ETopTag T)
{
	return (Tags(P) & (1u << (uint32)T)) != 0;
}

const TCHAR* TopParts::TagName(ETopTag T)
{
	switch (T)
	{
	case ETopTag::Impact: return TEXT("撞击");
	case ETopTag::Guard: return TEXT("守势");
	case ETopTag::Stamina: return TEXT("回旋");
	case ETopTag::Speed: return TEXT("疾驰");
	case ETopTag::Bounce: return TEXT("弹射");
	case ETopTag::Harvest: return TEXT("收割");
	default: return TEXT("?");
	}
}

FLinearColor TopParts::TagColor(ETopTag T)
{
	auto C = [](uint32 Hex) { return FLinearColor::FromSRGBColor(FColor((Hex >> 16) & 0xFF, (Hex >> 8) & 0xFF, Hex & 0xFF)); };
	switch (T)
	{
	case ETopTag::Impact: return C(0xC8402E);
	case ETopTag::Guard: return C(0x3E64A8);
	case ETopTag::Stamina: return C(0x2E9A58);
	case ETopTag::Speed: return C(0xD8801E);
	case ETopTag::Bounce: return C(0x8A4CC8);
	case ETopTag::Harvest: return C(0xB8901A);
	default: return FLinearColor::White;
	}
}

const TCHAR* TopParts::TagEffect(ETopTag T, int32 Count)
{
	switch (T)
	{
	case ETopTag::Impact: return Count >= 4 ? TEXT("连撞：1.5 秒内接连撞人，每次再 +20%") : Count >= 3 ? TEXT("撞击伤害再 +15%，被撞的敌人歪得更多") : TEXT("撞击伤害 +15%");
	case ETopTag::Guard: return Count >= 4 ? TEXT("反震：撞你的吃到它伤害的 50%") : Count >= 3 ? TEXT("被撞飞 -30%，被撞歪减半") : TEXT("受到的撞击伤害 -15%");
	case ETopTag::Stamina: return Count >= 4 ? TEXT("陀螺仪：不会擦地，每秒回 1% 转速") : Count >= 3 ? TEXT("转速低于 15% 才晃，站得更稳") : TEXT("转速自然下降 -25%");
	case ETopTag::Speed: return Count >= 4 ? TEXT("风火轮：擦边 / 加速道回转速，冲刺冷却 -30%") : Count >= 3 ? TEXT("速度 600 以上越快伤害越高（最多 +40%）") : TEXT("绕盆推力 ×1.5，擦边加速 ×2");
	case ETopTag::Bounce: return Count >= 4 ? TEXT("弹弹乐：撞墙重置冲刺，并放一圈冲击") : Count >= 3 ? TEXT("反弹击：撞墙后 1 秒内撞人伤害 +50%") : TEXT("撞墙 / 保险杠 / 钢珠 / 搅拌臂反弹 +30%");
	case ETopTag::Harvest: return Count >= 4 ? TEXT("收割者：碎片 +50%，场上碎片自己飞来") : Count >= 3 ? TEXT("碎片回转速 +50%，经验 +25%") : TEXT("拾取范围 +40%");
	default: return TEXT("");
	}
}
