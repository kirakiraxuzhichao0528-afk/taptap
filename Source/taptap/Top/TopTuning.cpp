#include "Top/TopTuning.h"
#include "Dom/JsonObject.h"

FTopTuning& FTopTuning::Get()
{
	static FTopTuning Instance;
	return Instance;
}

void FTopTuning::LoadFromJson(const TSharedPtr<FJsonObject>& Json)
{
	*this = FTopTuning();
	if (!Json.IsValid())
	{
		return;
	}
	auto Read = [&Json](const TCHAR* Name, float& Value)
	{
		double V = 0.0;
		if (Json->TryGetNumberField(Name, V))
		{
			Value = (float)V;
		}
	};
#define TOP_READ(Field) Read(TEXT(#Field), Field)
	TOP_READ(ArenaWidth); TOP_READ(ArenaHeight);
	TOP_READ(StadiumRadius); TOP_READ(StadiumFlat); TOP_READ(SlopeAccel); TOP_READ(SlopeExp); TOP_READ(GyroDown); TOP_READ(GyroSide);
	TOP_READ(RailGrind); TOP_READ(RailGrindDecay); TOP_READ(RackGain); TOP_READ(RackLoss); TOP_READ(RackHold); TOP_READ(TiltStand); TOP_READ(TiltGrow); TOP_READ(TiltPrecess); TOP_READ(TiltWalk);
	TOP_READ(TiltHit); TOP_READ(TiltHitMax); TOP_READ(TiltMax); TOP_READ(TiltScrape); TOP_READ(ScrapeDecay); TOP_READ(SlopeLean); TOP_READ(ShardSlide);
	TOP_READ(SameSpinKick); TOP_READ(SameSpinDamage); TOP_READ(OppoSpinKick); TOP_READ(OppoSpinDamage); TOP_READ(SpinSteal); TOP_READ(LeftSpinChance); TOP_READ(TrailTime);
	TOP_READ(PlayerRadius); TOP_READ(MassExponent);
	TOP_READ(Accel); TOP_READ(Damping); TOP_READ(ReverseBoost);
	TOP_READ(MaxSpin); TOP_READ(SpinDecay); TOP_READ(LowSpinFrac); TOP_READ(LowSpinAccelMul);
	TOP_READ(DashSpeed); TOP_READ(DashCost); TOP_READ(DashCooldown); TOP_READ(DashTime); TOP_READ(DashDamping); TOP_READ(DashDamageMul);
	TOP_READ(BrakeDamping); TOP_READ(BrakeAccelMul); TOP_READ(BrakeMassMul); TOP_READ(BrakeDamageMul); TOP_READ(BrakeDecayMul);
	TOP_READ(Restitution); TOP_READ(SpinRepel); TOP_READ(SpinKick); TOP_READ(HitDamage); TOP_READ(HitMinSpeed);
	TOP_READ(WallRestitution); TOP_READ(WallDamage);
	TOP_READ(ToppleTime); TOP_READ(DummyRespawn); TOP_READ(DummyHomeSpring);
	TOP_READ(SpinVisualRate); TOP_READ(WobbleAmount); TOP_READ(CamLookAhead); TOP_READ(CamSmooth); TOP_READ(CamWidth); TOP_READ(CamZoomPerGrowth);
	TOP_READ(ShakePerSpeed); TOP_READ(ShakeMax);
	double Lv = MaxLevel;
	if (Json->TryGetNumberField(TEXT("MaxLevel"), Lv)) { MaxLevel = FMath::Max(1, (int32)Lv); }
	TOP_READ(GrowthPerLevel); TOP_READ(SizeDamageExp); TOP_READ(XpBase); TOP_READ(XpPerLevel);
	TOP_READ(ShardBase); TOP_READ(ShardPerMass); TOP_READ(ShardMax); TOP_READ(ShardLife); TOP_READ(ShardBlink);
	TOP_READ(PickupRadius); TOP_READ(ShardFlySpeed); TOP_READ(ShardSpin);
	TOP_READ(FoodMinDist); TOP_READ(FoodMaxDist); TOP_READ(DummySpinPerMass);
	TOP_READ(BladeDamage); TOP_READ(BladeSpeed); TOP_READ(BladeLife); TOP_READ(BladeRadius);
	TOP_READ(OrbitPad); TOP_READ(OrbitSpeed); TOP_READ(OrbitDamage); TOP_READ(OrbitHitInterval);
	TOP_READ(SawShockRadius); TOP_READ(SawShockPush); TOP_READ(MagnetPull); TOP_READ(BlackHoleDrain); TOP_READ(BlackHoleRatio);
	TOP_READ(WindSpeed); TOP_READ(WindLife); TOP_READ(WindDrain); TOP_READ(ShieldMinDamage); TOP_READ(DoubleDashWindow);
	TOP_READ(TierSeconds); TOP_READ(MaxTier); TOP_READ(PopBase); TOP_READ(PopPerTier); TOP_READ(SpinPerTier); TOP_READ(SpeedPerTier); TOP_READ(FirePerTier); TOP_READ(DespawnDist);
	TOP_READ(WanderAccel); TOP_READ(FleeRange); TOP_READ(ChaserAccel); TOP_READ(ChaseRange); TOP_READ(ChargeRange); TOP_READ(WindUpTime); TOP_READ(ChargeSpeed); TOP_READ(ChargeCooldown);
	TOP_READ(ShooterAccel); TOP_READ(ShooterNear); TOP_READ(ShooterFar); TOP_READ(FireInterval); TOP_READ(BruteAccel);
	TOP_READ(EnemyBulletDamage); TOP_READ(EnemyBulletSpeed); TOP_READ(EnemyBulletLife); TOP_READ(EnemyBulletRadius);
	TOP_READ(BossRadiusMul); TOP_READ(BossSpin); TOP_READ(BossMinSpinFrac); TOP_READ(BossSpawnDist); TOP_READ(BossAccel); TOP_READ(BossWindUp); TOP_READ(BossChargeCooldown); TOP_READ(BossFireInterval);
	TOP_READ(DuelPlayerAttack); TOP_READ(DuelBossAttack); TOP_READ(DuelSurge); TOP_READ(DuelSurgeInterval); TOP_READ(DuelBurstInterval); TOP_READ(DuelRegenPerStar); TOP_READ(DuelMashRange);
	TOP_READ(DuelZoom); TOP_READ(DuelIntroTime); TOP_READ(DuelIntroScale);
#undef TOP_READ
}
