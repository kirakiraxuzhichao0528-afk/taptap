#include "Greybox/Level7Actors.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayLevelArt.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Greybox/ClayAudio.h"

DEFINE_LOG_CATEGORY_STATIC(LogLevel7, Log, All);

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

	AClayPlayer* FirstPlayer(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AClayPlayer>(PC->GetPawn()) : nullptr;
	}

	/** 一排银色尖刺（没有美术图，决策 K6 / K12）：原点在底边中心，每根宽 Tooth */
	FGreyArt SpikeArt(const UObject* Ctx, float W, float H)
	{
		const float Tooth = 28.f;
		return Paint(Ctx, FString::Printf(TEXT("l7_spikes_%d_%d"), (int32)W, (int32)H), W, H, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
		{
			const int32 N = FMath::Max(1, FMath::RoundToInt(W / Tooth));
			const float Step = W / N;
			auto Sdf = [&](const FVector2f& P)
			{
				const float I = FMath::Clamp(FMath::FloorToFloat(P.X / Step), 0.f, (float)N - 1.f);
				const float Cx = (I + 0.5f) * Step;
				const TArray<FVector2f> Tri = { FVector2f(Cx - Step * 0.5f + 1.f, 1.f), FVector2f(Cx + Step * 0.5f - 1.f, 1.f), FVector2f(Cx, H - 1.f) };
				return ArtSdf::Polygon(P, Tri);
			};
			C.FillFn(Sdf, [&](const FVector2f& P)
			{
				// 左亮右暗，看得出是尖的
				const float I = FMath::FloorToFloat(P.X / Step);
				const float U = (P.X - I * Step) / Step;
				return U < 0.5f ? Hex(0xE4E9EE) : Hex(0x9AA4AE);
			});
			C.Stroke(Sdf, Hex(0x56606A), 1.5f);
		});
	}

	/** 顶上按钮的底板：深灰色的金属板，原点在底边中心 */
	FGreyArt PlateArt(const UObject* Ctx, float W, float H)
	{
		return Paint(Ctx, FString::Printf(TEXT("l7_plate_%d_%d"), (int32)W, (int32)H), W, H, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
		{
			auto Sdf = [&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 1.f, H * 0.5f - 1.f), 4.f); };
			C.Shape(Sdf, Hex(0x8C96A0), Hex(0x4A535C), 2.f);
		});
	}

	/** 纯白小方块，用 SetTint 上色（玻璃管的底和管壁） */
	FGreyArt WhiteArt(const UObject* Ctx)
	{
		return Paint(Ctx, TEXT("l7_white"), 8.f, 8.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Paint([&](const FVector2f&) { return FLinearColor::White; });
		});
	}

	bool ReadRects(const FJsonObject& Json, const TCHAR* Key, TArray<FBox2D>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Json.TryGetArrayField(Key, Arr))
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TArray<TSharedPtr<FJsonValue>>* R = nullptr;
			if (V->TryGetArray(R) && R->Num() == 4)
			{
				const FVector2D A((*R)[0]->AsNumber(), (*R)[1]->AsNumber());
				const FVector2D B((*R)[2]->AsNumber(), (*R)[3]->AsNumber());
				Out.Add(FBox2D(FVector2D(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y)), FVector2D(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y))));
			}
		}
		return true;
	}
}

// ============================================================================
// ASpikes
// ============================================================================

ASpikes::ASpikes()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Sprite = CreateSprite(TEXT("Sprite"), Root);
}

void ASpikes::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	X0 = Num(Json, TEXT("x0"), 0.0);
	X1 = Num(Json, TEXT("x1"), 100.0);
	Bottom = Num(Json, TEXT("z"), FClayTuning::Get().FloorZ);
	Height = Num(Json, TEXT("h"), 46.0);
	SetActorLocation(FVector((X0 + X1) * 0.5f, 0.0, Bottom));
	if (GreyArt::HasManifestArt(this, TEXT("L1.Urchin")))
	{
		// 美术的海胆（决策 L26）：随机转一下、大小不一，前后两排挤在一起堆成一片尖刺
		Sprite->SetVisibility(false);
		const FGreyArt Urchin = GreyArt::FromManifest(this, TEXT("L1.Urchin"), [this] { return SpikeArt(this, 60.f, 46.f); });
		// 效果图里是几个大海胆挤在一起：一半埋在沙里，刺尖大约比碰撞区高出一半
		const float Base = Height * 3.4f;
		const float Step = Base * 0.68f;
		const int32 N = FMath::Max(1, FMath::CeilToInt((X1 - X0) / Step));
		FRandomStream Rng(FMath::RoundToInt(X0));
		for (int32 Row = 0; Row < 2; ++Row)
		{
			for (int32 i = 0; i <= N; ++i)
			{
				const float S = Base * Rng.FRandRange(0.82f, 1.1f) * (Row == 0 ? 0.75f : 1.f);
				const float X = -(X1 - X0) * 0.5f + (i + (Row == 0 ? 0.5f : 0.f)) * (X1 - X0) / N + Rng.FRandRange(-Step, Step) * 0.25f;
				UFlatSpriteComponent* U = AddRuntimeSprite(RootComponent);
				U->SetArt(Urchin, FVector2D(S, S * Urchin.Size.Y / FMath::Max(Urchin.Size.X, 1.f)));
				U->SetRelativeLocation(FVector(X, Row == 0 ? 6.0 : 12.0, S * (Row == 0 ? 0.22f : 0.1f)));
				U->SetRelativeRotation(Clay2D::AngleToRot(Rng.FRandRange(0.f, 360.f)));
				U->SetLayer(ClayLayer::Prop + 2 + Row);
				if (Row == 0)
				{
					U->SetTint(FLinearColor(0.78f, 0.78f, 0.86f, 1.f)); // 后排暗一点
				}
			}
		}
	}
	else
	{
		Sprite->SetArt(SpikeArt(this, X1 - X0, Height));
		Sprite->SetRelativeLocation(FVector(0.0, 10.0, 0.0));
		Sprite->SetLayer(ClayLayer::Prop + 2);
	}
	LabelOffsetZ = -16.f;
}

void ASpikes::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AClayPlayer* P = FirstPlayer(GetWorld());
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!P || !GM || GM->bComplete)
	{
		return;
	}
	float R = 0.f, HalfH = 0.f;
	P->GetCapsuleComponent()->GetScaledCapsuleSize(R, HalfH);
	const FVector L = P->GetActorLocation();
	const float Feet = L.Z - HalfH;
	// 脚底碰到尖刺的上半部分（比尖刺顶稍低一点才算，擦边跳过去不算）
	if (L.X + R * 0.6f > X0 && L.X - R * 0.6f < X1 && Feet < Bottom + Height * 0.7f)
	{
		++HitCount;
		UE_LOG(LogLevel7, Display, TEXT("[Spikes] 碰到尖刺（第 %d 次，x=%.0f），回到出生点"), HitCount, L.X);
		GM->SendPlayerTo(P, GM->GetSpawnPoint());
		GM->PlayFailSfx();
		GM->ShowMessage(TEXT("碰到尖刺了，回到出生点（粘土都收回来了）"), 2.5f);
	}
}

// ============================================================================
// ACeilingButton
// ============================================================================

ACeilingButton::ACeilingButton()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetupAttachment(Root);
	ClayCollision::MakeSolid(Box, ClayTags::Sticky);
	PlateSprite = CreateSprite(TEXT("PlateSprite"), Root);
	ButtonSprite = CreateSprite(TEXT("ButtonSprite"), Root);
}

void ACeilingButton::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	const bool bArt = GreyArt::HasManifestArt(this, TEXT("L1.Button"));
	const FVector2D ArtSize = FClayLevelArt::Size(TEXT("Button"), FVector2D(110.0, 30.0));
	Width = Num(Json, TEXT("w"), bArt ? ArtSize.X : 110.0);
	Height = bArt ? ArtSize.Y : 30.0;
	BottomZ = Num(Json, TEXT("z"), T.LevelHeight - 60.0);
	Delay = Num(Json, TEXT("delay"), 0.8);
	RingLabel = TEXT("圆环2");
	Json.TryGetStringField(TEXT("ringLabel"), RingLabel);

	// 原点 = 按钮朝下那一面的中心；上面是一直连到可玩区顶的底板，按钮倒挂在底板下面
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, BottomZ));
	const float PlateH = FMath::Max(T.LevelHeight + 30.f - (BottomZ + Height), 12.f);
	Box->SetBoxExtent(FVector(Width * 0.5f + 10.f, 60.0, (Height + PlateH) * 0.5f));
	Box->SetRelativeLocation(FVector(0.0, 0.0, (Height + PlateH) * 0.5f));
	PlateSprite->SetArt(PlateArt(this, Width + 20.f, PlateH));
	PlateSprite->SetRelativeLocation(FVector(0.0, -20.0, Height));
	PlateSprite->SetLayer(ClayLayer::Prop);
	ButtonSprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Button"), [this] { return GreyArt::PumpPad(this, Width); }), FVector2D(Width, Height));
	// 黄色按钮图倒过来挂：转 180°，压下时往上缩
	ButtonSprite->SetRelativeRotation(Clay2D::AngleToRot(180.f));
	ButtonSprite->SetRelativeLocation(FVector(0.0, -10.0, Height * 0.5f));
	ButtonSprite->SetLayer(ClayLayer::Prop + 1);
	LabelOffsetZ = -90.f;
}

void ACeilingButton::BeginPlay()
{
	Super::BeginPlay();
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!GM)
	{
		return;
	}
	const float Ro = FClayTuning::Get().RingOuter;
	if (ARing* R = GM->SpawnRing(FVector2D(GetActorLocation().X, BottomZ - Ro - 2.f), RingLabel))
	{
		R->SetHeld(true);
		R->bRehangAtHome = true;
		Ring = R;
	}
}

bool ACeilingButton::IsRingHanging() const
{
	const ARing* R = Ring.Get();
	return R && R->IsHeld();
}

void ACeilingButton::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Cooldown = FMath::Max(0.f, Cooldown - DeltaSeconds);
	bool bPressedNow = false;
	if (const AClayPlayer* P = FirstPlayer(GetWorld()))
	{
		float R = 0.f, HalfH = 0.f;
		P->GetCapsuleComponent()->GetScaledCapsuleSize(R, HalfH);
		const FVector L = P->GetActorLocation();
		const float Head = L.Z + HalfH;
		// 头顶碰到按钮朝下的那一面（往上跳的时候）
		bPressedNow = FMath::Abs(L.X - GetActorLocation().X) < Width * 0.5f + R * 0.5f && Head > BottomZ - 8.f && Head < BottomZ + 12.f;
	}
	if (bPressedNow && Cooldown <= 0.f)
	{
		Cooldown = 0.6f;
		PressBlend = 1.f;
		++PressCount;
		ClayAudio::Play(this, TEXT("Ring.ButtonDown"));
		if (IsRingHanging() && ReleaseTimer < 0.f)
		{
			ReleaseTimer = Delay;
			UE_LOG(LogLevel7, Display, TEXT("[Button] 顶到按钮，%.1f 秒后圆环掉下去"), Delay);
			if (AClayGameMode* GM = AClayGameMode::Get(this))
			{
				GM->ShowMessage(TEXT("顶到按钮了！圆环晃了一下……"), 1.5f);
			}
		}
	}
	if (ReleaseTimer >= 0.f)
	{
		ReleaseTimer -= DeltaSeconds;
		if (ARing* R = Ring.Get(); R && ReleaseTimer < 0.f)
		{
			R->SetHeld(false);
			UE_LOG(LogLevel7, Display, TEXT("[Button] 圆环从 x=%.0f 掉下去"), R->GetActorLocation().X);
		}
		else if (ARing* Hanging = Ring.Get())
		{
			// 快掉下去前晃一晃
			const float Shake = FMath::Sin(ReleaseTimer * 40.f) * 3.f;
			Hanging->SetActorLocation(FVector(GetActorLocation().X + Shake, 0.0, BottomZ - FClayTuning::Get().RingOuter - 2.f), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	// 按下：按钮往上缩一下
	PressBlend = FMath::FInterpConstantTo(PressBlend, 0.f, DeltaSeconds, 4.f);
	ButtonSprite->SetSize(FVector2D(Width, Height * (1.f - 0.3f * PressBlend)));
	ButtonSprite->SetRelativeLocation(FVector(0.0, -10.0, Height * (1.f - 0.5f * (1.f - 0.3f * PressBlend))));
}

// ============================================================================
// AGlassTube
// ============================================================================

AGlassTube::AGlassTube()
{
	PrimaryActorTick.bCanEverTick = true;
	CreateRoot();
}

void AGlassTube::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AClayPlayer* P = FirstPlayer(GetWorld());
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!P || !GM || Rooms.Num() == 0)
	{
		return;
	}
	// 从出口那头出来（刚才还在管子里、现在出来了、在出口外面）：放出去的粘土全部飞回来（决策 K19）
	const FVector2D Pos = Clay2D::To2D(P->GetActorLocation());
	const bool bInside = Contains(Pos);
	const FBox2D& Last = Rooms.Last();
	if (bWasInside && !bInside && Pos.X >= Last.Max.X - 4.f && Pos.Y > Last.Min.Y - 40.f && Pos.Y < Last.Max.Y + 160.f)
	{
		const int32 N = GM->RecallAllPieces(P);
		UE_LOG(LogLevel7, Display, TEXT("[Tube] 从玻璃管出口出来，收回 %d 块粘土"), N);
		if (N > 0)
		{
			GM->ShowMessage(TEXT("钻出玻璃管了！放出去的粘土都飞回来了"), 2.5f);
		}
	}
	bWasInside = bInside;
}

void AGlassTube::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	ReadRects(Json, TEXT("rooms"), Rooms);
	ReadRects(Json, TEXT("walls"), Walls);
	Outer = Num(Json, TEXT("outer"), 144.0);
	const TArray<TSharedPtr<FJsonValue>>* Pts = nullptr;
	if (Json.TryGetArrayField(TEXT("path"), Pts))
	{
		for (const TSharedPtr<FJsonValue>& V : *Pts)
		{
			const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
			if (V->TryGetArray(P) && P->Num() == 2)
			{
				Path.Add(FVector2D((*P)[0]->AsNumber(), (*P)[1]->AsNumber()));
			}
		}
	}
	SetActorLocation(FVector::ZeroVector);
	LabelOffsetZ = 0.f;
}

void AGlassTube::BeginPlay()
{
	Super::BeginPlay();
	const FGreyArt White = WhiteArt(this);
	const bool bArt = BuildArt();
	// 没有美术图：管子里面画很淡的青色，画在角色后面
	for (const FBox2D& R : Rooms)
	{
		if (bArt)
		{
			break;
		}
		UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
		S->SetArt(White, R.GetSize());
		S->SetRelativeLocation(FVector(R.GetCenter().X, -90.0, R.GetCenter().Y));
		S->SetTint(FLinearColor(0.55f, 0.95f, 1.f, 1.f));
		S->SetOpacity(0.28f);
		S->SetLayer(ClayLayer::BackProp + 2);
	}
	// 管壁：实体 + 半透明的青色玻璃（画在角色前面，看得出人在管子里）
	for (const FBox2D& W : Walls)
	{
		UBoxComponent* B = NewObject<UBoxComponent>(this);
		B->SetupAttachment(RootComponent);
		B->RegisterComponent();
		AddInstanceComponent(B);
		ClayCollision::MakeSolid(B, ClayTags::Sticky);
		B->SetBoxExtent(FVector(W.GetExtent().X, 60.0, W.GetExtent().Y));
		B->SetRelativeLocation(FVector(W.GetCenter().X, 0.0, W.GetCenter().Y));
		if (bArt)
		{
			continue;
		}
		UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
		S->SetArt(White, W.GetSize());
		S->SetRelativeLocation(FVector(W.GetCenter().X, 40.0, W.GetCenter().Y));
		S->SetTint(FLinearColor(0.45f, 0.9f, 1.f, 1.f));
		S->SetOpacity(0.55f);
		S->SetLayer(ClayLayer::FrontProp - 3);
	}
	UE_LOG(LogLevel7, Display, TEXT("玻璃管：%d 段空间，%d 块管壁"), Rooms.Num(), Walls.Num());
}

bool AGlassTube::BuildArt()
{
	if (Path.Num() < 2 || !GreyArt::HasManifestArt(this, TEXT("R3.TubeCorner")))
	{
		return false;
	}
	auto Art = [this](const TCHAR* Key) { return GreyArt::FromManifest(this, Key, [this] { return WhiteArt(this); }); };
	const FGreyArt Corner = Art(TEXT("R3.TubeCorner"));
	// 阴影翻转的弯头（Tools/prepare_tube_corners.py 生成，决策 T23）：[竖的那截翻][横的那截翻]
	const bool bRevArt = GreyArt::HasManifestArt(this, TEXT("R3.TubeCornerRevHV"));
	const FGreyArt CornerArt[2][2] = {
		{ Corner, bRevArt ? Art(TEXT("R3.TubeCornerRevH")) : Corner },
		{ bRevArt ? Art(TEXT("R3.TubeCornerRevV")) : Corner, bRevArt ? Art(TEXT("R3.TubeCornerRevHV")) : Corner } };
	const FGreyArt CollarV = Art(TEXT("R3.CollarV"));
	const FGreyArt CollarH = Art(TEXT("R3.CollarH"));
	// 美术图里管子的外径是 132；弯头图 236 x 247，两条管子中线的交点在图里 (170, 66)（左上为原点）。
	// 弯头本身连着「左」和「下」：往左那截画到第 1 列（长 169），往下那截画到第 242 行（长 176，再往下是空的）
	const float S = Outer / 132.f;
	const float ArmH = 169.f * S;
	const float ArmV = 176.f * S;
	const FVector2D TexSize = Corner.Size;
	// 直管不用单独的直管图，用弯头那两截末端的一条切片拉长：截面上的高光 / 阴影和弯头接得上（决策 T23）
	const FVector2D SliceHMin(2.0 / TexSize.X, 0.0), SliceHMax(7.0 / TexSize.X, 132.0 / TexSize.Y);
	const FVector2D SliceVMin(104.0 / TexSize.X, 230.0 / TexSize.Y), SliceVMax(234.0 / TexSize.X, 240.0 / TexSize.Y);
	const float SliceVWidth = 130.f * S;
	const int32 N = Path.Num();
	auto Dir = [&](int32 From, int32 To) { return (Path[To] - Path[From]).GetSafeNormal(); };
	auto Add = [&](const FGreyArt& A, const FVector2D& Size, const FVector2D& Center, float Rot, bool bFlip, int32 Layer)
	{
		UFlatSpriteComponent* Sp = AddRuntimeSprite(RootComponent);
		Sp->SetArt(A, Size);
		Sp->SetRelativeLocation(FVector(Center.X, 40.0, Center.Y));
		Sp->SetRelativeRotation(Clay2D::AngleToRot(Rot));
		Sp->SetFlipX(bFlip);
		Sp->SetLayer(Layer);
		// 玻璃管要看得清里面的角色（10-19 试玩反馈，决策 T36）：管身半透明，塑料环稍微实一点
		Sp->SetOpacity(Layer == ClayLayer::FrontProp - 2 ? 0.8f : 0.5f);
		return Sp;
	};
	// 接口处的塑料环（横的管子用竖着的环），盖住直管和弯头的接缝
	auto AddCollar = [&](const FVector2D& At, bool bHorizontalTube)
	{
		const FGreyArt& Collar = bHorizontalTube ? CollarV : CollarH;
		const FVector2D Size = bHorizontalTube ? FVector2D(Collar.Size.X * Outer / 144.f, Outer) : FVector2D(Outer, Collar.Size.Y * Outer / 144.f);
		Add(Collar, Size, At, 0.f, false, ClayLayer::FrontProp - 2);
	};
	// 每个拐弯：弯头的两截分别朝「上一个点」和「下一个点」。记下翻转，直管照着翻：
	// 横管截面只受「上下翻」影响（竖的那截朝上），竖管截面只受「左右翻」影响（横的那截朝右）
	TArray<bool> CornerUp, CornerRight;
	CornerUp.Init(false, N);
	CornerRight.Init(false, N);
	// 每个弯头两截实际画多长：两个弯头挨得近时各占一半，不叠在一起（叠起来半透明会变成一块白）
	auto SegLen = [&](int32 i) { return (float)FVector2D::Distance(Path[i], Path[i + 1]); };
	auto ArmLen = [&](int32 k, int32 Seg, float Full)
	{
		const bool bOtherCorner = Seg == k ? k + 2 < N : Seg > 0;
		return FMath::Min(Full, bOtherCorner ? SegLen(Seg) * 0.5f + 1.f : SegLen(Seg));
	};
	TArray<float> ArmAt[2]; // [0] = 横的那截，[1] = 竖的那截
	ArmAt[0].Init(ArmH, N);
	ArmAt[1].Init(ArmV, N);
	for (int32 k = 1; k + 1 < N; ++k)
	{
		const FVector2D A = -Dir(k - 1, k); // 往回（上一个点）的方向
		const FVector2D B = Dir(k, k + 1);  // 往前（下一个点）的方向
		const FVector2D Hor = FMath::Abs(A.X) > 0.5 ? A : B;
		const FVector2D Ver = FMath::Abs(A.X) > 0.5 ? B : A;
		const bool bRight = Hor.X > 0.0; // 横的那截朝右（图里朝左）→ 左右翻
		const bool bUp = Ver.Y > 0.0;    // 竖的那截朝上（图里朝下）→ 上下翻 = 转 180° 再左右翻
		CornerUp[k] = bUp;
		CornerRight[k] = bRight;
		const float Sx = bRight ? -1.f : 1.f;
		const float Sy = bUp ? -1.f : 1.f;
		// 两截按相邻那段的长度裁短（图里：横的那截从第 170 - 长度 列开始，竖的那截到第 66 + 长度 行为止）
		const bool bPrevH = FMath::Abs(A.X) > 0.5;
		const float LenH = ArmLen(k, bPrevH ? k - 1 : k, ArmH);
		const float LenV = ArmLen(k, bPrevH ? k : k - 1, ArmV);
		ArmAt[0][k] = LenH;
		ArmAt[1][k] = LenV;
		const float U0 = 170.f - LenH / S, V1 = FMath::Min(66.f + LenV / S, (float)TexSize.Y);
		const FVector2D ImgCenter((U0 + TexSize.X) * 0.5, V1 * 0.5);
		// 图中心相对中线交点的位置（图里 y 朝下）× 翻转
		const FVector2D Center = Path[k] + FVector2D((ImgCenter.X - 170.0) * Sx, -(ImgCenter.Y - 66.0) * Sy) * S;
		// 翻过来用的弯头，管子截面的明暗也跟着翻了：换成预先翻好阴影的那张，翻回来以后所有管子的明暗朝向都一样，和直管接得上
		const FGreyArt& Elbow = CornerArt[bRight ? 1 : 0][bUp ? 1 : 0];
		UFlatSpriteComponent* Sp = Add(Elbow, FVector2D(TexSize.X - U0, V1) * S, Center, bUp ? 180.f : 0.f, bUp ? !bRight : bRight, ClayLayer::FrontProp - 3);
		Sp->SetUVRect(FVector2D(U0 / TexSize.X, 0.0), FVector2D(1.0, V1 / TexSize.Y));
	}
	// 直管：从上一个弯头的边到下一个弯头的边（两头是管口时到端点）
	for (int32 k = 0; k + 1 < N; ++k)
	{
		const FVector2D A = Path[k], B = Path[k + 1];
		const bool bH = FMath::Abs(B.X - A.X) > FMath::Abs(B.Y - A.Y);
		const bool bCornerA = k > 0, bCornerB = k + 2 < N;
		const FVector2D D = (B - A).GetSafeNormal();
		// 往弯头里多盖 1，接缝不露底
		const FVector2D P0 = A + D * (bCornerA ? ArmAt[bH ? 0 : 1][k] - 1.f : 0.f), P1 = B - D * (bCornerB ? ArmAt[bH ? 0 : 1][k + 1] - 1.f : 0.f);
		if (FVector2D::DotProduct(P1 - P0, D) <= 4.0)
		{
			// 两个弯头直接接上：接口套一个环
			if (bCornerA && bCornerB)
			{
				AddCollar((P0 + P1) * 0.5, bH);
			}
			continue;
		}
		// 两头弯头的翻转（截面朝向）；没有弯头的一头跟另一头一样
		// 有阴影翻转的弯头时，所有直管都按原图方向画；没有时照前一个弯头翻，另一头的接缝被环盖住
		auto Key = [&](int32 i) { return bH ? CornerUp[i] : CornerRight[i]; };
		const bool bKey = bRevArt ? false : (bCornerA ? Key(k) : (bCornerB ? Key(k + 1) : false));
		const float Len = (float)FVector2D::Distance(P0, P1);
		UFlatSpriteComponent* Sp = bH
			? Add(Corner, FVector2D(Len, Outer), (P0 + P1) * 0.5, bKey ? 180.f : 0.f, false, ClayLayer::FrontProp - 3)
			: Add(Corner, FVector2D(SliceVWidth, Len), (P0 + P1) * 0.5, 0.f, bKey, ClayLayer::FrontProp - 3);
		Sp->SetUVRect(bH ? SliceHMin : SliceVMin, bH ? SliceHMax : SliceVMax);
		if (bCornerA)
		{
			AddCollar(P0, bH);
		}
		if (bCornerB)
		{
			AddCollar(P1, bH);
		}
	}
	// 两个管口也套环
	AddCollar(Path[0], FMath::Abs(Path[1].X - Path[0].X) > FMath::Abs(Path[1].Y - Path[0].Y));
	AddCollar(Path[N - 1], FMath::Abs(Path[N - 2].X - Path[N - 1].X) > FMath::Abs(Path[N - 2].Y - Path[N - 1].Y));
	return true;
}

bool AGlassTube::Contains(const FVector2D& P) const
{
	for (const FBox2D& R : Rooms)
	{
		if (R.IsInside(P))
		{
			return true;
		}
	}
	return false;
}
