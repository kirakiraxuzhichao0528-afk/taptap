#include "Greybox/Level2Actors.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/ClayLevelArt.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Greybox/ClayAudio.h"
#include "Greybox/ClayVfx.h"

// ============================================================================
// 灰盒素材（关卡2 专用；换皮时由美术图替换）
// ============================================================================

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

	/** 播放器：圆角机身 + 两个喇叭 + 中间的磁带窗 + 提手 */
	FGreyArt SpeakerArt(const UObject* Ctx, float W, float H, bool bRock)
	{
		return Paint(Ctx, FString::Printf(TEXT("l2_speaker_%d_%d_%d"), (int32)W, (int32)H, bRock ? 1 : 0), W, H, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			const FVector2f Ctr(W * 0.5f, H * 0.5f - 8.f);
			const FVector2f Half(W * 0.5f - 4.f, H * 0.5f - 20.f);
			auto Shell = [&](const FVector2f& P) { return ArtSdf::Box(P, Ctr, Half, 26.f); };
			C.Shape(Shell, bRock ? Hex(0x8F86C9) : Hex(0xA8A0D8), Hex(0x5E4FA0), 5.f);
			// 提手
			C.Stroke([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H - 20.f), FVector2f(W * 0.3f, 16.f), 8.f); }, Hex(0x5E4FA0), 6.f);
			const float R = FMath::Min(Half.Y * 0.62f, W * 0.17f);
			for (float Side : { -1.f, 1.f })
			{
				const FVector2f Sp(W * 0.5f + Side * (Half.X - R - 18.f), Ctr.Y - 6.f);
				C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, Sp, R); }, Hex(0x4A4458), Hex(0x2E2838), 4.f);
				C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, Sp, R * 0.45f); }, bRock ? Hex(0xD4483F) : Hex(0x6E6680));
			}
			// 磁带窗
			C.Shape([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, Ctr.Y + 4.f), FVector2f(W * 0.12f, Half.Y * 0.38f), 6.f); }, Hex(0xF08A80), Hex(0x5E4FA0), 3.f);
		});
	}

	FGreyArt FlatBoxArt(const UObject* Ctx, const TCHAR* Name, float W, float H, uint32 Fill, uint32 Line, float Round)
	{
		return Paint(Ctx, FString::Printf(TEXT("l2_%s_%d_%d"), Name, (int32)W, (int32)H), W, H, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Shape([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 1.f, H * 0.5f - 1.f), FMath::Min(Round, FMath::Min(W, H) * 0.5f - 1.f)); }, Hex(Fill), Hex(Line), FMath::Min(3.f, FMath::Min(W, H) * 0.25f));
		});
	}

	/** 小刀：刀刃朝左，原点在刀柄右端 */
	FGreyArt KnifeArt(const UObject* Ctx)
	{
		const float W = 110.f, H = 26.f;
		return Paint(Ctx, TEXT("l2_knife"), W, H, FVector2D(1.0, 0.5), [&](FArtCanvas& C)
		{
			const TArray<FVector2f> Blade = { FVector2f(2.f, 13.f), FVector2f(64.f, 3.f), FVector2f(64.f, 23.f) };
			C.Shape([&](const FVector2f& P) { return ArtSdf::Polygon(P, Blade) - 1.f; }, Hex(0xE4E8EE), Hex(0x8A8F99), 2.f);
			C.Shape([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(86.f, 13.f), FVector2f(22.f, 7.f), 4.f); }, Hex(0xD07A52), Hex(0x8C4A2C), 2.f);
		});
	}

	/** 重块：深色的砝码 */
	FGreyArt WeightArt(const UObject* Ctx, float S)
	{
		return Paint(Ctx, FString::Printf(TEXT("l2_weight_%d"), (int32)S), S, S, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			const TArray<FVector2f> Trap = { FVector2f(3.f, 3.f), FVector2f(S - 3.f, 3.f), FVector2f(S * 0.78f, S - 12.f), FVector2f(S * 0.22f, S - 12.f) };
			C.Shape([&](const FVector2f& P) { return ArtSdf::Polygon(P, Trap) - 1.f; }, Hex(0x56505E), Hex(0x2E2A33), 3.f);
			C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(S * 0.5f, S - 9.f), 7.f); }, Hex(0x2E2A33), 3.f);
		});
	}

	FGreyArt KeyArt(const UObject* Ctx)
	{
		const float W = 96.f, H = 40.f;
		return Paint(Ctx, TEXT("l2_key"), W, H, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			auto Sdf = [&](const FVector2f& P)
			{
				const float Ring = FMath::Abs(ArtSdf::Circle(P, FVector2f(W - 20.f, H * 0.5f), 14.f)) - 5.f;
				const float Shaft = ArtSdf::Box(P, FVector2f(40.f, H * 0.5f), FVector2f(34.f, 4.f), 2.f);
				const float Tooth1 = ArtSdf::Box(P, FVector2f(14.f, H * 0.5f - 8.f), FVector2f(5.f, 6.f), 1.f);
				const float Tooth2 = ArtSdf::Box(P, FVector2f(30.f, H * 0.5f - 7.f), FVector2f(4.f, 5.f), 1.f);
				return FMath::Min(FMath::Min(Ring, Shaft), FMath::Min(Tooth1, Tooth2));
			};
			C.Shape(Sdf, Hex(0xF2D35B), Hex(0xB08E1E), 2.5f);
		});
	}

	/** 大号的管身：金色，顶部是喇叭口 */
	FGreyArt TubaArt(const UObject* Ctx, float W, float H)
	{
		return Paint(Ctx, FString::Printf(TEXT("l2_tuba_%d_%d"), (int32)W, (int32)H), W, H, FVector2D(0.5, 1.0), [&](FArtCanvas& C)
		{
			C.Shape([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 2.f, H * 0.5f - 2.f), 30.f); }, Hex(0xE2B94E), Hex(0x9C7A1C), 4.f);
			for (int32 i = 1; i <= 3; ++i)
			{
				C.Stroke([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * i / 4.f), FVector2f(W * 0.5f - 10.f, 1.f), 1.f); }, Hex(0xC79D2E), 2.f);
			}
		});
	}

	FGreyArt SocketArt(const UObject* Ctx)
	{
		return Paint(Ctx, TEXT("l2_socket"), 54.f, 40.f, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
		{
			C.Shape([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(27.f, 20.f), FVector2f(25.f, 18.f), 6.f); }, Hex(0xF4F1EC), Hex(0x9A948C), 2.5f);
			for (float X : { 19.f, 35.f })
			{
				C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(X, 21.f), FVector2f(2.f, 6.f), 1.f); }, Hex(0x6E6862));
			}
		});
	}

	FGreyArt NoteArt(const UObject* Ctx)
	{
		return Paint(Ctx, TEXT("l2_note"), 28.f, 40.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			auto Sdf = [&](const FVector2f& P)
			{
				return FMath::Min(ArtSdf::Ellipse(P, FVector2f(10.f, 9.f), FVector2f(8.f, 6.f)), ArtSdf::Box(P, FVector2f(17.f, 22.f), FVector2f(1.8f, 14.f), 0.5f));
			};
			C.Fill(Sdf, Hex(0x5E4FA0, 0.9f));
		});
	}
}

// ============================================================================
// ASpeaker
// ============================================================================

ASpeaker::ASpeaker()
{
	PrimaryActorTick.bCanEverTick = true;
	Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	RootComponent = Body;
	ClayCollision::MakeSolid(Body, ClayTags::Sticky);

	TopTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("TopTrigger"));
	TopTrigger->SetupAttachment(Body);
	ClayCollision::MakeTrigger(TopTrigger);

	Antenna = CreateDefaultSubobject<UBoxComponent>(TEXT("Antenna"));
	Antenna->SetupAttachment(Body);
	ClayCollision::MakeSolid(Antenna, ClayTags::Sticky);

	AntennaWall = CreateDefaultSubobject<UBoxComponent>(TEXT("AntennaWall"));
	AntennaWall->SetupAttachment(Body);
	ClayCollision::MakeSolid(AntennaWall, ClayTags::Solid);
	AntennaWall->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BodySprite = CreateSprite(TEXT("BodySprite"), Body);
	AntennaSprite = CreateSprite(TEXT("AntennaSprite"), Body);
}

void ASpeaker::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	Width = Num(Json, TEXT("w"), 400.0);
	Height = Num(Json, TEXT("h"), 250.0);
	BeatInterval = FMath::Max(0.2, Num(Json, TEXT("beat"), 0.8));
	bPlaying = Bool(Json, TEXT("playing"), false);
	bRock = Bool(Json, TEXT("rock"), false);
	BounceHeights = { 60.f, 140.f, 240.f, 400.f };
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Json.TryGetArrayField(TEXT("bounce"), Arr))
	{
		BounceHeights.Reset();
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			BounceHeights.Add((float)V->AsNumber());
		}
	}

	// 美术图（"art": "Speaker1"）：碰撞宽 = 图宽，高 = 量出的机身顶面；提手画在机身上方，不挡人
	FString ArtName;
	Json.TryGetStringField(TEXT("art"), ArtName);
	const FString ArtKey = TEXT("L2.") + ArtName;
	const bool bArt = !ArtName.IsEmpty() && GreyArt::HasManifestArt(this, ArtKey);
	const float ArtScale = Num(Json, TEXT("scale"), 1.0);
	if (bArt)
	{
		SpriteSize = FClayLevelArt::Size(*ArtName, FVector2D(Width, Height)) * ArtScale;
		Width = SpriteSize.X;
		Height = FClayLevelArt::Get(*(ArtName + TEXT(".BodyTop")), Height) * ArtScale;
	}
	else
	{
		SpriteSize = FVector2D(Width, Height);
	}

	const float Bottom = Num(Json, TEXT("z"), T.FloorZ);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 300.0), 0.0, Bottom + Height * 0.5f));
	Body->SetBoxExtent(FVector(Width * 0.5f, 60.0, Height * 0.5f));
	TopTrigger->SetBoxExtent(FVector(Width * 0.5f - 4.f, 50.0, 14.0));
	TopTrigger->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f + 12.f));

	BodySprite->SetArt(bArt ? GreyArt::FromManifest(this, ArtKey, [&] { return SpeakerArt(this, Width, Height, bRock); }) : SpeakerArt(this, Width, Height, bRock), SpriteSize);
	BodySprite->PlaceBottom(0.f, -Height * 0.5f);
	BodySprite->SetLayer(ClayLayer::Prop);

	// 天线：不可通行（草图：此处天线为障碍）。美术图的天线是斜的：碰撞做成沿天线的斜条
	FVector2D AntennaDef;
	if (bArt && FClayLevelArt::Get(*(ArtName + TEXT(".AntennaTopZ")), 0.f) > 0.f)
	{
		const FVector2D A(FClayLevelArt::Get(*(ArtName + TEXT(".AntennaBottomX")), 0.f) * ArtScale, FClayLevelArt::Get(*(ArtName + TEXT(".AntennaBottomZ")), 0.f) * ArtScale - Height * 0.5f);
		const FVector2D B(FClayLevelArt::Get(*(ArtName + TEXT(".AntennaTopX")), 0.f) * ArtScale, FClayLevelArt::Get(*(ArtName + TEXT(".AntennaTopZ")), 0.f) * ArtScale - Height * 0.5f);
		const FVector2D D = B - A;
		Antenna->SetBoxExtent(FVector(D.Size() * 0.5f, 60.0, 6.0));
		Antenna->SetRelativeLocation(Clay2D::To3D((A + B) * 0.5));
		Antenna->SetRelativeRotation(Clay2D::AngleToRot(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))));
		AntennaSprite->SetVisibility(false);
		if (!Bool(Json, TEXT("antennaSolid"), true))
		{
			Antenna->SetCollisionEnabled(ECollisionEnabled::NoCollision); // 音乐关缩小的收音机当跳板：天线不挡人
		}
		const float WallH = Num(Json, TEXT("antennaWall"), 0.0);
		if (WallH > 0.f)
		{
			AntennaWall->SetBoxExtent(FVector(6.0, 60.0, WallH * 0.5f));
			AntennaWall->SetRelativeLocation(Clay2D::To3D(B + FVector2D(0.0, WallH * 0.5f)));
			AntennaWall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}
	else if (ReadVec2(Json, TEXT("antenna"), AntennaDef))
	{
		const float Len = FMath::Max((float)AntennaDef.Y - (Bottom + Height), 10.f);
		const FVector Rel(AntennaDef.X, 0.0, Height * 0.5f + Len * 0.5f);
		Antenna->SetBoxExtent(FVector(8.0, 60.0, Len * 0.5f));
		Antenna->SetRelativeLocation(Rel);
		AntennaSprite->SetArt(FlatBoxArt(this, TEXT("antenna"), 14.f, Len, 0x6A6290, 0x3E3660, 6.f));
		AntennaSprite->SetRelativeLocation(Rel + FVector(0.0, -10.0, 0.0));
		AntennaSprite->SetLayer(ClayLayer::Prop - 1);
	}
	else
	{
		Antenna->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AntennaSprite->SetVisibility(false);
	}

	// 音符：播放时从音箱上方飘起
	const FGreyArt Note = NoteArt(this);
	for (int32 i = 0; i < 3; ++i)
	{
		UFlatSpriteComponent* N = AddRuntimeSprite(Body);
		N->SetArt(Note);
		N->SetLayer(ClayLayer::Fx);
		N->SetOpacity(0.f);
		Notes.Add(N);
	}
	LabelOffsetZ = -(Height * 0.5f + 16.f);
}

void ASpeaker::SetPlaying(bool bNewPlaying)
{
	bPlaying = bNewPlaying;
	BeatTimer = 0.f;
}

void ASpeaker::Beat()
{
	Pulse = 1.f;
	TArray<AActor*> Overlaps;
	TopTrigger->GetOverlappingActors(Overlaps, AClayPlayer::StaticClass());
	for (AActor* A : Overlaps)
	{
		AClayPlayer* Player = Cast<AClayPlayer>(A);
		UCharacterMovementComponent* Move = Player ? Player->GetCharacterMovement() : nullptr;
		if (!Move || !Move->IsMovingOnGround())
		{
			continue;
		}
		// 完全形态不会被震起；分裂越多越轻，弹得越高（决策 R4）
		const int32 Splits = Player->Splits();
		if (Splits <= 0 || BounceHeights.Num() == 0)
		{
			continue;
		}
		const float H = BounceHeights[FMath::Clamp(Splits, 1, BounceHeights.Num()) - 1];
		const float G = 980.f * FMath::Max(Move->GravityScale, 0.1f);
		Player->LaunchCharacter(FVector(0.0, 0.0, FMath::Sqrt(2.f * G * H)), false, true);
		UE_LOG(LogTemp, Display, TEXT("[Speaker] %s 震起角色：分裂 %d 块，高度 %.0f"), *Label, Splits, H);
	}
}

void ASpeaker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	if (bPlaying)
	{
		BeatTimer += DeltaSeconds;
		if (BeatTimer >= BeatInterval)
		{
			BeatTimer -= BeatInterval;
			Beat();
		}
	}
	Pulse = FMath::Max(0.f, Pulse - DeltaSeconds * 5.f);
	// 放着的播放器：磁带转动 + 底噪（循环，决策 A3）。只有离角色一屏以内的才响，卷轴关卡里一排播放器不会叠在一起
	const APawn* Pawn = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr;
	const bool bNear = bPlaying && Pawn && FMath::Abs(Pawn->GetActorLocation().X - GetActorLocation().X) < 1000.f;
	ClayAudio::SetLoop(this, TapeLoop, TEXT("Music.Tape"), bNear);
	ClayAudio::SetLoop(this, HissLoop, TEXT("Music.Hiss"), bNear);
	// 不是摇滚的那台在放：放抒情歌（小屋主题曲，决策 A9），离角色越远越小声，一屏多以外听不到；电线切断（停放）就淡出
	const float Dist = Pawn ? (float)FMath::Abs(Pawn->GetActorLocation().X - GetActorLocation().X) : 1e6f;
	const float SongVolume = FMath::Clamp(1.f - (Dist - 400.f) / 1200.f, 0.f, 1.f);
	ClayAudio::SetLoop(this, SongLoop, TEXT("BGM.Room"), bPlaying && !bRock && SongVolume > 0.02f, SongVolume, true);
	// 震动：机身一下压扁再弹回
	BodySprite->SetSize(FVector2D(SpriteSize.X * (1.f + 0.03f * Pulse), SpriteSize.Y * (1.f - 0.05f * Pulse)));
	BodySprite->PlaceBottom(0.f, -Height * 0.5f);
	for (int32 i = 0; i < Notes.Num(); ++i)
	{
		const float Phase = FMath::Fmod(Time * 0.5f + i / 3.f, 1.f);
		Notes[i]->SetRelativeLocation(FVector((i - 1) * Width * 0.25f + 12.f * FMath::Sin(Time * 2.f + i), 30.0, Height * 0.5f + 20.f + Phase * 120.f));
		Notes[i]->SetOpacity(bPlaying ? FMath::Sin(Phase * PI) * 0.9f : 0.f);
	}
}

// ============================================================================
// AWeighSeesaw
// ============================================================================

AWeighSeesaw::AWeighSeesaw()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Arm = CreateDefaultSubobject<USceneComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Root);

	Plank = CreateDefaultSubobject<UBoxComponent>(TEXT("Plank"));
	Plank->SetupAttachment(Arm);
	ClayCollision::MakeSolid(Plank, ClayTags::Support);
	Plank->SetCollisionObjectType(ECC_WorldDynamic);

	BlockBox = CreateDefaultSubobject<UBoxComponent>(TEXT("BlockBox"));
	BlockBox->SetupAttachment(Arm);
	ClayCollision::MakeSolid(BlockBox, ClayTags::Support);
	BlockBox->SetCollisionObjectType(ECC_WorldDynamic);

	WeightZone = CreateDefaultSubobject<UBoxComponent>(TEXT("WeightZone"));
	WeightZone->SetupAttachment(Arm);
	ClayCollision::MakeTrigger(WeightZone);

	PivotBox = CreateDefaultSubobject<UBoxComponent>(TEXT("PivotBox"));
	PivotBox->SetupAttachment(Root);
	ClayCollision::MakeSolid(PivotBox, ClayTags::Sticky);

	PlankSprite = CreateSprite(TEXT("PlankSprite"), Arm);
	KnifeSprite = CreateSprite(TEXT("KnifeSprite"), Arm);
	BlockSprite = CreateSprite(TEXT("BlockSprite"), Arm);
	PivotSprite = CreateSprite(TEXT("PivotSprite"), Root);
}

void AWeighSeesaw::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	Half = Num(Json, TEXT("half"), 150.0);
	MaxAngle = Num(Json, TEXT("maxAngle"), 14.0);
	BlockWeight = Num(Json, TEXT("block"), 2.0);
	BlockSize = Num(Json, TEXT("blockSize"), 60.0);
	ReadVec2(Json, TEXT("launch"), LaunchVelocity);
	Json.TryGetStringField(TEXT("cord"), CordId);
	Json.TryGetStringField(TEXT("target"), TargetId);
	const float PivotZ = Num(Json, TEXT("pivotZ"), 120.0);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 1000.0), 0.0, PivotZ));

	// 美术图（决策 R12）：脚本把「板 + 小刀」和支点拆成两张，板图是斜的，这里按量出的角度转正。
	// 转动中心 = 支点的尖；板从小刀尖（Left）到右端（Right）
	const bool bArt = Bool(Json, TEXT("art"), false) && GreyArt::HasManifestArt(this, TEXT("L2.SeesawPlank"));
	if (bArt)
	{
		const float Left = FClayLevelArt::Get(TEXT("Seesaw.Left"), -Half);
		const float Right = FClayLevelArt::Get(TEXT("Seesaw.Right"), Half);
		Half = (Right - Left) * 0.5f;
		PlankOffset = (Right + Left) * 0.5f;
		Thick = FClayLevelArt::Get(TEXT("Seesaw.Thick"), 20.f) * 0.5f;
	}
	Plank->SetBoxExtent(FVector(Half, 60.0, Thick));
	Plank->SetRelativeLocation(FVector(PlankOffset, 0.0, Thick));
	BlockBox->SetBoxExtent(FVector(BlockSize * 0.5f, 60.0, BlockSize * 0.5f));
	BlockBox->SetRelativeLocation(FVector(PlankOffset + Half - BlockSize * 0.5f - 4.f, 0.0, Thick * 2.f + BlockSize * 0.5f));
	WeightZone->SetBoxExtent(FVector(Half, 50.0, 90.0));
	WeightZone->SetRelativeLocation(FVector(PlankOffset, 0.0, Thick * 2.f + 90.0));

	const float PivotH = PivotZ - T.FloorZ;
	PivotBox->SetBoxExtent(FVector(16.0, 60.0, FMath::Max(PivotH * 0.5f - 6.f, 4.f)));
	PivotBox->SetRelativeLocation(FVector(0.0, 0.0, -PivotH * 0.5f - 4.f));

	if (bArt)
	{
		const float ArtAngle = FClayLevelArt::Get(TEXT("Seesaw.Angle"), 0.f);
		const FVector2D Center(FClayLevelArt::Get(TEXT("Seesaw.PlankCenterX"), 0.f), FClayLevelArt::Get(TEXT("Seesaw.PlankCenterY"), 0.f));
		PlankSprite->SetArt(GreyArt::FromManifest(this, TEXT("L2.SeesawPlank"), [this] { return KnifeArt(this); }));
		PlankSprite->SetRelativeLocation(Clay2D::To3D(Clay2D::Rotate(Center, -ArtAngle)));
		PlankSprite->SetRelativeRotation(Clay2D::AngleToRot(-ArtAngle));
		KnifeSprite->SetVisibility(false); // 小刀画在板的图里
	}
	else
	{
		PlankSprite->SetArt(FlatBoxArt(this, TEXT("plank"), Half * 2.f, Thick * 2.f, 0xF2D35B, 0xB08E1E, 8.f));
		PlankSprite->SetRelativeLocation(FVector(0.0, 0.0, Thick));
		KnifeSprite->SetArt(KnifeArt(this));
		KnifeSprite->SetRelativeLocation(FVector(-Half + 6.f, 0.0, Thick));
	}
	PlankSprite->SetLayer(ClayLayer::Prop + 1);
	KnifeSprite->SetLayer(ClayLayer::Prop + 2);
	BlockSprite->SetArt(WeightArt(this, BlockSize));
	BlockSprite->SetRelativeLocation(BlockBox->GetRelativeLocation());
	BlockSprite->SetLayer(ClayLayer::Prop + 2);
	if (bArt)
	{
		// 支点图：尖在转动中心，底边落地
		PivotSprite->SetArt(GreyArt::FromManifest(this, TEXT("L2.SeesawPivot"), [&] { return GreyArt::SeesawPivot(this, PivotH + 6.f); }));
		PivotSprite->PlaceBottom(-FClayLevelArt::Get(TEXT("Seesaw.PivotApexX"), 0.f), -FClayLevelArt::Get(TEXT("Seesaw.PivotHeight"), PivotH), -30.f);
	}
	else
	{
		PivotSprite->SetArt(GreyArt::SeesawPivot(this, PivotH + 6.f));
		PivotSprite->SetRelativeLocation(FVector(0.0, -30.0, -PivotH));
	}
	PivotSprite->SetLayer(ClayLayer::Prop);
	LabelOffsetZ = -PivotH - 16.f;
}

void AWeighSeesaw::BeginPlay()
{
	Super::BeginPlay();
	// 开局只有右端的重块：右端落下
	Angle = -MaxAngle;
	bLeftDown = false;
	Arm->SetRelativeRotation(Clay2D::AngleToRot(Angle), false, nullptr, ETeleportType::TeleportPhysics);
}

FVector2D AWeighSeesaw::PlankDir() const
{
	return Clay2D::Rotate(FVector2D(1.0, 0.0), Angle);
}

float AWeighSeesaw::LeverOf(const FVector& Pos) const
{
	return FVector2D::DotProduct(Clay2D::To2D(Pos) - Clay2D::To2D(GetActorLocation()), PlankDir());
}

void AWeighSeesaw::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// ---- 称重 ----
	float Left = 0.f;
	float Right = BlockWeight;
	AClayPlayer* PlayerOnLeft = nullptr;
	TArray<AActor*> Overlaps;
	WeightZone->GetOverlappingActors(Overlaps);
	for (AActor* A : Overlaps)
	{
		float W = 0.f;
		const bool bResting = FMath::Abs(A->GetVelocity().Z) < 80.f;
		if (const AClayPiece* Piece = Cast<AClayPiece>(A))
		{
			W = (!Piece->IsRecalling() && (Piece->IsStuck() || bResting)) ? 1.f : 0.f;
		}
		else if (AClayPlayer* Player = Cast<AClayPlayer>(A))
		{
			const bool bOnBoard = Player->GetCharacterMovement()->IsMovingOnGround() || bResting;
			W = bOnBoard ? (float)Player->GetBody() : 0.f;
			if (bOnBoard && LeverOf(A->GetActorLocation()) < 0.f)
			{
				PlayerOnLeft = Player;
			}
		}
		(LeverOf(A->GetActorLocation()) < 0.f ? Left : Right) += W;
	}
	if (!FMath::IsNearlyEqual(Left, LastLeft) || !FMath::IsNearlyEqual(Right, LastRight))
	{
		UE_LOG(LogTemp, Display, TEXT("[WeighSeesaw] 左 %.0f / 右 %.0f"), Left, Right);
		LastLeft = Left;
		LastRight = Right;
	}

	// 重的一端落下，相等时保持不动（决策 R6）
	if (Left > Right && !bLeftDown)
	{
		bLeftDown = true;
		ClayAudio::Play(this, TEXT("Ring.Seesaw"));
	}
	else if (Left < Right && bLeftDown)
	{
		bLeftDown = false;
		ClayAudio::Play(this, TEXT("Ring.Seesaw"));
		// 翻回：把站在左边的角色弹出去
		if (PlayerOnLeft && !LaunchVelocity.IsNearlyZero())
		{
			PlayerOnLeft->LaunchByProp(LaunchVelocity);
			UE_LOG(LogTemp, Display, TEXT("[WeighSeesaw] 翻回，弹出角色 (%.0f, %.0f)"), LaunchVelocity.X, LaunchVelocity.Y);
			if (AClayGameMode* GM = AClayGameMode::Get(this))
			{
				GM->ShowMessage(TEXT("跷跷板翻回来，把你弹飞了！"), 1.5f);
			}
		}
	}

	// ---- 转动（很快，像被压下去一样） ----
	const float Target = bLeftDown ? MaxAngle : -MaxAngle;
	const float NewAngle = FMath::FInterpConstantTo(Angle, Target, DeltaSeconds, 220.f);
	if (!FMath::IsNearlyEqual(NewAngle, Angle))
	{
		Angle = NewAngle;
		Arm->SetRelativeRotation(Clay2D::AngleToRot(Angle), false, nullptr, ETeleportType::None);
	}

	// 左端完全落下：小刀切断电线
	if (bLeftDown && !bCutDone && FMath::IsNearlyEqual(Angle, MaxAngle, 0.5f))
	{
		bCutDone = true;
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			if (ACord* Cord = Cast<ACord>(GM->FindActorById(CordId)))
			{
				Cord->Cut();
			}
			if (AWaterBaby* Bubble = Cast<AWaterBaby>(GM->FindActorById(TargetId)))
			{
				UE_LOG(LogTemp, Display, TEXT("[WeighSeesaw] 小刀戳破 %s"), *Bubble->Label);
				Bubble->Pop();
			}
		}
	}
}

// ============================================================================
// ACord
// ============================================================================

ACord::ACord()
{
	USceneComponent* Root = CreateRoot();
	SegmentA = CreateSprite(TEXT("SegmentA"), Root);
	SegmentB = CreateSprite(TEXT("SegmentB"), Root);
	Socket = CreateSprite(TEXT("Socket"), Root);
	LabelOffsetZ = 30.f;
}

void ACord::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	ReadVec2(Json, TEXT("from"), From);
	ReadVec2(Json, TEXT("to"), To);
	CutAt = FMath::Clamp(Num(Json, TEXT("cutAt"), 0.8), 0.05, 0.95);
	Json.TryGetStringField(TEXT("speaker"), SpeakerId);
	SetActorLocation(FVector::ZeroVector);

	bArt = GreyArt::HasManifestArt(this, TEXT("L2.Cord"));
	if (bArt)
	{
		// 美术图：整条电线一张（右端是插头），横向拉到 from → to 的长度，底边贴着地面
		const FGreyArt Art = GreyArt::FromManifest(this, TEXT("L2.Cord"), [this] { return SocketArt(this); });
		SegmentA->SetArt(Art, FVector2D(FMath::Abs(To.X - From.X), Art.Size.Y));
		SegmentA->PlaceBottom((From.X + To.X) * 0.5f, FMath::Min(From.Y, To.Y) - 18.f, -10.f);
		SegmentA->SetLayer(ClayLayer::BackProp + 2);
		SegmentB->SetVisibility(false);
		Socket->SetVisibility(false);
		return;
	}
	const FGreyArt Line = FlatBoxArt(this, TEXT("cord"), 16.f, 8.f, 0xE9D57A, 0xA88F2C, 4.f);
	for (UFlatSpriteComponent* S : { SegmentA.Get(), SegmentB.Get() })
	{
		S->SetArt(Line);
		S->SetLayer(ClayLayer::BackProp + 2);
	}
	const FVector2D Mid = FMath::Lerp(From, To, CutAt);
	PlaceSegment(SegmentA, From, Mid);
	PlaceSegment(SegmentB, Mid, To);
	Socket->SetArt(SocketArt(this));
	Socket->PlaceBottom(To.X, To.Y - 8.f, -10.f);
	Socket->SetLayer(ClayLayer::BackProp + 3);
}

void ACord::PlaceSegment(UFlatSpriteComponent* S, const FVector2D& A, const FVector2D& B)
{
	const FVector2D D = B - A;
	S->SetSize(FVector2D(FMath::Max(D.Size(), 2.0), 8.0));
	S->SetRelativeLocation(Clay2D::To3D((A + B) * 0.5, -10.f));
	S->SetRelativeRotation(Clay2D::AngleToRot(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))));
}

void ACord::Cut()
{
	if (bCut)
	{
		return;
	}
	bCut = true;
	if (bArt)
	{
		// 换成断开的那张图
		const FGreyArt Art = GreyArt::FromManifest(this, TEXT("L2.CordCut"), [this] { return SocketArt(this); });
		SegmentA->SetArt(Art, FVector2D(FMath::Abs(To.X - From.X), Art.Size.Y));
		SegmentA->PlaceBottom((From.X + To.X) * 0.5f, FMath::Min(From.Y, To.Y) - 18.f, -10.f);
	}
	else
	{
		// 切口两边各缩回一点，露出断口
		const FVector2D Mid = FMath::Lerp(From, To, CutAt);
		const FVector2D Dir = (To - From).GetSafeNormal();
		PlaceSegment(SegmentA, From, Mid - Dir * 14.0 + FVector2D(0.0, -4.0));
		PlaceSegment(SegmentB, Mid + Dir * 14.0 + FVector2D(0.0, -4.0), To);
	}
	UE_LOG(LogTemp, Display, TEXT("[Cord] 电线被切断，音箱 %s 停止"), *SpeakerId);
	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		if (ASpeaker* Speaker = Cast<ASpeaker>(GM->FindActorById(SpeakerId)))
		{
			Speaker->SetPlaying(false);
		}
		GM->OnSongOff();
	}
}

// ============================================================================
// ASwitchButton
// ============================================================================

ASwitchButton::ASwitchButton()
{
	PrimaryActorTick.bCanEverTick = true;
	Base = CreateDefaultSubobject<UBoxComponent>(TEXT("Base"));
	RootComponent = Base;
	ClayCollision::MakeSolid(Base, ClayTags::Sticky);
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Base);
	ClayCollision::MakeTrigger(Trigger);
	Sprite = CreateSprite(TEXT("Sprite"), Base);
}

void ASwitchButton::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	Width = Num(Json, TEXT("w"), 60.0);
	Height = Num(Json, TEXT("h"), 18.0);
	bInvisible = Bool(Json, TEXT("invisible"), false);
	bLatch = Bool(Json, TEXT("latch"), true);
	Json.TryGetStringField(TEXT("speaker"), SpeakerId);
	const float Bottom = Num(Json, TEXT("z"), FClayTuning::Get().FloorZ);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Bottom + Height * 0.5f));
	Base->SetBoxExtent(FVector(Width * 0.5f, 60.0, Height * 0.5f));
	// 触发区比开关宽一些：粘土压在开关上、或者贴着它都算
	Trigger->SetBoxExtent(FVector(Width * 0.5f + 10.f, 50.0, 16.0));
	Trigger->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f + 12.f));
	Sprite->SetArt(FlatBoxArt(this, TEXT("switch_off"), Width, Height, 0xF2D35B, 0xB08E1E, 6.f));
	Sprite->SetLayer(ClayLayer::Prop + 1);
	Sprite->SetVisibility(!bInvisible);
	LabelOffsetZ = -(Height * 0.5f + 16.f);
}

void ASwitchButton::SetLook(bool bLookOn)
{
	Sprite->SetArt(bLookOn ? FlatBoxArt(this, TEXT("switch_on"), Width, Height, 0x7BD88F, 0x2F8A50, 6.f) : FlatBoxArt(this, TEXT("switch_off"), Width, Height, 0xF2D35B, 0xB08E1E, 6.f));
	if (bInvisible)
	{
		// 画在音箱图里的按钮：打开后盖一层半透明的绿色，表示已经按下
		Sprite->SetVisibility(bLookOn);
		Sprite->SetOpacity(0.45f);
	}
}

void ASwitchButton::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	bPressed = false;
	TArray<AActor*> Overlaps;
	Trigger->GetOverlappingActors(Overlaps, AClayPiece::StaticClass());
	for (AActor* A : Overlaps)
	{
		const AClayPiece* Piece = Cast<AClayPiece>(A);
		if (Piece && !Piece->IsRecalling())
		{
			bPressed = true;
			break;
		}
	}
	if (!bLatch)
	{
		// 不锁定（决策 M9）：只换样子，平台自己读 IsPressed
		if (bPressed != bOn)
		{
			bOn = bPressed;
			SetLook(bOn);
			ClayAudio::Play(this, TEXT("Music.KeyUp"));
			UE_LOG(LogTemp, Display, TEXT("[Switch] %s %s"), *Label, bOn ? TEXT("压下") : TEXT("弹起"));
		}
		return;
	}
	if (bOn || !bPressed)
	{
		return;
	}
	bOn = true;
	SetLook(true);
	ClayAudio::Play(this, TEXT("Music.KeyUp"));
	UE_LOG(LogTemp, Display, TEXT("[Switch] 开关打开，音箱 %s 开始播放"), *SpeakerId);
	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		if (ASpeaker* Speaker = Cast<ASpeaker>(GM->FindActorById(SpeakerId)))
		{
			Speaker->SetPlaying(true);
			GM->OnRockOn();
		}
	}
}

// ============================================================================
// AKeyItem
// ============================================================================

AKeyItem::AKeyItem()
{
	PrimaryActorTick.bCanEverTick = true;
	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	RootComponent = Trigger;
	Trigger->SetSphereRadius(40.f);
	ClayCollision::MakeTrigger(Trigger);
	Sprite = CreateSprite(TEXT("Sprite"), Trigger);
	LabelOffsetZ = -40.f;
}

void AKeyItem::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
	Scale = Num(Json, TEXT("scale"), 1.0);
	FString AppearOn;
	Json.TryGetStringField(TEXT("appearOn"), AppearOn);
	bWaitRings = AppearOn == TEXT("rings");
	ApplyArt();
}

void AKeyItem::InitFloating(float InScale, float RiseToZ)
{
	Scale = InScale;
	RiseTo = RiseToZ;
	ApplyArt();
}

void AKeyItem::ApplyArt()
{
	const FGreyArt Art = GreyArt::FromManifest(this, TEXT("L2.Key"), [this] { return KeyArt(this); });
	Sprite->SetArt(Art, Art.Size * Scale);
	Sprite->SetLayer(ClayLayer::Prop + 3);
	Trigger->SetSphereRadius(FMath::Max(40.f * Scale, 26.f));
	// 等圆环的钥匙：先藏起来、碰不到
	SetActorHiddenInGame(bWaitRings);
	SetActorEnableCollision(!bWaitRings);
}

void AKeyItem::BeginPlay()
{
	Super::BeginPlay();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AKeyItem::OnOverlap);
}

void AKeyItem::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	Sprite->SetRelativeLocation(FVector(0.0, 0.0, 5.0 * FMath::Sin(Time * 2.5f)));
	if (bWaitRings)
	{
		const AClayGameMode* GM = AClayGameMode::Get(this);
		if (GM && GM->RingsTotal > 0 && GM->RingsDone >= GM->RingsTotal)
		{
			bWaitRings = false;
			SetActorHiddenInGame(false);
			SetActorEnableCollision(true);
			UE_LOG(LogTemp, Display, TEXT("[Key] 圆环都套中了，钥匙出现"));
		}
	}
	if (RiseTo > 0.f)
	{
		FVector Loc = GetActorLocation();
		Loc.Z = FMath::FInterpConstantTo(Loc.Z, RiseTo, DeltaSeconds, 70.f);
		SetActorLocation(Loc);
	}
}

void AKeyItem::OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep)
{
	if (!bTaken && Cast<AClayPlayer>(Other))
	{
		bTaken = true;
		ClayVfx::SpawnAt(this, ClayVfx::EEffect::Collected, Clay2D::To2D(GetActorLocation()));
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->OnKeyTaken();
		}
		Destroy();
	}
}

// ============================================================================
// ATuba
// ============================================================================

ATuba::ATuba()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	BodyBox = CreateDefaultSubobject<UBoxComponent>(TEXT("BodyBox"));
	BodyBox->SetupAttachment(Root);
	ClayCollision::MakeSolid(BodyBox, ClayTags::Sticky);
	UpperBox = CreateDefaultSubobject<UBoxComponent>(TEXT("UpperBox"));
	UpperBox->SetupAttachment(Root);
	ClayCollision::MakeSolid(UpperBox, ClayTags::Sticky);
	UpperBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RimLeft = CreateDefaultSubobject<UBoxComponent>(TEXT("RimLeft"));
	RimLeft->SetupAttachment(Root);
	ClayCollision::MakeSolid(RimLeft, ClayTags::Sticky);
	RimRight = CreateDefaultSubobject<UBoxComponent>(TEXT("RimRight"));
	RimRight->SetupAttachment(Root);
	ClayCollision::MakeSolid(RimRight, ClayTags::Sticky);
	EnterTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("EnterTrigger"));
	EnterTrigger->SetupAttachment(Root);
	ClayCollision::MakeTrigger(EnterTrigger);
	BodySprite = CreateSprite(TEXT("BodySprite"), Root);
}

void ATuba::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	Gap = Num(Json, TEXT("gap"), 60.0);
	RimHeight = Num(Json, TEXT("rim"), 40.0);
	MaxBody = (int32)Num(Json, TEXT("maxBody"), 1.0);
	FVector2D BodySize(220.0, 400.0);
	ReadVec2(Json, TEXT("body"), BodySize);
	ReadVec2(Json, TEXT("exitVelocity"), ExitVelocity);
	const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
	if (Json.TryGetArrayField(TEXT("path"), Points))
	{
		for (const TSharedPtr<FJsonValue>& V : *Points)
		{
			const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
			if (V->TryGetArray(P) && P->Num() == 2)
			{
				Path.Add(FVector2D((*P)[0]->AsNumber(), (*P)[1]->AsNumber()));
			}
		}
	}

	bBellPlatform = GreyArt::HasManifestArt(this, TEXT("L2.Tuba"));
	bReward = Bool(Json, TEXT("reward"), false);
	if (bBellPlatform)
	{
		// 美术图（决策 R14）：原点 = 图片底边中心。碰撞是一整块，顶面 = 喇叭口（能站）；
		// 喇叭口上方一薄层触发区：状态 1 碰到就被吸进去，更大的提示钻不进去
		const FVector2D Size = FClayLevelArt::Size(TEXT("Tuba"), FVector2D(268.0, 480.0));
		const float BellZ = FClayLevelArt::Get(TEXT("Tuba.BellZ"), Size.Y - 40.f);
		const float BellL = FClayLevelArt::Get(TEXT("Tuba.BellLeft"), -Size.X * 0.5f);
		const float BellR = FClayLevelArt::Get(TEXT("Tuba.BellRight"), Size.X * 0.5f);
		SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), FClayTuning::Get().FloorZ)));
		// 管身分上下两块（量自美术图的轮廓，尺寸文件里的 Tuba.SplitZ / LowLeft / ...）：下半截只到大圈的左边，
		// 左下角的细管口外面空出来当出口（决策 T25）；上半截（SplitZ～喇叭口）是大圈 + 喇叭管
		const float SplitZ = FClayLevelArt::Get(TEXT("Tuba.SplitZ"), Size.Y * 0.27f);
		const float LowL = FClayLevelArt::Get(TEXT("Tuba.LowLeft"), -Size.X * 0.14f), LowR = FClayLevelArt::Get(TEXT("Tuba.LowRight"), Size.X * 0.49f);
		const float UpL = FClayLevelArt::Get(TEXT("Tuba.UpLeft"), -Size.X * 0.37f), UpR = FClayLevelArt::Get(TEXT("Tuba.UpRight"), Size.X * 0.45f);
		BodyBox->SetBoxExtent(FVector((LowR - LowL) * 0.5f, 60.0, SplitZ * 0.5f));
		BodyBox->SetRelativeLocation(FVector((LowL + LowR) * 0.5f, 0.0, SplitZ * 0.5f));
		UpperBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		UpperBox->SetBoxExtent(FVector((UpR - UpL) * 0.5f, 60.0, (BellZ - SplitZ) * 0.5f));
		UpperBox->SetRelativeLocation(FVector((UpL + UpR) * 0.5f, 0.0, (SplitZ + BellZ) * 0.5f));
		// 喇叭口是斜的（左低右高）：斜边下面补一块转过的碰撞（借用灰盒的左边沿），触发区也沿斜边放
		const FVector2D LipL(FClayLevelArt::Get(TEXT("Tuba.LipLeftX"), BellL), FClayLevelArt::Get(TEXT("Tuba.LipLeftZ"), BellZ));
		const FVector2D LipR(FClayLevelArt::Get(TEXT("Tuba.LipRightX"), BellR), FClayLevelArt::Get(TEXT("Tuba.LipRightZ"), BellZ));
		const FVector2D LipDir = (LipR - LipL).GetSafeNormal();
		const FVector2D LipUp(-LipDir.Y, LipDir.X);
		const float LipLen = (LipR - LipL).Size();
		const float LipAngle = FMath::RadiansToDegrees(FMath::Atan2(LipDir.Y, LipDir.X));
		const float LipThick = 80.f;
		const FVector2D LipMid = (LipL + LipR) * 0.5;
		RimLeft->SetBoxExtent(FVector(LipLen * 0.5f, 60.0, LipThick * 0.5f));
		RimLeft->SetRelativeLocation(Clay2D::To3D(LipMid - LipUp * (LipThick * 0.5f)));
		RimLeft->SetRelativeRotation(Clay2D::AngleToRot(LipAngle));
		RimRight->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		EnterTrigger->SetBoxExtent(FVector(LipLen * 0.5f, 50.0, 14.0));
		EnterTrigger->SetRelativeLocation(Clay2D::To3D(LipMid + LipUp * 12.f));
		EnterTrigger->SetRelativeRotation(Clay2D::AngleToRot(LipAngle));
		const TCHAR* BodyKey = bReward && GreyArt::HasManifestArt(this, TEXT("L2.TubaWin")) ? TEXT("L2.TubaWin") : TEXT("L2.Tuba");
		BodySprite->SetArt(GreyArt::FromManifest(this, BodyKey, [&] { return TubaArt(this, Size.X, Size.Y); }), Size);
		BodySprite->PlaceBottom(0.f, 0.f);
		BodySprite->SetLayer(ClayLayer::Prop);
		PathStart = Clay2D::To2D(GetActorLocation()) + LipMid;
		LabelOffsetZ = Size.Y + 30.f;
		return;
	}

	// 灰盒：原点 = 喇叭口边沿顶面的中心
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 400.0)));
	const float RimW = 30.f;
	const float BodyTop = -RimHeight;
	BodyBox->SetBoxExtent(FVector(BodySize.X * 0.5f, 60.0, BodySize.Y * 0.5f));
	BodyBox->SetRelativeLocation(FVector(0.0, 0.0, BodyTop - BodySize.Y * 0.5f));
	for (const TPair<UBoxComponent*, float>& Rim : { TPair<UBoxComponent*, float>(RimLeft, -1.f), TPair<UBoxComponent*, float>(RimRight, 1.f) })
	{
		Rim.Key->SetBoxExtent(FVector(RimW * 0.5f, 60.0, RimHeight * 0.5f));
		Rim.Key->SetRelativeLocation(FVector(Rim.Value * (Gap * 0.5f + RimW * 0.5f), 0.0, -RimHeight * 0.5f));
	}
	// 开口底部的一小段：只有整个钻进开口（体型够小）才碰得到
	EnterTrigger->SetBoxExtent(FVector(Gap * 0.5f - 2.f, 50.0, 10.0));
	EnterTrigger->SetRelativeLocation(FVector(0.0, 0.0, BodyTop + 10.f));

	BodySprite->SetArt(TubaArt(this, BodySize.X, BodySize.Y + RimHeight));
	BodySprite->PlaceBottom(0.f, BodyTop - BodySize.Y);
	BodySprite->SetLayer(ClayLayer::Prop);
	// 喇叭口两侧的边沿
	for (float Side : { -1.f, 1.f })
	{
		UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
		S->SetArt(FlatBoxArt(this, TEXT("tuba_rim"), RimW, RimHeight, 0xF0CC62, 0x9C7A1C, 6.f));
		S->SetRelativeLocation(FVector(Side * (Gap * 0.5f + RimW * 0.5f), 10.0, -RimHeight * 0.5f));
		S->SetLayer(ClayLayer::Prop + 1);
	}
	// 开口里面画成深色
	UFlatSpriteComponent* Hole = AddRuntimeSprite(RootComponent);
	Hole->SetArt(FlatBoxArt(this, TEXT("tuba_hole"), Gap, RimHeight, 0x5A4410, 0x5A4410, 2.f));
	Hole->SetRelativeLocation(FVector(0.0, 5.0, -RimHeight * 0.5f));
	Hole->SetLayer(ClayLayer::Prop + 1);
	PathStart = Clay2D::To2D(GetActorLocation()) + FVector2D(0.0, -RimHeight);
	LabelOffsetZ = 30.f;
}

void ATuba::BeginPlay()
{
	Super::BeginPlay();
	EnterTrigger->OnComponentBeginOverlap.AddDynamic(this, &ATuba::OnEnter);
	if (bBellPlatform)
	{
		return; // 美术图里看得到管子，不再画灰盒管道
	}
	// 管道：沿路径画一串半透明的管子（在物件后面）
	FVector2D Prev = PathStart;
	for (const FVector2D& P : Path)
	{
		UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
		S->SetArt(FlatBoxArt(this, TEXT("pipe"), 16.f, 16.f, 0xD8B04A, 0x9C7A1C, 8.f));
		const FVector2D D = P - Prev;
		S->SetUsingAbsoluteLocation(true);
		S->SetUsingAbsoluteRotation(true);
		S->SetSize(FVector2D(D.Size() + 40.0, 44.0));
		S->SetWorldLocation(Clay2D::To3D((P + Prev) * 0.5, -80.f));
		S->SetWorldRotation(Clay2D::AngleToRot(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X))));
		S->SetLayer(ClayLayer::BackProp);
		S->SetOpacity(0.55f);
		PipeSprites.Add(S);
		Prev = P;
	}
}

void ATuba::OnEnter(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep)
{
	TryEnter(Cast<AClayPlayer>(Other));
}

void ATuba::TryEnter(AClayPlayer* Player)
{
	if (!Player || Rider.IsValid() || Path.Num() == 0)
	{
		return;
	}
	if (Player->GetBody() <= MaxBody)
	{
		StartRide(Player);
		return;
	}
	// 体型太大（只有喇叭口是平台时才会站在这里）：提示，不重复刷屏
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - TooBigMessageTime > 2.0)
	{
		TooBigMessageTime = Now;
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->ShowMessage(TEXT("太大了，钻不进去……把粘土都吐出来试试"), 2.f);
		}
	}
}

void ATuba::StartRide(AClayPlayer* Player)
{
	Rider = Player;
	RideDistance = 0.f;
	Player->GetCharacterMovement()->DisableMovement();
	Player->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	Player->SetActorEnableCollision(false);
	Player->SetActorHiddenInGame(true); // 在管子里面，看不到
	UE_LOG(LogTemp, Display, TEXT("[Tuba] 钻进大号"));
	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		GM->ShowMessage(TEXT("咻——顺着管道滑下去！"), 1.5f);
	}
}

void ATuba::FinishRide()
{
	AClayPlayer* Player = Rider.Get();
	Rider = nullptr;
	if (!Player)
	{
		return;
	}
	Player->SetActorEnableCollision(true);
	Player->SetActorHiddenInGame(false);
	UCharacterMovementComponent* Move = Player->GetCharacterMovement();
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity = Clay2D::To3D(ExitVelocity);
	UE_LOG(LogTemp, Display, TEXT("[Tuba] 从管道出来 (%.0f, %.0f)"), Player->GetActorLocation().X, Player->GetActorLocation().Z);
	if (bReward && !bRewardTaken)
	{
		// 开窗大号：路过小窗时顺手拿走了里面的奖励，窗户里只剩栏杆
		bRewardTaken = true;
		ClayVfx::SpawnAt(this, ClayVfx::EEffect::Collected, Clay2D::To2D(GetActorLocation()) + FVector2D(FClayLevelArt::Get(TEXT("TubaWin.WindowX"), 85.f), FClayLevelArt::Get(TEXT("TubaWin.WindowZ"), 212.f)));
		if (GreyArt::HasManifestArt(this, TEXT("L2.TubaWinEmpty")))
		{
			BodySprite->SetArt(GreyArt::FromManifest(this, TEXT("L2.TubaWinEmpty"), [this] { return TubaArt(this, 268.f, 480.f); }), FClayLevelArt::Size(TEXT("Tuba"), FVector2D(268.0, 480.0)));
		}
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->OnStarCollected();
		}
	}
}

void ATuba::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AClayPlayer* Player = Rider.Get();
	if (!Player)
	{
		// 站在喇叭口上吐粘土变小：不会再有新的「进入」事件，所以每帧检查一次
		TArray<AActor*> Overlaps;
		EnterTrigger->GetOverlappingActors(Overlaps, AClayPlayer::StaticClass());
		for (AActor* A : Overlaps)
		{
			TryEnter(Cast<AClayPlayer>(A));
		}
		return;
	}
	// 沿路径匀速移动（起点 = 喇叭口）
	RideDistance += 650.f * DeltaSeconds;
	FVector2D Prev = PathStart;
	float Left = RideDistance;
	for (const FVector2D& P : Path)
	{
		const float Seg = (P - Prev).Size();
		if (Left <= Seg)
		{
			const FVector2D Pos = FMath::Lerp(Prev, P, Seg > 0.f ? Left / Seg : 1.f);
			Player->SetActorLocation(Clay2D::To3D(Pos));
			return;
		}
		Left -= Seg;
		Prev = P;
	}
	Player->SetActorLocation(Clay2D::To3D(Path.Last()));
	FinishRide();
}

// ============================================================================
// ALockedDoor
// ============================================================================

ALockedDoor::ALockedDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Root);
	ClayCollision::MakeTrigger(Trigger);
	DoorSprite = CreateSprite(TEXT("DoorSprite"), Root);
	LockSprite = CreateSprite(TEXT("LockSprite"), Root);
}

void ALockedDoor::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	ReadVec2(Json, TEXT("size"), Size);
	bArt = GreyArt::HasManifestArt(this, TEXT("L2.Door"));
	if (bArt)
	{
		Size = FClayLevelArt::Size(TEXT("Door"), Size);
	}
	Size *= Num(Json, TEXT("scale"), 1.0);
	// 原点 = 门的底边中心
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), FClayTuning::Get().FloorZ)));
	Trigger->SetBoxExtent(FVector(Size.X * 0.5f + 30.f, 60.0, Size.Y * 0.5f));
	Trigger->SetRelativeLocation(FVector(0.0, 0.0, Size.Y * 0.5f));
	DoorSprite->SetArt(GreyArt::FromManifest(this, TEXT("L2.Door"), [this] { return GreyArt::ExitDoor(this); }), Size);
	DoorSprite->PlaceBottom(0.f, 0.f, -20.f);
	DoorSprite->SetLayer(ClayLayer::BackProp + 1);
	LockSprite->SetArt(FlatBoxArt(this, TEXT("lock"), 34.f, 40.f, 0xF2D35B, 0xB08E1E, 10.f));
	LockSprite->SetRelativeLocation(FVector(0.0, -15.0, Size.Y * 0.45f));
	LockSprite->SetLayer(ClayLayer::BackProp + 2);
	LockSprite->SetVisibility(!bArt); // 美术图里自带锁
	LabelOffsetZ = -20.f;
}

bool ALockedDoor::IsPlayerNear() const
{
	TArray<AActor*> Overlaps;
	Trigger->GetOverlappingActors(Overlaps, AClayPlayer::StaticClass());
	return Overlaps.Num() > 0;
}

void ALockedDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!GM || bOpen || !IsPlayerNear())
	{
		return;
	}
	GM->SetInteractPrompt(GM->bHasKey ? TEXT("按 E 用钥匙开门") : TEXT("门锁着，需要钥匙"), GetActorLocation() + FVector(0.0, 0.0, Size.Y + 30.f));
}

void ALockedDoor::TryOpen()
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!GM || bOpen || !IsPlayerNear())
	{
		return;
	}
	if (!GM->bHasKey)
	{
		GM->ShowMessage(TEXT("门锁着，先去找钥匙"), 1.5f);
		return;
	}
	bOpen = true;
	// 音乐关的门打开：音符（决策 V3）
	ClayVfx::SpawnAt(this, ClayVfx::EEffect::DoorMusic, Clay2D::To2D(GetActorLocation()) + FVector2D(0.0, Size.Y * 0.5f));
	LockSprite->SetVisibility(false);
	DoorSprite->SetTint(FLinearColor(1.f, 1.f, 0.85f, 0.6f));
	UE_LOG(LogTemp, Display, TEXT("[Door] 用钥匙打开了门"));
	GM->CompleteLevel();
}
