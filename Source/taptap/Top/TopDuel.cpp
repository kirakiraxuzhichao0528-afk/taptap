#include "Top/TopDuel.h"
#include "Top/TopTuning.h"

float TopDuel::MashFromPresses(int32 PressesInLastSecond)
{
	// 1 秒 3 次以下 = 没在连打，10 次以上 = 打满
	return FMath::Clamp((PressesInLastSecond - 3) / 7.f, 0.f, 1.f);
}

float TopDuel::MashMul(float Mash)
{
	const float R = FTopTuning::Get().DuelMashRange;
	return (1.f + R) - 2.f * R * FMath::Clamp(Mash, 0.f, 1.f);
}

float TopDuel::DefenseMul(const FTopLoadout& L)
{
	// G-8：护甲环、飞轮盘也减伤；守势标签每件 +5%
	const float Cut = 0.08f * L.StarOf(ETopPart::Heavy) + 0.05f * L.StarOf(ETopPart::Wide)
		+ 0.06f * L.StarOf(ETopPart::Sharp) + 0.07f * L.StarOf(ETopPart::Rubber)
		+ 0.06f * L.StarOf(ETopPart::Bulwark) + 0.04f * L.StarOf(ETopPart::Flywheel) + 0.05f * L.TagCount(ETopTag::Guard);
	return FMath::Max(0.4f, 1.f - Cut);
}

float TopDuel::AttackPerSec(const FTopLoadout& L)
{
	// G-8：撞击标签每件攻击 +10%
	return FTopTuning::Get().DuelPlayerAttack * TopParts::SawDamageMul(L.StarOf(ETopPart::Saw)) * (1.f + 0.1f * L.TagCount(ETopTag::Impact));
}

const TCHAR* TopDuel::BurstName(ETopPart P)
{
	switch (P)
	{
	case ETopPart::Saw: return TEXT("锯齿撕咬");
	case ETopPart::Blade: return TEXT("飞刃连斩");
	case ETopPart::Magnet: return TEXT("磁吸");
	case ETopPart::Heavy: return TEXT("压制");
	case ETopPart::Wide: return TEXT("碾压");
	case ETopPart::Eccentric: return TEXT("暴击");
	case ETopPart::Sharp: return TEXT("稳定");
	case ETopPart::Flat: return TEXT("疾风");
	case ETopPart::Rubber: return TEXT("卸力");
	case ETopPart::Ball: return TEXT("反弹");
	case ETopPart::Regen: return TEXT("回转");
	case ETopPart::Dash: return TEXT("冲锋");
	case ETopPart::Shield: return TEXT("护盾");
	case ETopPart::Turbine: return TEXT("涡轮");
	case ETopPart::Bulwark: return TEXT("硬抗");
	case ETopPart::Flywheel: return TEXT("飞轮");
	case ETopPart::Spring: return TEXT("回弹");
	case ETopPart::Drill: return TEXT("钻击");
	case ETopPart::MagTip: return TEXT("吸转");
	case ETopPart::Counter: return TEXT("反旋");
	case ETopPart::Fury: return TEXT("怒击");
	case ETopPart::Rebound: return TEXT("弹击");
	default: return TEXT("?");
	}
}

namespace
{
	/** 配件发动：数值 × 星级，5 星换成大数 */
	float Scaled(int32 Star, float PerStar, float Star5)
	{
		return Star >= FTopLoadout::MaxStar ? Star5 : PerStar * Star;
	}

	void Burst(FTopDuelState& S, const FTopLoadout& L, ETopPart P)
	{
		const int32 Star = L.StarOf(P);
		const FString Head = FString::Printf(TEXT("%s · %s"), TopParts::Name(P), TopDuel::BurstName(P));
		auto Hit = [&](float V)
		{
			S.BossSpin -= V;
			S.Events.Add({ FString::Printf(TEXT("%s  -%.0f"), *Head, V), (int32)P, true });
		};
		auto Heal = [&](float V)
		{
			S.PlayerSpin = FMath::Min(S.PlayerCap, S.PlayerSpin + V);
			S.Events.Add({ FString::Printf(TEXT("%s  +%.0f"), *Head, V), (int32)P, true });
		};
		auto Note = [&](const TCHAR* What)
		{
			S.Events.Add({ FString::Printf(TEXT("%s  %s"), *Head, What), (int32)P, true });
		};
		switch (P)
		{
		case ETopPart::Saw: Hit(TopDuel::AttackPerSec(L) * (Star >= 5 ? 3.f : 2.f)); break;
		case ETopPart::Blade: Hit(Scaled(Star, 40.f, 300.f)); break;
		case ETopPart::Magnet:
		{
			const float V = Scaled(Star, 30.f, 200.f);
			S.BossSpin -= V;
			S.PlayerSpin = FMath::Min(S.PlayerCap, S.PlayerSpin + V);
			S.Events.Add({ FString::Printf(TEXT("%s  吸走 %.0f"), *Head, V), (int32)P, true });
			break;
		}
		case ETopPart::Heavy: S.HeavyBuff = 2.f; Note(Star >= 5 ? TEXT("2 秒免疫") : TEXT("2 秒伤害减半")); break;
		case ETopPart::Wide: Hit(Scaled(Star, 30.f, 250.f)); break;
		case ETopPart::Eccentric: Hit(Scaled(Star, 50.f, 300.f)); break;
		case ETopPart::Sharp: Heal(Scaled(Star, 25.f, 200.f)); break;
		case ETopPart::Flat: S.FlatBuff = 2.f; Note(Star >= 5 ? TEXT("2 秒攻击 ×2") : TEXT("2 秒攻击 ×1.4")); break;
		case ETopPart::Rubber: S.SurgeCut = Star >= 5 ? 1.f : 0.6f; Note(Star >= 5 ? TEXT("下次猛击免疫") : TEXT("下次猛击 -60%")); break;
		case ETopPart::Ball: Hit(Scaled(Star, 40.f, 300.f)); break;
		case ETopPart::Regen: Heal(Scaled(Star, 35.f, 250.f)); break;
		case ETopPart::Dash: Hit(Scaled(Star, 45.f, 300.f)); break;
		case ETopPart::Shield: S.bSurgeBlock = true; S.bSurgeReflect = Star >= 5; Note(Star >= 5 ? TEXT("挡下并反弹下次猛击") : TEXT("挡下下次猛击")); break;
		// G-8 新配件
		case ETopPart::Turbine: Heal(Scaled(Star, 30.f, 220.f)); break;
		case ETopPart::Bulwark: S.SurgeCut = Star >= 5 ? 1.f : 0.5f; Note(Star >= 5 ? TEXT("下次猛击免疫") : TEXT("下次猛击 -50%")); break;
		case ETopPart::Flywheel: Heal(Scaled(Star, 30.f, 220.f)); break;
		case ETopPart::Spring: Hit(Scaled(Star, 40.f, 280.f)); break;
		case ETopPart::Drill: Hit(Scaled(Star, 55.f, 320.f)); break;
		case ETopPart::MagTip: Heal(Scaled(Star, 25.f, 180.f)); break;
		case ETopPart::Counter:
		{
			const float V = Scaled(Star, 35.f, 240.f);
			S.BossSpin -= V;
			S.PlayerSpin = FMath::Min(S.PlayerCap, S.PlayerSpin + V * 0.5f);
			S.Events.Add({ FString::Printf(TEXT("%s  偷走 %.0f"), *Head, V), (int32)P, true });
			break;
		}
		case ETopPart::Fury: Hit(Scaled(Star, 45.f, 300.f) * (S.PlayerSpin < S.PlayerCap * 0.5f ? 1.6f : 1.f)); break;
		case ETopPart::Rebound: Hit(Scaled(Star, 40.f, 280.f)); break;
		default: break;
		}
	}
}

void TopDuel::Step(FTopDuelState& S, const FTopLoadout& L, float Dt, float Mash)
{
	if (S.IsOver() || Dt <= 0.f)
	{
		return;
	}
	const FTopTuning& T = FTopTuning::Get();
	S.Time += Dt;
	S.FlatBuff = FMath::Max(0.f, S.FlatBuff - Dt);
	S.HeavyBuff = FMath::Max(0.f, S.HeavyBuff - Dt);
	const float Def = DefenseMul(L);
	const float MashK = MashMul(Mash);

	// 持续互扣
	const float FlatMul = S.FlatBuff > 0.f ? (L.Is5(ETopPart::Flat) ? 2.f : 1.4f) : 1.f;
	S.BossSpin -= AttackPerSec(L) * FlatMul * Dt;
	const float HeavyMul = S.HeavyBuff > 0.f ? (L.Is5(ETopPart::Heavy) ? 0.f : 0.5f) : 1.f;
	S.PlayerSpin -= T.DuelBossAttack * Def * MashK * HeavyMul * Dt;
	S.PlayerSpin = FMath::Min(S.PlayerCap, S.PlayerSpin + T.DuelRegenPerStar * L.StarOf(ETopPart::Regen) * Dt);

	// Boss 猛击
	if (S.Time >= S.NextSurge)
	{
		S.NextSurge += T.DuelSurgeInterval;
		const float Raw = T.DuelSurge * Def * MashK;
		if (S.bSurgeBlock)
		{
			S.bSurgeBlock = false;
			if (S.bSurgeReflect)
			{
				S.BossSpin -= Raw * 2.f;
				S.Events.Add({ FString::Printf(TEXT("护盾反弹猛击  -%.0f"), Raw * 2.f), (int32)ETopPart::Shield, true });
			}
			else
			{
				S.Events.Add({ TEXT("Boss 猛击  被护盾挡下"), -1, false });
			}
			S.bSurgeReflect = false;
		}
		else
		{
			const float V = Raw * (1.f - S.SurgeCut);
			S.SurgeCut = 0.f;
			S.PlayerSpin -= V;
			S.Events.Add({ FString::Printf(TEXT("Boss 猛击  -%.0f"), V), -1, false });
		}
	}

	// 配件轮流发动：攻击环 → 配重盘 → 轴尖 → 核心，跳过空槽
	if (S.Time >= S.NextBurst)
	{
		S.NextBurst += T.DuelBurstInterval;
		for (int32 Tries = 0; Tries < (int32)ETopSlot::Count; ++Tries)
		{
			const int32 Slot = S.NextSlot;
			S.NextSlot = (S.NextSlot + 1) % (int32)ETopSlot::Count;
			if (L.Part[Slot] >= 0)
			{
				Burst(S, L, (ETopPart)L.Part[Slot]);
				break;
			}
		}
	}
	S.PlayerSpin = FMath::Max(S.PlayerSpin, -1.f);
	S.BossSpin = FMath::Max(S.BossSpin, -1.f);
	// 同一步双方都归零：算玩家输（Boss 更硬）
	if (S.BossSpin <= 0.f && S.PlayerSpin <= 0.f)
	{
		S.BossSpin = 1.f;
	}
}

bool TopDuel::Simulate(const FTopLoadout& L, float PlayerSpin, float PlayerCap, float BossSpin, float Mash, float& OutTime, float& OutPlayerLeft, float& OutBossLeft)
{
	FTopDuelState S;
	S.PlayerSpin = PlayerSpin;
	S.PlayerCap = PlayerCap;
	S.BossSpin = S.BossStart = BossSpin;
	while (!S.IsOver() && S.Time < 60.f)
	{
		Step(S, L, 1.f / 60.f, Mash);
		S.Events.Reset();
	}
	OutTime = S.Time;
	OutPlayerLeft = S.PlayerSpin;
	OutBossLeft = S.BossSpin;
	return S.PlayerWon();
}
