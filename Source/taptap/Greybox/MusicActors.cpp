#include "Greybox/MusicActors.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayLevelArt.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/Level2Actors.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"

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

	/** 摆锤下的音符（没有美术图，决策 M3 / 美术反馈 M1）：紫色八分音符，原点在符头中心 */
	FGreyArt BobArt(const UObject* Ctx, float R)
	{
		const float W = R * 2.f + 20.f, H = R * 2.f + 46.f;
		return Paint(Ctx, FString::Printf(TEXT("music_bob_%d"), (int32)R), W, H, FVector2D(0.5, (R + 6.f) / H), [&](FArtCanvas& C)
		{
			const FVector2f Head(R + 6.f, R + 6.f);
			auto Sdf = [&](const FVector2f& P)
			{
				const float Note = ArtSdf::Ellipse(P, Head, FVector2f(R, R * 0.82f));
				const float Stem = ArtSdf::Box(P, FVector2f(Head.X + R * 0.82f, Head.Y + 22.f), FVector2f(3.f, 22.f), 1.f);
				const float Flag = ArtSdf::Box(P, FVector2f(Head.X + R * 0.82f + 9.f, Head.Y + 38.f), FVector2f(9.f, 4.f), 3.f);
				return FMath::Min(Note, FMath::Min(Stem, Flag));
			};
			C.Shape(Sdf, Hex(0xA9A6E0), Hex(0x5E4FA0), 3.f);
		});
	}

	/** 套圈关03 的滑轨用的把手（"bob": "grip"）：一个圆环形的拉手，原点在中心 */
	FGreyArt GripArt(const UObject* Ctx, float R)
	{
		const float S = R * 2.f + 8.f;
		return Paint(Ctx, FString::Printf(TEXT("music_grip_%d"), (int32)R), S, S, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			auto Sdf = [&](const FVector2f& P) { return FMath::Abs(ArtSdf::Circle(P, FVector2f(S * 0.5f, S * 0.5f), R - 4.f)) - 4.f; };
			C.Shape(Sdf, Hex(0xC9D3DC), Hex(0x55606B), 2.f);
		});
	}

	/** 绳子：细长条，原点在上端 */
	FGreyArt RopeArt(const UObject* Ctx)
	{
		return Paint(Ctx, TEXT("music_rope"), 6.f, 64.f, FVector2D(0.5, 1.0), [&](FArtCanvas& C)
		{
			C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(3.f, 32.f), FVector2f(2.f, 32.f), 1.f); }, Hex(0x5E4FA0));
		});
	}

	/** 轨道上的滑块：小圆 */
	FGreyArt SliderArt(const UObject* Ctx)
	{
		return Paint(Ctx, TEXT("music_slider"), 22.f, 22.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(11.f, 11.f), 8.f); }, Hex(0xF2D35B), Hex(0x8C6E1C), 2.5f);
		});
	}

	AClayPlayer* FirstPlayer(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AClayPlayer>(PC->GetPawn()) : nullptr;
	}
}

// ============================================================================
// AMovingPlatform
// ============================================================================

AMovingPlatform::AMovingPlatform()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	RootComponent = Box;
	// 活动支点：粘土贴上去不黏住（决策 M12），角色站上去跟着走
	ClayCollision::MakeSolid(Box, ClayTags::Support);
	Box->SetMobility(EComponentMobility::Movable);
	Sprite = CreateSprite(TEXT("Sprite"), Box);
}

void AMovingPlatform::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	FString ArtKey = TEXT("L2.Platform");
	Json.TryGetStringField(TEXT("art"), ArtKey);
	const float ArtRotate = Num(Json, TEXT("artRotate"), 0.0);
	FString ArtName;
	ArtKey.Split(TEXT("."), nullptr, &ArtName);
	FVector2D ArtSize = FClayLevelArt::Size(*ArtName, FVector2D(200.0, 30.0));
	if (ArtKey.StartsWith(TEXT("Top.")) && GreyArt::HasManifestArt(this, ArtKey))
	{
		ArtSize = GreyArt::FromManifest(this, ArtKey, [this] { return GreyArt::Platform(this, 200.f, 30.f); }).Size; // 陀螺关借用的图没有量过尺寸，用图片原尺寸
	}
	ArtSize *= Num(Json, TEXT("scale"), 1.0);
	const bool bSideways = FMath::IsNearlyEqual(FMath::Abs(ArtRotate), 90.f);
	if (bSideways)
	{
		ArtSize = FVector2D(ArtSize.Y, ArtSize.X);
	}
	Size = FVector2D(Num(Json, TEXT("w"), ArtSize.X), Num(Json, TEXT("h"), ArtSize.Y));
	ReadVec2(Json, TEXT("from"), From);
	To = From;
	ReadVec2(Json, TEXT("to"), To);
	Speed = FMath::Max(1.0, Num(Json, TEXT("speed"), 120.0));
	Pause = Num(Json, TEXT("pause"), 0.3);
	Delay = Num(Json, TEXT("delay"), 3.0);
	Json.TryGetStringField(TEXT("switch"), SwitchId);
	Alpha = FMath::Clamp((float)Num(Json, TEXT("phase"), 0.0), 0.f, 1.f);
	// "ringPass": true：圆环穿过这块平台（套圈关03 按钮下面的浮动平台，决策 K14）
	if (Bool(Json, TEXT("ringPass"), false))
	{
		Box->SetCollisionResponseToChannel(ClayCollision::RingChannel, ECR_Ignore);
	}

	Box->SetBoxExtent(FVector(Size.X * 0.5f, 60.0, Size.Y * 0.5f));
	SetActorLocation(Clay2D::To3D(FMath::Lerp(From, To, (double)Alpha)));
	FVector2D DrawSize = bSideways ? FVector2D(Size.Y, Size.X) : Size;
	float DrawZ = 0.f;
	// 烟管鱼平台：等比画，站的面对齐碰撞顶（决策 L23）
	if (!bSideways && GreyArt::HasManifestArt(this, ArtKey))
	{
		GreyArt::PlatformArtLayout(ArtKey, Size, DrawSize, DrawZ);
	}
	Sprite->SetArt(GreyArt::FromManifest(this, ArtKey, [this] { return GreyArt::Platform(this, Size.X, Size.Y); }), DrawSize);
	Sprite->SetRelativeLocation(FVector(0.0, Sprite->GetRelativeLocation().Y, DrawZ));
	Sprite->SetRelativeRotation(Clay2D::AngleToRot(bSideways ? ArtRotate : 0.f));
	Sprite->SetLayer(ClayLayer::Prop);
	LabelOffsetZ = -(Size.Y * 0.5f + 18.f);
}

void AMovingPlatform::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Length = FMath::Max((float)FVector2D::Distance(From, To), 1.f);
	const float Step = Speed * DeltaSeconds / Length;

	if (!SwitchId.IsEmpty())
	{
		// 开关控制（决策 M9）：压住 Delay 秒后去目的地，开关空了回原位
		if (!Switch.IsValid())
		{
			if (AClayGameMode* GM = AClayGameMode::Get(this))
			{
				Switch = Cast<ASwitchButton>(GM->FindActorById(SwitchId));
			}
		}
		const bool bPressed = Switch.IsValid() && Switch->IsPressed();
		PressedTime = bPressed ? PressedTime + DeltaSeconds : 0.f;
		const float Target = (bPressed && PressedTime >= Delay) ? 1.f : 0.f;
		if (bPressed && PressedTime >= Delay && PressedTime - DeltaSeconds < Delay)
		{
			UE_LOG(LogTemp, Display, TEXT("[Mover] %s：开关压住 %.0f 秒，开往目的地"), *Label, Delay);
		}
		Alpha = FMath::FInterpConstantTo(Alpha, Target, DeltaSeconds, Speed / Length);
	}
	else if (PauseTimer > 0.f)
	{
		PauseTimer -= DeltaSeconds;
	}
	else
	{
		// 匀速往返（决策 M12）
		Alpha += Dir * Step;
		if (Alpha >= 1.f || Alpha <= 0.f)
		{
			Alpha = FMath::Clamp(Alpha, 0.f, 1.f);
			Dir = -Dir;
			PauseTimer = Pause;
		}
	}
	SetActorLocation(Clay2D::To3D(FMath::Lerp(From, To, (double)Alpha)), false, nullptr, ETeleportType::None);
}

// ============================================================================
// AStaffRail
// ============================================================================

AStaffRail::AStaffRail()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	USceneComponent* Root = CreateRoot();
	StaffSprite = CreateSprite(TEXT("StaffSprite"), Root);
	RopeSprite = CreateSprite(TEXT("RopeSprite"), Root);
	BobSprite = CreateSprite(TEXT("BobSprite"), Root);
	SliderSprite = CreateSprite(TEXT("SliderSprite"), Root);
}

void AStaffRail::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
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
	if (Path.Num() == 0)
	{
		Path.Add(FVector2D::ZeroVector);
	}
	PathLength = 0.f;
	for (int32 i = 1; i < Path.Num(); ++i)
	{
		PathLength += FVector2D::Distance(Path[i - 1], Path[i]);
	}
	Rope = Num(Json, TEXT("rope"), 100.0);
	Amplitude = Num(Json, TEXT("amplitude"), 35.0);
	Period = FMath::Max(0.3, Num(Json, TEXT("period"), 1.8));
	Speed = Num(Json, TEXT("speed"), 220.0);
	ReadVec2(Json, TEXT("release"), ReleaseBoost);
	GrabRadius = Num(Json, TEXT("grab"), 24.0);
	ReturnDelay = Num(Json, TEXT("returnDelay"), 2.0);
	SwingTime = Num(Json, TEXT("phase"), 0.0) * Period;

	// 根在世界原点，精灵直接用关卡坐标摆
	SetActorLocation(FVector::ZeroVector);

	// 五线谱：默认铺在轨道上，宽 = 轨道 + 两头各 120，高按图片比例
	FString ArtKey = TEXT("Top.Staff");
	Json.TryGetStringField(TEXT("art"), ArtKey);
	FVector2D ArtCenter = (Path[0] + Path.Last()) * 0.5 + FVector2D(0.0, 20.0);
	ReadVec2(Json, TEXT("artCenter"), ArtCenter);
	const float ArtW = Num(Json, TEXT("artWidth"), FMath::Abs(Path.Last().X - Path[0].X) + 240.f);
	if (ArtKey == TEXT("zip") && GreyArt::HasManifestArt(this, TEXT("L1.ZipBody")))
	{
		// 带鱼滑索（决策 L27）：鱼尾 + 重复的鱼身 + 鱼头（朝滑行的方向），按关卡物件缩放，图中心对准轨道
		StaffSprite->SetVisibility(false);
		const float K = FClayTuning::Get().ObjectScale;
		auto Fish = [this](const TCHAR* Key) { return GreyArt::FromManifest(this, Key, [this] { return GreyArt::Platform(this, 100.f, 20.f); }); };
		const FGreyArt Tail = Fish(TEXT("L1.ZipTail")), Body = Fish(TEXT("L1.ZipBody")), Head = Fish(TEXT("L1.ZipHead"));
		const bool bRight = Path.Last().X >= Path[0].X; // 鱼头朝滑行方向
		const float H = Body.Size.Y * K;
		const float TailW = Tail.Size.X * K, HeadW = Head.Size.X * K, BodyW = Body.Size.X * K;
		const float Left = ArtCenter.X - ArtW * 0.5f, Right = ArtCenter.X + ArtW * 0.5f;
		auto Piece = [&](const FGreyArt& Art, float X0, float W, float UMax, bool bFlip)
		{
			UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
			S->SetArt(Art, FVector2D(W, H));
			S->SetUVRect(FVector2D(0.0, 0.0), FVector2D(UMax, 1.0));
			S->SetFlipX(bFlip);
			S->SetRelativeLocation(FVector(X0 + W * 0.5f, -80.0, Path[0].Y));
			S->SetLayer(ClayLayer::BackProp);
		};
		// 鱼尾、鱼头各在一头；中间按鱼身宽重复，最后一节按剩下的长度截（每节多盖 1 像素，不露缝）
		Piece(Tail, bRight ? Left : Right - TailW, TailW, 1.f, !bRight);
		Piece(Head, bRight ? Right - HeadW : Left, HeadW, 1.f, !bRight);
		const float B0 = Left + (bRight ? TailW : HeadW) - 1.f, B1 = Right - (bRight ? HeadW : TailW) + 1.f;
		for (float X = B0; X < B1 - 0.5f; X += BodyW - 1.f)
		{
			const float W = FMath::Min(BodyW, B1 - X);
			Piece(Body, X, W, W / BodyW, false);
		}
	}
	else if (Bool(Json, TEXT("artTile"), false) && GreyArt::HasManifestArt(this, ArtKey))
	{
		// 波浪五线谱（决策 R26）：图按关卡物件缩放、原样高度，沿轨道一张接一张铺，最后一张按剩下的长度截
		StaffSprite->SetVisibility(false);
		const float K = FClayTuning::Get().ObjectScale;
		const FGreyArt Staff = GreyArt::FromManifest(this, ArtKey, [this] { return GreyArt::Platform(this, 100.f, 20.f); });
		const FVector2D TileSize = Staff.Size * K;
		const float Left = ArtCenter.X - ArtW * 0.5f, Right = ArtCenter.X + ArtW * 0.5f;
		for (float X = Left; X < Right - 0.5f; X += TileSize.X - 1.f)
		{
			const float W = FMath::Min((float)TileSize.X, Right - X);
			UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
			S->SetArt(Staff, FVector2D(W, TileSize.Y));
			S->SetUVRect(FVector2D(0.0, 0.0), FVector2D(W / TileSize.X, 1.0));
			S->SetRelativeLocation(FVector(X + W * 0.5f, -80.0, ArtCenter.Y));
			S->SetLayer(ClayLayer::BackProp);
		}
		// 飘在五线谱上的装饰音符：同样缩放，从左边开始截到五线谱的长度
		FString NotesKey;
		if (Json.TryGetStringField(TEXT("notes"), NotesKey) && GreyArt::HasManifestArt(this, NotesKey))
		{
			const FGreyArt Notes = GreyArt::FromManifest(this, NotesKey, [this] { return GreyArt::Platform(this, 100.f, 20.f); });
			const FVector2D NS = Notes.Size * K;
			const float W = FMath::Min((float)NS.X, ArtW);
			UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
			S->SetArt(Notes, FVector2D(W, NS.Y));
			S->SetUVRect(FVector2D(0.0, 0.0), FVector2D(W / NS.X, 1.0));
			S->SetRelativeLocation(FVector(Left + W * 0.5f, -79.0, ArtCenter.Y + Num(Json, TEXT("notesY"), 0.0)));
			S->SetLayer(ClayLayer::BackProp, 1.f);
		}
	}
	else if (!ArtKey.IsEmpty() && GreyArt::HasManifestArt(this, ArtKey))
	{
		const FGreyArt Staff = GreyArt::FromManifest(this, ArtKey, [this] { return GreyArt::Platform(this, 100.f, 20.f); });
		const float Aspect = Staff.Size.X > 0.f ? (float)(Staff.Size.Y / Staff.Size.X) : 0.18f;
		StaffSprite->SetArt(Staff, FVector2D(ArtW, ArtW * Aspect));
		StaffSprite->SetRelativeLocation(FVector(ArtCenter.X, -80.0, ArtCenter.Y));
		StaffSprite->SetLayer(ClayLayer::BackProp);
	}
	else
	{
		StaffSprite->SetVisibility(false);
	}

	RopeSprite->SetArt(RopeArt(this), FVector2D(6.0, Rope));
	RopeSprite->SetLayer(ClayLayer::Prop + 4);
	Json.TryGetStringField(TEXT("grabHint"), GrabHint);
	FString BobStyle;
	Json.TryGetStringField(TEXT("bob"), BobStyle);
	BobSprite->SetArt(BobStyle == TEXT("grip") ? GripArt(this, GrabRadius) : BobArt(this, GrabRadius * 0.75f));
	BobSprite->SetLayer(ClayLayer::Prop + 5);
	SliderSprite->SetArt(SliderArt(this));
	SliderSprite->SetLayer(ClayLayer::Prop + 5);
	// 挂钩的图：默认带鱼滑索的挂钩，音乐关用高音谱号（hookArt，决策 R26）
	FString HookKey = TEXT("L1.ZipHook");
	Json.TryGetStringField(TEXT("hookArt"), HookKey);
	bHook = BobStyle == TEXT("hook") && GreyArt::HasManifestArt(this, HookKey);
	if (bHook)
	{
		// 挂钩：顶上的环挂在轨道上，钩子弯的地方就是抓手（绳长 + 抓取半径）
		const FGreyArt Hook = GreyArt::FromManifest(this, HookKey, [this] { return GripArt(this, GrabRadius); });
		HookLen = Rope + GrabRadius;
		BobSprite->SetArt(Hook, FVector2D(HookLen * Hook.Size.X / FMath::Max(Hook.Size.Y, 1.f), HookLen));
		RopeSprite->SetVisibility(false);
		SliderSprite->SetVisibility(false);
		BobSprite->SetLayer(ClayLayer::Player + 1); // 画在角色前面：看起来是角色抓着钩子
	}
	LabelOffsetZ = 0.f;
	UpdateVisual();
}

FVector2D AStaffRail::PointAt(float Distance, FVector2D* OutDir) const
{
	float Left = FMath::Max(Distance, 0.f);
	for (int32 i = 1; i < Path.Num(); ++i)
	{
		const FVector2D Seg = Path[i] - Path[i - 1];
		const float Len = Seg.Size();
		if (Left <= Len || i == Path.Num() - 1)
		{
			if (OutDir)
			{
				*OutDir = Len > 0.f ? Seg / Len : FVector2D(1.0, 0.0);
			}
			return Path[i - 1] + Seg * (Len > 0.f ? FMath::Min(Left / Len, 1.f) : 0.f);
		}
		Left -= Len;
	}
	if (OutDir)
	{
		*OutDir = FVector2D(1.0, 0.0);
	}
	return Path[0];
}

void AStaffRail::PlaceRider(AClayPlayer* Player) const
{
	// 角色吊在音符下面：头顶贴着音符的下沿
	const float HalfH = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector2D Pos = BobPos - FVector2D(0.0, GrabRadius * 0.6f + HalfH);
	Player->SetActorLocation(Clay2D::To3D(Pos), false, nullptr, ETeleportType::TeleportPhysics);
}

void AStaffRail::Grab(AClayPlayer* Player)
{
	Rider = Player;
	EmptyTime = 0.f;
	UCharacterMovementComponent* Move = Player->GetCharacterMovement();
	Move->DisableMovement();
	Move->Velocity = FVector::ZeroVector;
	Player->SetHangingOn(this);
	PlaceRider(Player);
	UE_LOG(LogTemp, Display, TEXT("[Staff] %s：挂上摆锤（滑块 %.0f / %.0f）"), *Label, Slide, PathLength);
	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		GM->ShowMessage(bHintShown ? FString(TEXT("挂上了！")) : GrabHint, 2.f);
	}
	bHintShown = true;
}

void AStaffRail::Release()
{
	AClayPlayer* Player = Rider.Get();
	Rider = nullptr;
	GrabCooldown = 0.6f;
	EmptyTime = 0.f;
	if (!Player)
	{
		return;
	}
	Player->SetHangingOn(nullptr);
	UCharacterMovementComponent* Move = Player->GetCharacterMovement();
	Move->SetMovementMode(MOVE_Falling);
	// 带着摆锤的速度飞出去，再加一点向上的力（决策 M3）；落地前保持水平速度（同 R11）
	const FVector2D V(BobVel.X * ReleaseBoost.X, FMath::Max((float)BobVel.Y, 0.f) + ReleaseBoost.Y);
	Player->LaunchByProp(V);
	UE_LOG(LogTemp, Display, TEXT("[Staff] %s：松手 (%.0f, %.0f)，摆角 %.0f°，滑块 %.0f / %.0f"), *Label, V.X, V.Y, Angle, Slide, PathLength);
}

void AStaffRail::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	GrabCooldown = FMath::Max(0.f, GrabCooldown - DeltaSeconds);

	// ---- 滑块：有人挂着滑向终点；空着一会儿后滑回起点 ----
	AClayPlayer* Player = Rider.Get();
	if (Player && Player->GetHangingOn() != this)
	{
		Rider = nullptr; // 角色被别的东西接管（重置关卡、掉地传送）
		Player = nullptr;
	}
	const float PrevSlide = Slide;
	if (Player)
	{
		Slide = FMath::Min(Slide + Speed * DeltaSeconds, PathLength);
	}
	else
	{
		EmptyTime += DeltaSeconds;
		if (EmptyTime > ReturnDelay)
		{
			Slide = FMath::Max(Slide - Speed * 1.5f * DeltaSeconds, 0.f);
		}
	}
	SlideVel = DeltaSeconds > 0.f ? (Slide - PrevSlide) / DeltaSeconds : 0.f;

	// ---- 摆动：角度 = 振幅 × sin ----
	SwingTime += DeltaSeconds;
	const float W = 2.f * PI / Period;
	const float Rad = FMath::DegreesToRadians(Amplitude) * FMath::Sin(W * SwingTime);
	const float RadVel = FMath::DegreesToRadians(Amplitude) * W * FMath::Cos(W * SwingTime);
	Angle = FMath::RadiansToDegrees(Rad);
	FVector2D Dir;
	const FVector2D Pivot = PointAt(Slide, &Dir);
	BobPos = Pivot + FVector2D(FMath::Sin(Rad), -FMath::Cos(Rad)) * Rope;
	BobVel = FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * (Rope * RadVel) + Dir * SlideVel;
	UpdateVisual();

	const AClayGameMode* GM = AClayGameMode::Get(this);
	auto Held = [GM](const AClayPlayer* P) { return P->IsGrabHeld() || (GM && GM->IsAutoTestGrabHeld()); };
	if (Player)
	{
		if (!Held(Player))
		{
			Release(); // 松开空格就放手（决策 T38）
			return;
		}
		PlaceRider(Player);
		return;
	}

	// ---- 按住空格、碰到音符就抓住（决策 M3、T38） ----
	Player = FirstPlayer(GetWorld());
	if (!Player || GrabCooldown > 0.f || Player->IsHanging() || !Player->GetActorEnableCollision() || !Held(Player))
	{
		return;
	}
	float Radius = 0.f, HalfH = 0.f;
	Player->GetCapsuleComponent()->GetScaledCapsuleSize(Radius, HalfH);
	const FVector2D C = Clay2D::To2D(Player->GetActorLocation());
	// 胶囊 = 竖线段 ± 半径
	const float SegHalf = FMath::Max(HalfH - Radius, 0.f);
	const FVector2D Closest(C.X, FMath::Clamp(BobPos.Y, C.Y - SegHalf, C.Y + SegHalf));
	// 吸附范围比音符本身大一圈（10-19 试玩反馈：加大吸附范围）
	if (FVector2D::Distance(Closest, BobPos) < Radius + GrabRadius * 2.f)
	{
		Grab(Player);
	}
}

void AStaffRail::UpdateVisual()
{
	FVector2D Dir;
	const FVector2D Pivot = PointAt(Slide, &Dir);
	SliderSprite->SetRelativeLocation(FVector(Pivot.X, 10.0, Pivot.Y));
	RopeSprite->SetRelativeLocation(FVector(Pivot.X, 8.0, Pivot.Y));
	RopeSprite->SetRelativeRotation(Clay2D::AngleToRot(Angle));
	if (bHook)
	{
		// 挂钩从轨道垂下来，跟着绳子的角度摆
		const FVector2D Mid = Pivot + Clay2D::Rotate(FVector2D(0.0, -HookLen * 0.5f), Angle);
		BobSprite->SetRelativeLocationAndRotation(FVector(Mid.X, 12.0, Mid.Y), Clay2D::AngleToRot(Angle));
		return;
	}
	BobSprite->SetRelativeLocation(FVector(BobPos.X, 12.0, BobPos.Y));
}
