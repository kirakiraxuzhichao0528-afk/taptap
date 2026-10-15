#include "Top/TopActor.h"
#include "Top/TopArt.h"
#include "Top/TopTuning.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/ClayTuning.h"

namespace
{
	// 渲染层级（半透明排序）
	constexpr int32 LayerShadow = -10;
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
	ShadowSprite = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Shadow"));
	ShadowSprite->SetupAttachment(Root);
	BodySprite = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Body"));
	BodySprite->SetupAttachment(Root);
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
	MaxSpin = T.MaxSpin * (Loadout.Is5(ETopPart::Sharp) ? 1.2f : 1.f);
	Spin = FMath::Min(Spin, SpinCap());
	// 攻击环的颜色画在陀螺外圈上，装了什么一眼看得出
	const int8 RingPart = Loadout.Part[(int32)ETopSlot::Ring];
	RingColor = RingPart >= 0 ? TopParts::Color((ETopPart)RingPart) : FLinearColor::Transparent;
	RefreshArt();
}

void ATop::RefreshArt()
{
	const int32 Boost = IsPlayer() ? PlayerBoost : 0;
	ShadowSprite->SetArt(TopArt::Shadow(this, Radius));
	ShadowSprite->SetLayer(LayerShadow);
	BodySprite->SetArt(TopArt::Body(this, Radius, Color, RingColor));
	BodySprite->SetLayer(LayerBody + Boost);
	OutlineSprite->SetArt(TopArt::Outline(this, Radius));
	OutlineSprite->SetLayer(LayerOutline + Boost);
	OutlineSprite->SetVisibility(false);
	ShieldSprite->SetArt(TopArt::Outline(this, Radius + 8.f));
	ShieldSprite->SetLayer(LayerShield + Boost);
	ShieldSprite->SetTint(FLinearColor(0.5f, 0.85f, 1.f, 0.85f));
	ShieldSprite->SetVisibility(false);
	ArtRadius = Radius;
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

	FVector2D Offset = FVector2D::ZeroVector;
	FVector2D Scale(1.0, 1.0);
	float Opacity = 1.f;
	if (!bToppled)
	{
		// 顺时针转；转速越低转得越慢、晃得越厉害（进动）
		Angle -= T.SpinVisualRate * FMath::Max(Frac, 0.08f) * DeltaSeconds;
		const float Low = FMath::Clamp(1.f - Frac / FMath::Max(T.LowSpinFrac, 0.01f), 0.f, 1.f);
		WobblePhase += DeltaSeconds * FMath::Lerp(14.f, 6.f, Low);
		const float Wobble = T.WobbleAmount * Radius * Low * Low;
		Offset = FVector2D(FMath::Cos(WobblePhase), FMath::Sin(WobblePhase)) * Wobble;
		// 追击型蓄力：原地发抖
		if (WindUp > 0.f)
		{
			Offset += FVector2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * FMath::Max(3.f, Radius * 0.06f);
		}
	}
	else
	{
		// 倒下：歪成椭圆、慢慢停转、变暗，木桩陀螺随后淡出
		ToppleTimer += DeltaSeconds;
		const float K = FMath::Clamp(ToppleTimer / FMath::Max(T.ToppleTime, 0.01f), 0.f, 1.f);
		const float Ease = 1.f - FMath::Square(1.f - K);
		Angle -= T.SpinVisualRate * 0.15f * (1.f - Ease) * DeltaSeconds;
		Scale = FVector2D(1.0 + 0.12 * Ease, 1.0 - 0.45 * Ease);
		Offset = FVector2D(0.0, -Radius * 0.15f * Ease);
		if (!IsPlayer() && RespawnTimer < 0.6f)
		{
			Opacity = FMath::Clamp(RespawnTimer / 0.6f, 0.f, 1.f);
		}
	}

	SetActorLocation(Clay2D::To3D(Pos));
	BodySprite->SetRelativeLocation(Clay2D::To3D(Offset));
	BodySprite->SetRelativeRotation(Clay2D::AngleToRot(Angle));
	// 被撞时弹一下（顶点色不能超过 1，闪白做不了，用缩放代替）
	const float Pop = 1.f + 0.1f * HitFlash;
	BodySprite->SetRelativeScale3D(FVector(Scale.X * Pop, 1.0, Scale.Y * Pop));
	ShadowSprite->SetRelativeLocation(Clay2D::To3D(FVector2D(Radius * 0.12f, -Radius * 0.18f)));

	const float Dim = bToppled ? 0.6f : 1.f;
	BodySprite->SetTint(FLinearColor(Dim, Dim, Dim, Opacity));
	ShadowSprite->SetOpacity(Opacity);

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
