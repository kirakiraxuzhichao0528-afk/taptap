#include "Greybox/Level6Actors.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayLevelArt.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Greybox/ClayAudio.h"
#include "Greybox/ClayVfx.h"

DEFINE_LOG_CATEGORY_STATIC(LogLevel6, Log, All);

namespace
{
	FLinearColor Hex(uint32 RGB, float A = 1.f)
	{
		return FLinearColor(((RGB >> 16) & 255) / 255.f, ((RGB >> 8) & 255) / 255.f, (RGB & 255) / 255.f, A);
	}

	FGreyArt Paint(const UObject* Ctx, const FString& Key, float W, float H, const FVector2D& Pivot, TFunctionRef<void(FArtCanvas&)> Painter)
	{
		FGreyArt Art;
		Art.Size = FVector2D(W, H);
		Art.Pivot = Pivot;
		if (UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(Ctx))
		{
			Art.Texture = Sub->GetOrPaint(Key, W, H, 1.f, Painter);
		}
		return Art;
	}

	bool ReadVec2(const FJsonObject& Json, const TCHAR* Key, FVector2D& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Json.TryGetArrayField(Key, Arr) && Arr->Num() == 2)
		{
			Out = FVector2D((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber());
			return true;
		}
		return false;
	}

	AClayPlayer* FirstPlayer(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AClayPlayer>(PC->GetPawn()) : nullptr;
	}

	/** 绿色管道（没有美术图，决策 K6）：管身 + 管口一圈厚边。原点在管口中心；bUp 时管身往下 */
	FGreyArt PipeArt(const UObject* Ctx, float W, float L, bool bUp)
	{
		const float Lip = 34.f;
		const float BodyW = W * 0.82f;
		const FString Key = FString::Printf(TEXT("l6_pipe_%d_%d_%d"), (int32)W, (int32)L, bUp ? 1 : 0);
		return Paint(Ctx, Key, W, L, FVector2D(0.5, bUp ? 1.0 : 0.0), [&](FArtCanvas& C)
		{
			// 画布 y 向上：管口在 bUp 时是顶边
			const float LipY = bUp ? L - Lip * 0.5f : Lip * 0.5f;
			const float BodyY = bUp ? (L - Lip) * 0.5f : Lip + (L - Lip) * 0.5f;
			auto Body = [&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, BodyY), FVector2f(BodyW * 0.5f, (L - Lip) * 0.5f + 2.f), 0.f); };
			auto LipSdf = [&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, LipY), FVector2f(W * 0.5f - 2.f, Lip * 0.5f - 1.f), 5.f); };
			auto Shade = [&](const FVector2f& P, float HalfW)
			{
				// 左亮右暗的圆柱光照
				const float U = FMath::Clamp((P.X - W * 0.5f) / HalfW, -1.f, 1.f);
				const float Light = 1.f - 0.45f * FMath::Square(U + 0.35f);
				const FLinearColor Base = Hex(0x3FAE49);
				return FLinearColor(Base.R * Light + 0.25f * FMath::Max(0.f, 0.3f - FMath::Abs(U + 0.45f)), Base.G * Light + 0.25f * FMath::Max(0.f, 0.3f - FMath::Abs(U + 0.45f)), Base.B * Light, 1.f);
			};
			C.FillFn(Body, [&](const FVector2f& P) { return Shade(P, BodyW * 0.5f); });
			C.Stroke(Body, Hex(0x1E5A25), 3.f);
			C.FillFn(LipSdf, [&](const FVector2f& P) { return Shade(P, W * 0.5f); });
			C.Stroke(LipSdf, Hex(0x1E5A25), 3.5f);
			// 管口里面的黑洞
			const float HoleY = bUp ? L - 7.f : 7.f;
			C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, FVector2f(W * 0.5f, HoleY), FVector2f(W * 0.36f, 5.f)); }, Hex(0x10301A, 0.9f));
		});
	}

	/** 小星星：金色五角星 */
	FGreyArt CoinArt(const UObject* Ctx, float R)
	{
		const float S = R * 2.f + 6.f;
		return Paint(Ctx, FString::Printf(TEXT("l6_coin_%d"), (int32)R), S, S, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			const TArray<FVector2f> Pts = ArtSdf::StarPoints(FVector2f(S * 0.5f, S * 0.5f), R, R * 0.48f, 5);
			auto Sdf = [&](const FVector2f& P) { return ArtSdf::Polygon(P, Pts) - 1.5f; };
			C.FillFn(Sdf, [&](const FVector2f& P)
			{
				const float K = FMath::Clamp((P.Y - S * 0.2f) / (S * 0.7f), 0.f, 1.f);
				return FMath::Lerp(Hex(0xF0A11E), Hex(0xFFE873), K);
			});
			C.Stroke(Sdf, Hex(0xB86A0C), 2.f);
		});
	}

	/** 收集时的闪光：一圈亮环 */
	FGreyArt FlashArt(const UObject* Ctx)
	{
		return Paint(Ctx, TEXT("l6_coin_flash"), 64.f, 64.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(32.f, 32.f), 28.f); }, Hex(0xFFF3B0), 4.f);
			const TArray<FVector2f> Pts = ArtSdf::StarPoints(FVector2f(32.f, 32.f), 20.f, 5.f, 4, 45.f);
			C.Fill([&](const FVector2f& P) { return ArtSdf::Polygon(P, Pts); }, Hex(0xFFFFFF, 0.9f));
		});
	}

	/** 纯色方块（水下的淡蓝） */
	FGreyArt SolidArt(const UObject* Ctx, const FString& Key, const FLinearColor& Color)
	{
		return Paint(Ctx, Key, 8.f, 8.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Paint([&](const FVector2f&) { return Color; });
		});
	}

	/** 水面的波浪线：一段可以首尾相接的波浪，原点在水位线（图的中线） */
	FGreyArt WaveArt(const UObject* Ctx, float W)
	{
		const float H = 26.f;
		return Paint(Ctx, FString::Printf(TEXT("l6_wave_%d"), (int32)W), W, H, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Paint([&](const FVector2f& P)
			{
				const float Y = H * 0.5f + 4.f * FMath::Sin(P.X / W * 2.f * PI * 4.f);
				const float D = FMath::Abs(P.Y - Y);
				const float Line = FMath::Clamp(2.2f - D, 0.f, 1.f);
				const float Glow = FMath::Clamp(1.f - D / 9.f, 0.f, 1.f) * 0.35f;
				return FLinearColor(0.78f, 0.97f, 1.f, FMath::Max(Line * 0.9f, Glow));
			});
		});
	}

	/** 平台按住时压着的东西：没在回收的粘土、角色 */
	void GatherWeights(UBoxComponent* Pad, TArray<TWeakObjectPtr<AActor>>& Out)
	{
		Out.Reset();
		TArray<AActor*> Overlaps;
		Pad->GetOverlappingActors(Overlaps);
		for (AActor* A : Overlaps)
		{
			const AClayPiece* Piece = Cast<AClayPiece>(A);
			if ((Piece && !Piece->IsRecalling()) || Cast<AClayPlayer>(A))
			{
				Out.Add(A);
			}
		}
	}
}

// ============================================================================
// ARingFeeder
// ============================================================================

ARingFeeder::ARingFeeder()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	USceneComponent* Root = CreateRoot();
	Base = CreateDefaultSubobject<UBoxComponent>(TEXT("Base"));
	Base->SetupAttachment(Root);
	ClayCollision::MakeSolid(Base, ClayTags::Sticky);
	PadTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("PadTrigger"));
	PadTrigger->SetupAttachment(Root);
	ClayCollision::MakeTrigger(PadTrigger);
	Arm = CreateDefaultSubobject<UBoxComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Root);
	ClayCollision::MakeSolid(Arm, ClayTags::Support);
	Arm->SetMobility(EComponentMobility::Movable);
	ButtonSprite = CreateSprite(TEXT("ButtonSprite"), Root);
	ArmSprite = CreateSprite(TEXT("ArmSprite"), Root);
}

void ARingFeeder::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const bool bArt = GreyArt::HasManifestArt(this, TEXT("L1.Button"));
	const FVector2D ArtSize = FClayLevelArt::Size(TEXT("Button"), FVector2D(110.0, 30.0));
	Width = Num(Json, TEXT("w"), bArt ? ArtSize.X : 110.0);
	Height = Num(Json, TEXT("h"), bArt ? ArtSize.Y : 30.0);
	MaxLength = Num(Json, TEXT("maxLength"), 600.0);
	Speed = FMath::Max(1.0, Num(Json, TEXT("speed"), 140.0));
	Thickness = Num(Json, TEXT("thickness"), 22.0);
	RingCount = (int32)Num(Json, TEXT("rings"), 2.0);
	RingLabel = TEXT("圆环");
	Json.TryGetStringField(TEXT("ringLabel"), RingLabel);
	ReadVec2(Json, TEXT("arm"), ArmStart);

	// 原点 = 按钮底边中心
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
	Base->SetBoxExtent(FVector(Width * 0.5f, 60.0, Height * 0.5f));
	Base->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f));
	PadTrigger->SetBoxExtent(FVector(Width * 0.5f - 6.f, 50.0, 12.0));
	PadTrigger->SetRelativeLocation(FVector(0.0, 0.0, Height + 10.f));
	ButtonSprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Button"), [this] { return GreyArt::PumpPad(this, Width); }), FVector2D(Width, Height));
	ButtonSprite->PlaceBottom(0.f, 0.f);
	ButtonSprite->SetLayer(ClayLayer::Prop);
	ArmSprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Platform"), [this] { return GreyArt::Platform(this, 200.f, 22.f); }), FVector2D(10.0, Thickness));
	ArmSprite->SetLayer(ClayLayer::Prop - 1);
	LabelOffsetZ = -16.f;
	SetArm(0.f);
}

void ARingFeeder::SetArm(float NewLength)
{
	Length = FMath::Clamp(NewLength, 0.f, MaxLength);
	const FVector Origin = GetActorLocation();
	const bool bShow = Length > 1.f;
	const FVector Center(ArmStart.X + Length * 0.5f - Origin.X, 0.0, ArmStart.Y - Thickness * 0.5f - Origin.Z);
	Arm->SetBoxExtent(FVector(FMath::Max(Length * 0.5f, 1.f), 60.0, Thickness * 0.5f));
	Arm->SetRelativeLocation(Center);
	Arm->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	ArmSprite->SetVisibility(bShow);
	ArmSprite->SetSize(FVector2D(FMath::Max(Length, 1.f), Thickness));
	ArmSprite->SetRelativeLocation(Center + FVector(0.0, -10.0, 0.0));
}

FVector2D ARingFeeder::RingPosAt(float AtLength) const
{
	// 圆环托在平台最前端；平台还很短时停在固定端上
	const float Ro = FClayTuning::Get().RingOuter;
	return FVector2D(ArmStart.X + FMath::Max(AtLength - Ro - 4.f, -Ro - 4.f), ArmStart.Y + Ro + 1.f);
}

bool ARingFeeder::GetHeldRingX(float& OutX) const
{
	if (const ARing* Ring = HeldRing.Get())
	{
		OutX = Ring->GetActorLocation().X;
		return true;
	}
	return false;
}

int32 ARingFeeder::GetDelivered() const
{
	int32 N = 0;
	for (const TWeakObjectPtr<ARing>& R : Spawned)
	{
		N += (R.IsValid() && R->GetState() == ARing::EState::OnStick) ? 1 : 0;
	}
	return N;
}

void ARingFeeder::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	GatherWeights(PadTrigger, Weights);
	const bool bNow = Weights.Num() > 0;
	AClayGameMode* GM = AClayGameMode::Get(this);

	if (bNow != bPressed)
	{
		ClayAudio::Play(this, bNow ? TEXT("Ring.ButtonDown") : TEXT("Ring.ButtonUp"));
	}
	if (bNow && !bPressed)
	{
		// 按下：平台从固定端开始伸出；还有圆环没送完就放一个新的上去
		Length = 0.f;
		Dir = 1.f;
		if (GM && GetDelivered() < RingCount)
		{
			for (const TWeakObjectPtr<ARing>& R : Spawned)
			{
				// 上一个没套中、已经停下来的圆环消失（还在往下掉的不动，说不定能套中）
				if (R.IsValid() && R->IsFree() && !R->IsHeld() && R->GetVelocity2D().Size() < 40.f)
				{
					R->Destroy();
				}
			}
			Spawned.RemoveAll([](const TWeakObjectPtr<ARing>& R) { return !R.IsValid(); });
			if (ARing* Ring = GM->SpawnRing(RingPosAt(0.f), RingLabel))
			{
				Ring->SetHeld(true);
				HeldRing = Ring;
				Spawned.Add(Ring);
				UE_LOG(LogLevel6, Display, TEXT("[Feeder] 按下：放上新的圆环（已套中 %d / %d）"), GetDelivered(), RingCount);
			}
		}
	}
	else if (!bNow && bPressed)
	{
		// 松开：平台立刻消失，圆环从当前位置掉下去
		if (ARing* Ring = HeldRing.Get())
		{
			UE_LOG(LogLevel6, Display, TEXT("[Feeder] 松开：圆环在 x=%.0f 掉下去"), Ring->GetActorLocation().X);
			Ring->SetHeld(false);
		}
		HeldRing = nullptr;
		Length = 0.f;
	}
	bPressed = bNow;

	if (bPressed)
	{
		float L = Length + Dir * Speed * DeltaSeconds;
		if (L >= MaxLength)
		{
			L = MaxLength;
			Dir = -1.f;
		}
		else if (L <= 0.f)
		{
			L = 0.f;
			Dir = 1.f;
		}
		SetArm(L);
		if (ARing* Ring = HeldRing.Get())
		{
			Ring->SetActorLocation(Clay2D::To3D(RingPosAt(Length)), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	else
	{
		SetArm(0.f);
	}

	// 按下：美术图整体压扁一点（底边不动）
	PressBlend = FMath::FInterpConstantTo(PressBlend, bPressed ? 1.f : 0.f, DeltaSeconds, 8.f);
	ButtonSprite->SetSize(FVector2D(Width, Height * (1.f - 0.18f * PressBlend)));
	ButtonSprite->PlaceBottom(0.f, 0.f);
}

// ============================================================================
// APipe
// ============================================================================

APipe::APipe()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	ClayCollision::MakeSolid(Body, ClayTags::Sticky);
	Sprite = CreateSprite(TEXT("Sprite"), Root);
}

void APipe::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	FString DirText = TEXT("up");
	Json.TryGetStringField(TEXT("dir"), DirText);
	bUp = DirText != TEXT("down");
	Json.TryGetStringField(TEXT("to"), TargetId);
	Width = Num(Json, TEXT("w"), 140.0);
	MinSplits = (int32)Num(Json, TEXT("minSplits"), 2.0);
	MouthZ = Num(Json, TEXT("z"), bUp ? 140.0 : T.LevelHeight - 140.0);
	// 原点 = 管口中心；朝上的管道立在地面上，朝下的挂在可玩区顶上
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, MouthZ));
	const float L = bUp ? MouthZ - T.FloorZ : T.LevelHeight + 30.f - MouthZ;
	Body->SetBoxExtent(FVector(Width * 0.5f, 60.0, L * 0.5f));
	Body->SetRelativeLocation(FVector(0.0, 0.0, bUp ? -L * 0.5f : L * 0.5f));
	Sprite->SetArt(PipeArt(this, Width, L, bUp));
	Sprite->SetRelativeLocation(FVector(0.0, -20.0, 0.0));
	Sprite->SetLayer(ClayLayer::Prop + 2);
	LabelOffsetZ = bUp ? 26.f : -26.f;
}

void APipe::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Cooldown = FMath::Max(0.f, Cooldown - DeltaSeconds);
	if (!bUp || Cooldown > 0.f)
	{
		return;
	}
	AClayPlayer* P = FirstPlayer(GetWorld());
	if (!P)
	{
		return;
	}
	// 站在管口上（或贴着管口往下）
	const FVector L = P->GetActorLocation();
	const float Half = P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Feet = L.Z - Half;
	const bool bOnMouth = FMath::Abs(L.X - GetActorLocation().X) < Width * 0.42f && Feet > MouthZ - 6.f && Feet < MouthZ + 30.f;
	if (!bOnMouth)
	{
		return;
	}
	if (P->Splits() >= MinSplits)
	{
		Travel(P);
	}
	else if (!bHintShown)
	{
		bHintShown = true;
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->ShowMessage(FString::Printf(TEXT("分裂出 %d 块粘土，变小了才能钻进管道"), MinSplits), 3.f);
		}
	}
}

void APipe::Travel(AClayPlayer* Player)
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	const APipe* Exit = GM ? Cast<APipe>(GM->FindActorById(TargetId)) : nullptr;
	if (!GM || !Exit)
	{
		UE_LOG(LogLevel6, Warning, TEXT("管道「%s」的出口 id=%s 不存在"), *Label, *TargetId);
		Cooldown = 2.f;
		return;
	}
	++TravelCount;
	Cooldown = 1.f;
	// 出口在下面：完整形态的脚底放在管口下方（吐出的粘土飞回来后变回完整形态，决策 K9）
	const FClayTuning& T = FClayTuning::Get();
	const float Feet = Exit->GetMouthZ() - T.BodyHeight(T.BodyMax) - 6.f;
	UE_LOG(LogLevel6, Display, TEXT("[Pipe] 钻进「%s」（分裂 %d 块），从「%s」出来"), *Label, Player->Splits(), *Exit->Label);
	GM->SendPlayerTo(Player, FVector2D(Exit->GetActorLocation().X, Feet));
	Player->LeaveWater();
	GM->ShowMessage(TEXT("从管道里钻出来了！"), 1.5f);
}

// ============================================================================
// ACoin
// ============================================================================

ACoin::ACoin()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Sprite = CreateSprite(TEXT("Sprite"), Root);
	Flash = CreateSprite(TEXT("Flash"), Root);
	LabelOffsetZ = -30.f;
}

void ACoin::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	Radius = Num(Json, TEXT("r"), 22.0);
	Setup(FVector2D(Num(Json, TEXT("x"), 0.0), Num(Json, TEXT("z"), 0.0)));
}

void ACoin::Setup(const FVector2D& Pos)
{
	Home = Pos;
	SetActorLocation(Clay2D::To3D(Pos));
	Sprite->SetArt(CoinArt(this, Radius));
	Sprite->SetLayer(ClayLayer::Prop + 3);
	Flash->SetArt(FlashArt(this));
	Flash->SetLayer(ClayLayer::Fx);
	Flash->SetOpacity(0.f);
	Time = FMath::Fmod((float)Pos.X * 0.013f, 6.28f); // 相位错开，一串星星此起彼伏
}

void ACoin::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	if (bCollected)
	{
		CollectTime += DeltaSeconds;
		const float A = FMath::Clamp(CollectTime / 0.35f, 0.f, 1.f);
		Flash->SetOpacity(1.f - A);
		Flash->SetSize(FVector2D(64.0, 64.0) * (0.6f + 0.9f * A));
		Sprite->SetOpacity(FMath::Max(0.f, 1.f - A * 3.f));
		if (A >= 1.f)
		{
			Destroy();
		}
		return;
	}
	// 上下浮动 + 左右「翻转」（宽度缩放）
	SetActorLocation(Clay2D::To3D(Home + FVector2D(0.0, 4.0 * FMath::Sin(Time * 2.2f))));
	Sprite->SetSize(FVector2D((Radius * 2.f + 6.f) * (0.55f + 0.45f * FMath::Abs(FMath::Cos(Time * 1.6f))), Radius * 2.f + 6.f));

	const AClayPlayer* P = FirstPlayer(GetWorld());
	if (!P)
	{
		return;
	}
	float R = 0.f, HalfH = 0.f;
	P->GetCapsuleComponent()->GetScaledCapsuleSize(R, HalfH);
	const FVector L = P->GetActorLocation();
	const FVector C = GetActorLocation();
	// 胶囊 vs 圆
	const float Dz = FMath::Max(0.f, FMath::Abs((float)(C.Z - L.Z)) - (HalfH - R));
	if (FVector2D((C.X - L.X), Dz).Size() < R + Radius)
	{
		Collect();
	}
}

void ACoin::Collect()
{
	bCollected = true;
	CollectTime = 0.f;
	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		GM->OnCoinCollected();
	}
	ClaySfx::PlayCoin(this);
	ClayVfx::SpawnAt(this, ClayVfx::EEffect::Collected, Clay2D::To2D(GetActorLocation()), 0.6f); // 小星星也爆一下（决策 V2）
}

// ============================================================================
// AWaterSurface
// ============================================================================

AWaterSurface::AWaterSurface()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Tint = CreateSprite(TEXT("Tint"), Root);
}

void AWaterSurface::BeginPlay()
{
	Super::BeginPlay();
	const FClayTuning& T = FClayTuning::Get();
	const float Depth = T.WaterLineZ - T.FloorZ;
	// 水下一层很淡的蓝色：盖在角色和物件前面（在水里的东西都稍微偏蓝）
	Tint->SetArt(SolidArt(this, TEXT("l6_water_tint"), FLinearColor(0.25f, 0.55f, 0.9f, 1.f)), FVector2D(T.LevelLength + 400.f, Depth + 60.f));
	Tint->SetRelativeLocation(FVector(T.LevelLength * 0.5f, 120.0, T.FloorZ - 60.f + (Depth + 60.f) * 0.5f));
	Tint->SetOpacity(0.12f);
	Tint->SetLayer(ClayLayer::FrontProp - 2);
	const float TileW = 512.f;
	const FGreyArt Wave = WaveArt(this, TileW);
	for (float X = -TileW; X < T.LevelLength + TileW; X += TileW)
	{
		UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
		S->SetArt(Wave);
		S->SetRelativeLocation(FVector(X + TileW * 0.5f, 130.0, T.WaterLineZ));
		S->SetLayer(ClayLayer::FrontProp - 1);
		Waves.Add(S);
	}
}

void AWaterSurface::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const FClayTuning& T = FClayTuning::Get();
	// 波浪慢慢往右流动
	const float Shift = FMath::Fmod(Time * 18.f, 128.f);
	for (int32 i = 0; i < Waves.Num(); ++i)
	{
		Waves[i]->SetRelativeLocation(FVector(-512.f + i * 512.f + 256.f + Shift, 130.0, T.WaterLineZ + 1.5f * FMath::Sin(Time * 1.4f)));
	}
}

// ============================================================================
// ClaySfx
// ============================================================================

void ClaySfx::PlayCoin(const UObject* WorldContext)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || !World->GetAudioDeviceRaw())
	{
		return;
	}
	// 两个音（E6 → B6）的短促「叮」：正弦 + 指数衰减，16 位单声道
	constexpr int32 Rate = 22050;
	static TArray<uint8> Pcm;
	if (Pcm.Num() == 0)
	{
		const int32 N = Rate * 22 / 100;
		Pcm.SetNumUninitialized(N * 2);
		int16* Out = reinterpret_cast<int16*>(Pcm.GetData());
		for (int32 i = 0; i < N; ++i)
		{
			const float T = (float)i / Rate;
			const float F = T < 0.06f ? 1318.5f : 1975.5f;
			const float Env = (T < 0.06f ? FMath::Exp(-T * 30.f) : FMath::Exp(-(T - 0.06f) * 18.f)) * FMath::Min(1.f, T * 400.f);
			const float S = FMath::Sin(2.f * PI * F * T) * 0.8f + FMath::Sin(4.f * PI * F * T) * 0.2f;
			Out[i] = (int16)FMath::Clamp(S * Env * 0.35f * 32767.f, -32767.f, 32767.f);
		}
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>();
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = 1;
	Wave->Duration = (float)Pcm.Num() / 2 / Rate;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(Pcm.GetData(), Pcm.Num());
	// 音量跟着系统设置的总音量 × 音效音量（决策 T34）
	UGameplayStatics::PlaySound2D(World, Wave, 0.7f * FClaySettings::Get().MasterVolume * FClaySettings::Get().SfxVolume);
}
