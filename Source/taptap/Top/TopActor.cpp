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
}

void ATop::Init(ETopKind InKind, float InRadius, const FLinearColor& InColor, const FVector2D& InPos)
{
	const FTopTuning& T = FTopTuning::Get();
	Kind = InKind;
	Radius = InRadius;
	Mass = T.MassForRadius(Radius);
	Color = InColor;
	Pos = Home = InPos;
	Vel = FVector2D::ZeroVector;
	Spin = T.MaxSpin;
	Angle = FMath::FRandRange(0.f, 360.f);
	WobblePhase = FMath::FRandRange(0.f, 6.28f);
	bToppled = false;

	const int32 Boost = IsPlayer() ? PlayerBoost : 0;
	ShadowSprite->SetArt(TopArt::Shadow(this, Radius));
	ShadowSprite->SetLayer(LayerShadow);
	BodySprite->SetArt(TopArt::Body(this, Radius, Color));
	BodySprite->SetLayer(LayerBody + Boost);
	OutlineSprite->SetArt(TopArt::Outline(this, Radius));
	OutlineSprite->SetLayer(LayerOutline + Boost);
	OutlineSprite->SetVisibility(false);
	SetActorLocation(Clay2D::To3D(Pos));
}

float ATop::SpinFrac() const
{
	return FMath::Clamp(Spin / FMath::Max(FTopTuning::Get().MaxSpin, 1.f), 0.f, 1.f);
}

float ATop::EffectiveMass() const
{
	return Mass * (bBrake && !bToppled ? FTopTuning::Get().BrakeMassMul : 1.f);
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
}

void ATop::Revive()
{
	Pos = Home;
	Vel = FVector2D::ZeroVector;
	Spin = FTopTuning::Get().MaxSpin;
	bToppled = false;
	ToppleTimer = 0.f;
	HitFlash = 0.f;
}

void ATop::UpdateVisual(float DeltaSeconds, float PlayerRadius, bool bShowCompare)
{
	const FTopTuning& T = FTopTuning::Get();
	const float Frac = SpinFrac();
	HitFlash = FMath::Max(0.f, HitFlash - DeltaSeconds * 4.f);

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
	const FVector2D BaseSize = BodySprite->GetSize();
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
		OutlineSprite->SetTint(C);
		OutlineSprite->SetRelativeLocation(Clay2D::To3D(Offset));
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
// ATopFx
// ============================================================================

namespace
{
	constexpr int32 SparkCount = 96;
	constexpr int32 LayerSpark = 50;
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
}
