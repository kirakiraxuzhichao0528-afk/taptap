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
	TOP_READ(PlayerRadius); TOP_READ(MassExponent);
	TOP_READ(Accel); TOP_READ(Damping); TOP_READ(ReverseBoost);
	TOP_READ(MaxSpin); TOP_READ(SpinDecay); TOP_READ(LowSpinFrac); TOP_READ(LowSpinAccelMul);
	TOP_READ(DashSpeed); TOP_READ(DashCost); TOP_READ(DashCooldown); TOP_READ(DashTime); TOP_READ(DashDamping); TOP_READ(DashDamageMul);
	TOP_READ(BrakeDamping); TOP_READ(BrakeAccelMul); TOP_READ(BrakeMassMul); TOP_READ(BrakeDamageMul); TOP_READ(BrakeDecayMul);
	TOP_READ(Restitution); TOP_READ(SpinRepel); TOP_READ(SpinKick); TOP_READ(HitDamage); TOP_READ(HitMinSpeed);
	TOP_READ(WallRestitution); TOP_READ(WallDamage);
	TOP_READ(ToppleTime); TOP_READ(DummyRespawn); TOP_READ(DummyHomeSpring);
	TOP_READ(SpinVisualRate); TOP_READ(WobbleAmount); TOP_READ(CamLookAhead); TOP_READ(CamSmooth); TOP_READ(CamWidth);
	TOP_READ(ShakePerSpeed); TOP_READ(ShakeMax);
#undef TOP_READ
}
