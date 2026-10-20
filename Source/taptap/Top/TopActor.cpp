#include "Top/TopActor.h"
#include "Top/TopArt.h"
#include "Top/TopTuning.h"
#include "Top/TopMesh.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/ClayTuning.h"
#include "Engine/World.h"

namespace
{
	// 渲染层级（半透明排序）
	constexpr int32 LayerBody = 10;
	constexpr int32 LayerOutline = 11;
	constexpr int32 LayerShield = 12;
	// 玩家画在敌人上面
	constexpr int32 PlayerBoost = 5;
}

ATop::ATop()
{
	PrimaryActorTick.bCanEverTick = false;
	AutoPossessAI = EAutoPossessAI::Disabled;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	BodyMesh = CreateDefaultSubobject<UTopMeshComponent>(TEXT("Body"));
	BodyMesh->SetupAttachment(Root);
	OutlineSprite = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Outline"));
	OutlineSprite->SetupAttachment(Root);
	ShieldSprite = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Shield"));
	ShieldSprite->SetupAttachment(Root);
}

void ATop::Init(ETopKind InKind, float InRadius, const FLinearColor& InColor, const FVector2D& InPos)
{
	const FTopTuning& T = FTopTuning::Get();
	Kind = InKind;
	Radius = InRadius;
	Mass = T.MassForRadius(Radius);
	MaxSpin = IsPlayer() ? T.MaxSpin : FMath::Max(60.f, T.DummySpinPerMass * Mass);
	Spin = MaxSpin;
	Color = InColor;
	Pos = Home = InPos;
	Vel = FVector2D::ZeroVector;
	Angle = FMath::FRandRange(0.f, 360.f);
	WobblePhase = FMath::FRandRange(0.f, 6.28f);
	Tilt = ShowTilt = FVector2D::ZeroVector;
	Trail.Reset();
	bToppled = false;
	Level = 1;
	Xp = 0.f;
	Loadout = FTopLoadout();
	if (IsPlayer())
	{
		RecomputeStats();
		Spin = MaxSpin;
	}
	RefreshArt();
	SetActorLocation(Clay2D::To3D(Pos));
}

void ATop::RecomputeStats()
{
	if (!IsPlayer())
	{
		return;
	}
	const FTopTuning& T = FTopTuning::Get();
	Radius = T.PlayerRadius * (1.f + T.GrowthPerLevel * (Level - 1)) * TopParts::WideRadiusMul(Star(ETopPart::Wide));
	Mass = T.MassForRadius(Radius) * TopParts::HeavyMassMul(Star(ETopPart::Heavy));
	MaxSpin = T.MaxSpin * (Loadout.Is5(ETopPart::Sharp) ? 1.2f : 1.f) * TopParts::FlywheelCapMul(Star(ETopPart::Flywheel));
	// 反旋核：装上就变左旋（决策 G44）
	SpinDir = Star(ETopPart::Counter) > 0 ? -1.f : 1.f;
	Spin = FMath::Min(Spin, SpinCap());
	// 攻击环的颜色画在陀螺外圈上，装了什么一眼看得出
	const int8 RingPart = Loadout.Part[(int32)ETopSlot::Ring];
	RingColor = RingPart >= 0 ? TopParts::Color((ETopPart)RingPart) : FLinearColor::Transparent;
	RefreshArt();
}

void ATop::RefreshArt()
{
	const int32 Boost = IsPlayer() ? PlayerBoost : 0;
	BodyMesh->SetLayer(LayerBody + Boost);
	OutlineSprite->SetArt(TopArt::Outline(this, Radius));
	OutlineSprite->SetLayer(LayerOutline + Boost);
	OutlineSprite->SetVisibility(false);
	ShieldSprite->SetArt(TopArt::Outline(this, Radius + 8.f));
	ShieldSprite->SetLayer(LayerShield + Boost);
	ShieldSprite->SetTint(FLinearColor(0.5f, 0.85f, 1.f, 0.85f));
	ShieldSprite->SetVisibility(false);
	ArtRadius = Radius;
}

int32 ATop::TipPart() const
{
	if (IsPlayer())
	{
		return Loadout.Part[(int32)ETopSlot::Tip];
	}
	return EnemyTip;
}

float ATop::TipGrip() const
{
	// 尖头几乎不绕、沉到中心；平头绕盆飞快；橡胶抓地最强；球头居中（决策 G38）
	switch (TipPart())
	{
	case (int32)ETopPart::Sharp: return 0.2f;
	case (int32)ETopPart::Flat: return 1.f;
	case (int32)ETopPart::Rubber: return 1.25f;
	case (int32)ETopPart::Ball: return 0.45f;
	case (int32)ETopPart::Drill: return 0.9f;
	case (int32)ETopPart::MagTip: return 0.5f;
	default: return 0.6f;
	}
}

float ATop::TipStand() const
{
	switch (TipPart())
	{
	case (int32)ETopPart::Sharp: return 1.3f;
	case (int32)ETopPart::Flat: return 0.8f;
	case (int32)ETopPart::Ball: return 1.5f;
	case (int32)ETopPart::MagTip: return 1.2f;
	default: return 1.f;
	}
}

float ATop::SpinFrac() const
{
	return FMath::Clamp(Spin / FMath::Max(MaxSpin, 1.f), 0.f, 1.f);
}

float ATop::SpinCap() const
{
	return MaxSpin * (Loadout.Is5(ETopPart::Regen) ? 1.5f : 1.f);
}

float ATop::EffectiveMass() const
{
	if (bToppled)
	{
		return Mass;
	}
	// 不动如山：重盘满星按住 Shift，基本推不动
	if (bBrake && Loadout.Is5(ETopPart::Heavy))
	{
		return Mass * 1000.f;
	}
	return Mass * (bBrake ? FTopTuning::Get().BrakeMassMul : 1.f);
}

void ATop::Damage(float Amount)
{
	if (bToppled || Amount <= 0.f)
	{
		return;
	}
	Spin -= Amount;
	HitFlash = FMath::Max(HitFlash, FMath::Clamp(Amount / 40.f, 0.3f, 1.f));
	if (Spin <= 0.f)
	{
		Topple();
	}
}

void ATop::Topple()
{
	// 倒向倾斜的方向；没歪时随便倒一边
	FallDir = ShowTilt.SizeSquared() > 1e-4 ? ShowTilt.GetSafeNormal() : FVector2D(FMath::Cos(WobblePhase), FMath::Sin(WobblePhase));
	Spin = 0.f;
	bToppled = true;
	ToppleTimer = 0.f;
	RespawnTimer = FTopTuning::Get().DummyRespawn;
	InputDir = FVector2D::ZeroVector;
	bBrake = false;
	DashTimer = 0.f;
	bShield = false;
}

void ATop::Revive()
{
	Pos = Home;
	Vel = FVector2D::ZeroVector;
	Spin = MaxSpin;
	bToppled = false;
	ToppleTimer = 0.f;
	HitFlash = 0.f;
	Tilt = ShowTilt = FVector2D::ZeroVector;
	Trail.Reset();
}

void ATop::UpdateVisual(float DeltaSeconds, float PlayerRadius, bool bShowCompare)
{
	const FTopTuning& T = FTopTuning::Get();
	const float Frac = SpinFrac();
	HitFlash = FMath::Max(0.f, HitFlash - DeltaSeconds * 4.f);
	if (!FMath::IsNearlyEqual(ArtRadius, Radius, 0.5f))
	{
		RefreshArt();
	}

	float Opacity = 1.f;
	float SpinRate = 0.f;
	if (!bToppled)
	{
		// 按转向转（右旋 = 顺时针）；转速越低转得越慢。晃动、倾斜由 GameMode 的物理写进 ShowTilt（G-7）
		SpinRate = T.SpinVisualRate * FMath::Max(Frac, 0.08f);
		Angle -= SpinDir * SpinRate * DeltaSeconds;
		WobblePhase += DeltaSeconds * 6.f;
		// 追击型蓄力：原地发抖
		if (WindUp > 0.f)
		{
			ShowTilt += FVector2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * 0.12f;
		}
	}
	else
	{
		// 倒下：倒向 FallDir 躺平，像硬币一样越晃越快地停下（欧拉盘），木桩陀螺随后淡出
		ToppleTimer += DeltaSeconds;
		const float K = FMath::Clamp(ToppleTimer / FMath::Max(T.ToppleTime, 0.01f), 0.f, 1.f);
		const float Ease = 1.f - FMath::Square(1.f - K);
		SpinRate = T.SpinVisualRate * 0.15f * (1.f - Ease);
		Angle -= SpinDir * SpinRate * DeltaSeconds;
		const float Rattle = (1.f - K) * 0.5f;
		const float Freq = 4.f + 30.f * K;
		WobblePhase += DeltaSeconds * Freq;
		const FVector2D Side(-FallDir.Y, FallDir.X);
		const FVector2D Dir = (FallDir + Side * (Rattle * FMath::Sin(WobblePhase))).GetSafeNormal();
		ShowTilt = Dir * FMath::Lerp(0.45f, 1.38f, Ease);
		if (!IsPlayer() && RespawnTimer < 0.6f)
		{
			Opacity = FMath::Clamp(RespawnTimer / 0.6f, 0.f, 1.f);
		}
	}

	// 轴尖划痕：每 0.035 秒记一个点（G-7）
	TrailTimer -= DeltaSeconds;
	if (TrailTimer <= 0.f && DeltaSeconds > 0.f)
	{
		TrailTimer = 0.035f;
		const int32 MaxPts = FMath::Max(2, FMath::RoundToInt(T.TrailTime / 0.035f));
		if (Trail.Num() == 0 || FVector2D::DistSquared(Trail.Last(), Pos) > 4.0 || bToppled)
		{
			Trail.Add(Pos);
		}
		else if (Trail.Num() > 0)
		{
			Trail.RemoveAt(0);
		}
		while (Trail.Num() > MaxPts)
		{
			Trail.RemoveAt(0);
		}
	}

	SetActorLocation(Clay2D::To3D(Pos));
	// 被撞时弹一下
	const float Pop = 1.f + 0.1f * HitFlash;
	BodyMesh->Begin();
	TopBodyMesh::Draw(*BodyMesh, *this, SpinRate, Opacity, Pop);
	BodyMesh->Commit();
	// 描边、护盾跟着攻击环（倾斜时往倾斜方向错开）
	const float Theta = FMath::Min((float)ShowTilt.Size(), 1.45f);
	const FVector2D Offset = Theta > 0.001f ? ShowTilt / ShowTilt.Size() * (Radius * 0.6f * FMath::Sin(Theta)) : FVector2D::ZeroVector;

	// 体型对比：比玩家小 = 绿，差不多 = 黄，比玩家大 = 红（决策 G4）
	const bool bCompare = bShowCompare && !IsPlayer() && !bToppled;
	OutlineSprite->SetVisibility(bCompare);
	if (bCompare)
	{
		const float Ratio = Radius / FMath::Max(PlayerRadius, 1.f);
		const FLinearColor C = Ratio < 0.87f ? FLinearColor(0.35f, 0.85f, 0.35f, 0.85f)
			: Ratio <= 1.15f ? FLinearColor(1.f, 0.82f, 0.25f, 0.85f)
			: FLinearColor(0.95f, 0.3f, 0.25f, 0.9f);
		// 蓄力时外圈闪红光，提示马上要冲过来
		const bool bWarn = WindUp > 0.f && FMath::Frac(GetWorld()->GetTimeSeconds() * 8.f) < 0.5f;
		OutlineSprite->SetTint(bWarn ? FLinearColor(1.f, 0.15f, 0.1f, 1.f) : C);
		OutlineSprite->SetRelativeLocation(Clay2D::To3D(Offset));
	}

	// 护盾：一圈淡蓝光，微微呼吸
	const bool bShowShield = bShield && !bToppled;
	ShieldSprite->SetVisibility(bShowShield);
	if (bShowShield)
	{
		ShieldSprite->SetRelativeLocation(Clay2D::To3D(Offset));
		const float Pulse = 1.f + 0.04f * FMath::Sin(WobblePhase * 0.7f + GetWorld()->GetTimeSeconds() * 5.f);
		ShieldSprite->SetRelativeScale3D(FVector(Pulse));
	}
}

// ============================================================================
// ATopProp
// ============================================================================

ATopProp::ATopProp()
{
	PrimaryActorTick.bCanEverTick = false;
	Sprite = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Sprite"));
	SetRootComponent(Sprite);
}

// ============================================================================
// ATopSpritePool
// ============================================================================

ATopSpritePool::ATopSpritePool()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ATopSpritePool::Setup(const FGreyArt& Art, int32 Count, int32 Layer)
{
	for (int32 i = 0; i < Count; ++i)
	{
		UFlatSpriteComponent* S = NewObject<UFlatSpriteComponent>(this);
		S->SetupAttachment(GetRootComponent());
		S->RegisterComponent();
		S->SetArt(Art);
		S->SetLayer(Layer);
		S->SetVisibility(false);
		Sprites.Add(S);
	}
}

void ATopSpritePool::Place(int32 Index, const FVector2D& Pos, float Scale, float Angle, const FLinearColor& Tint)
{
	if (!Sprites.IsValidIndex(Index))
	{
		return;
	}
	UFlatSpriteComponent* S = Sprites[Index];
	S->SetVisibility(Tint.A > 0.001f);
	S->SetWorldLocation(Clay2D::To3D(Pos));
	S->SetRelativeRotation(Clay2D::AngleToRot(Angle));
	S->SetRelativeScale3D(FVector(Scale));
	S->SetTint(Tint);
}

void ATopSpritePool::HideFrom(int32 Used)
{
	for (int32 i = FMath::Max(Used, 0); i < Sprites.Num(); ++i)
	{
		if (Sprites[i]->IsVisible())
		{
			Sprites[i]->SetVisibility(false);
		}
	}
}

// ============================================================================
// ATopFx
// ============================================================================

namespace
{
	constexpr int32 SparkCount = 128;
	constexpr int32 RippleCount = 12;
	constexpr int32 LayerSpark = 50;
	constexpr int32 LayerRipple = 49;
	/** 波纹贴图按这个半径画，用缩放放大 */
	constexpr float RippleArtRadius = 100.f;
	constexpr float RippleTime = 0.35f;
}

ATopFx::ATopFx()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ATopFx::BeginPlay()
{
	Super::BeginPlay();
	Particles.SetNum(SparkCount);
	const FGreyArt Art = TopArt::Spark(this);
	for (int32 i = 0; i < SparkCount; ++i)
	{
		UFlatSpriteComponent* S = NewObject<UFlatSpriteComponent>(this);
		S->SetupAttachment(GetRootComponent());
		S->RegisterComponent();
		S->SetArt(Art);
		S->SetLayer(LayerSpark);
		S->SetVisibility(false);
		Sprites.Add(S);
	}
	Ripples.SetNum(RippleCount);
	const FGreyArt RingArt = TopArt::Outline(this, RippleArtRadius);
	for (int32 i = 0; i < RippleCount; ++i)
	{
		UFlatSpriteComponent* S = NewObject<UFlatSpriteComponent>(this);
		S->SetupAttachment(GetRootComponent());
		S->RegisterComponent();
		S->SetArt(RingArt);
		S->SetLayer(LayerRipple);
		S->SetVisibility(false);
		RippleSprites.Add(S);
	}
}

void ATopFx::Burst(const FVector2D& Pos, const FVector2D& Dir, int32 Count, float Speed)
{
	if (Particles.Num() == 0)
	{
		return;
	}
	const FVector2D Side(-Dir.Y, Dir.X);
	for (int32 i = 0; i < Count; ++i)
	{
		FParticle& P = Particles[Next];
		Next = (Next + 1) % Particles.Num();
		// 火花沿接触面的切线方向两边飞，稍微往外偏
		const float SideSign = (i % 2 == 0) ? 1.f : -1.f;
		const FVector2D V = (Side * SideSign + Dir * FMath::FRandRange(-0.6f, 0.6f)).GetSafeNormal();
		P.Pos = Pos;
		P.Vel = V * Speed * FMath::FRandRange(0.4f, 1.1f);
		P.MaxLife = P.Life = FMath::FRandRange(0.25f, 0.5f);
		P.Size = FMath::FRandRange(0.6f, 1.2f);
	}
}

void ATopFx::Ripple(const FVector2D& Pos, float Radius, const FLinearColor& Color)
{
	if (Ripples.Num() == 0)
	{
		return;
	}
	FRipple& R = Ripples[NextRipple];
	NextRipple = (NextRipple + 1) % Ripples.Num();
	R.Pos = Pos;
	R.Radius = Radius;
	R.Life = RippleTime;
	R.Color = Color;
}

void ATopFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (int32 i = 0; i < Particles.Num() && i < Sprites.Num(); ++i)
	{
		FParticle& P = Particles[i];
		UFlatSpriteComponent* S = Sprites[i];
		if (P.Life <= 0.f)
		{
			if (S->IsVisible())
			{
				S->SetVisibility(false);
			}
			continue;
		}
		P.Life -= DeltaSeconds;
		P.Vel *= FMath::Exp(-6.f * DeltaSeconds);
		P.Pos += P.Vel * DeltaSeconds;
		const float K = FMath::Clamp(P.Life / P.MaxLife, 0.f, 1.f);
		S->SetVisibility(true);
		S->SetWorldLocation(Clay2D::To3D(P.Pos));
		S->SetRelativeScale3D(FVector(P.Size * (0.4f + 0.6f * K)));
		S->SetTint(FLinearColor(1.f, 1.f, 1.f, K));
	}
	for (int32 i = 0; i < Ripples.Num() && i < RippleSprites.Num(); ++i)
	{
		FRipple& R = Ripples[i];
		UFlatSpriteComponent* S = RippleSprites[i];
		if (R.Life <= 0.f)
		{
			if (S->IsVisible())
			{
				S->SetVisibility(false);
			}
			continue;
		}
		R.Life -= DeltaSeconds;
		const float K = 1.f - FMath::Clamp(R.Life / RippleTime, 0.f, 1.f);
		S->SetVisibility(true);
		S->SetWorldLocation(Clay2D::To3D(R.Pos));
		S->SetRelativeScale3D(FVector(FMath::Lerp(0.3f, 1.f, 1.f - FMath::Square(1.f - K)) * R.Radius / RippleArtRadius));
		S->SetTint(FLinearColor(R.Color.R, R.Color.G, R.Color.B, R.Color.A * (1.f - K)));
	}
}
