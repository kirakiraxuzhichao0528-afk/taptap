#include "Top/TopGameMode.h"
#include "TaptapGameInstance.h"
#include "Top/TopActor.h"
#include "Top/TopArt.h"
#include "Top/TopHUD.h"
#include "Top/TopPlayerController.h"
#include "Top/TopTuning.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/ClayUILayout.h"
#include "Misc/ConfigCacheIni.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Engine/World.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogTop, Log, All);

namespace
{
	/** 模拟固定步长：120Hz，帧率高低不影响手感 */
	constexpr float SimStep = 1.f / 120.f;
	constexpr int32 MaxStepsPerFrame = 12;

	constexpr int32 LayerVoid = -300;
	constexpr int32 LayerFloor = -200;
	constexpr int32 LayerWall = -150;
	constexpr int32 LayerShard = -5;
	constexpr int32 LayerWind = -4;
	constexpr int32 LayerPillar = 5;
	constexpr int32 LayerBlade = 30;
	constexpr int32 LayerEnemyBullet = 31;

	constexpr int32 ShardPoolSize = 300;
	constexpr int32 BladePoolSize = 64;
	constexpr int32 WindPoolSize = 48;
	constexpr int32 EnemyBulletPoolSize = 400;
	/** 「比自己小」的界线（和体型对比描边的绿色一致） */
	constexpr float SmallerRatio = 0.87f;

	const FLinearColor PlayerColor(0.32f, 0.58f, 0.92f, 1.f);
	const FLinearColor DummyColor(0.72f, 0.66f, 0.58f, 1.f);
	const FLinearColor ShieldColor(0.5f, 0.85f, 1.f, 0.9f);
	const FLinearColor ShockColor(1.f, 0.6f, 0.3f, 0.9f);

	double Num(const FJsonObject& Obj, const TCHAR* Field, double Default)
	{
		double V = Default;
		Obj.TryGetNumberField(Field, V);
		return V;
	}

	FLinearColor ColorField(const FJsonObject& Obj, const FLinearColor& Default)
	{
		FString Hex;
		if (Obj.TryGetStringField(TEXT("color"), Hex) && !Hex.IsEmpty())
		{
			return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
		}
		return Default;
	}

	/** 稳住时的抗撞质量不参与「谁大谁小」，只影响弹开的速度 */
	float MassShare(const ATop& Self, const ATop& Other)
	{
		return Other.Mass / FMath::Max(Self.Mass + Other.Mass, 0.001f);
	}

	/** 撞比自己小的陀螺，自己几乎不掉（决策 G16） */
	float SizeFactor(const ATop& Self, const ATop& Other)
	{
		const float Ratio = Other.Radius / FMath::Max(Self.Radius, 1.f);
		return FMath::Min(1.f, FMath::Pow(Ratio, FTopTuning::Get().SizeDamageExp));
	}

	bool IsSmaller(const ATop& Other, const ATop& Than)
	{
		return Other.Radius < Than.Radius * SmallerRatio;
	}

	/** 敌人按种类上色：游走绿、追击橙红、弹幕紫、大块头深褐、木桩木色 */
	FLinearColor KindColor(ETopKind Kind)
	{
		uint32 Hex = 0x8FB07A;
		switch (Kind)
		{
		case ETopKind::Chaser: Hex = 0xD8643E; break;
		case ETopKind::Shooter: Hex = 0x9A6CC8; break;
		case ETopKind::Brute: Hex = 0x6B4A3A; break;
		case ETopKind::Boss: Hex = 0xA8243A; break;
		case ETopKind::Dummy: Hex = 0xC9A27A; break;
		default: break;
		}
		return FLinearColor::FromSRGBColor(FColor((Hex >> 16) & 0xFF, (Hex >> 8) & 0xFF, Hex & 0xFF));
	}

	/** 食物的颜色：几种木头 / 漆色随机 */
	FLinearColor FoodColor()
	{
		static const uint32 Palette[] = { 0xC9A27A, 0xA88A6A, 0x8FB07A, 0xB07A5A, 0xA8B07A, 0x9A8FB0, 0xC98F7A, 0x7AA8B0 };
		const uint32 Hex = Palette[FMath::RandRange(0, UE_ARRAY_COUNT(Palette) - 1)];
		return FLinearColor::FromSRGBColor(FColor((Hex >> 16) & 0xFF, (Hex >> 8) & 0xFF, Hex & 0xFF));
	}
}

ATopGameMode::ATopGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true; // 暂停菜单打开时自动测试和消息计时仍要走（同 2D 关卡）
	DefaultPawnClass = ATop::StaticClass();
	PlayerControllerClass = ATopPlayerController::StaticClass();
	HUDClass = ATopHUD::StaticClass();
}

ATopGameMode* ATopGameMode::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? Cast<ATopGameMode>(World->GetAuthGameMode()) : nullptr;
}

FString ATopGameMode::GetLayoutPath() const
{
	return FPaths::ProjectContentDir() / TEXT("Greybox/Level3_Layout.json");
}

bool ATopGameMode::IsScripted() const
{
	return AutoShotTime >= 0.f && FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest"));
}

void ATopGameMode::ShowMessage(const FString& Text, float Duration)
{
	Message = Text;
	MessageTimer = Duration;
}

float ATopGameMode::XpToNext(int32 Level) const
{
	const FTopTuning& T = FTopTuning::Get();
	return T.XpBase + T.XpPerLevel * (Level - 1);
}

float ATopGameMode::PickupRange() const
{
	const ATop* P = PlayerTop.Get();
	if (!P)
	{
		return 0.f;
	}
	float Range = FTopTuning::Get().PickupRadius * TopParts::MagnetRangeMul(P->Star(ETopPart::Magnet));
	// 磁环在磁铁区里更强（G-4）
	if (P->Star(ETopPart::Magnet) > 0)
	{
		for (const FTopZone& Z : Zones)
		{
			if (Z.Type == ETopZoneType::Magnet && Z.Contains(P->Pos))
			{
				Range *= 1.5f;
				break;
			}
		}
	}
	return P->Radius + Range;
}

// ============================================================================
// 关卡构建
// ============================================================================

void ATopGameMode::StartPlay()
{
	if (!bBuilt)
	{
		BuildLevel();
	}
	Super::StartPlay();
	SetupCamera();
	UpdateCamera(0.f, true);
	FParse::Value(FCommandLine::Get(), TEXT("GreyboxShot="), AutoShotTime);
	if (UGameplayStatics::HasOption(OptionsString, TEXT("GreyboxLevel")))
	{
		ShowMessage(TEXT("陀螺关（F2 回到引导关）"), 2.f);
	}
	BeginRunFlow();
}

void ATopGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!bBuilt)
	{
		BuildLevel();
	}
	if (!NewPlayer)
	{
		return;
	}
	ATop* Top = SpawnTop((int32)ETopKind::Player, FTopTuning::Get().PlayerRadius, PlayerColor, SpawnPoint);
	if (Top)
	{
		PlayerTop = Top;
		NewPlayer->Possess(Top);
	}
	bPlayerDownShown = false;
}

TSharedPtr<FJsonObject> ATopGameMode::LoadLayout()
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (FFileHelper::LoadFileToString(Text, *GetLayoutPath()))
	{
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			UE_LOG(LogTop, Error, TEXT("布局 JSON 解析失败：%s"), *Reader->GetErrorMessage());
			ShowMessage(FString::Printf(TEXT("布局 JSON 解析失败：%s"), *Reader->GetErrorMessage()), 8.f);
			Root.Reset();
		}
	}
	else
	{
		UE_LOG(LogTop, Error, TEXT("找不到布局文件 %s"), *GetLayoutPath());
		ShowMessage(FString::Printf(TEXT("找不到布局文件 %s"), *GetLayoutPath()), 8.f);
	}
	return Root;
}

ATop* ATopGameMode::SpawnTop(int32 KindIndex, float Radius, const FLinearColor& Color, const FVector2D& Pos)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATop* Top = GetWorld()->SpawnActor<ATop>(ATop::StaticClass(), FTransform(Clay2D::To3D(Pos)), Params);
	if (Top)
	{
		Top->Init((ETopKind)KindIndex, Radius, Color, Pos);
		Tops.Add(Top);
		LevelActors.Add(Top);
	}
	return Top;
}

void ATopGameMode::BuildLevel()
{
	bBuilt = true;
	if (UGreyboxArtSubsystem* Art = UGreyboxArtSubsystem::Get(this))
	{
		Art->ReloadManifest();
	}
	// HUD 布局：套关卡2 全屏稿（决策 G32）
	FClayUILayout::Reload(TEXT("Art/UILayout_L2.json"));
	TutorialPage = -1;
	IntroTimer = -1.f;
	bFailScreen = false;
	FailDelay = -1.f;
	const TSharedPtr<FJsonObject> Root = LoadLayout();
	const TSharedPtr<FJsonObject>* TuningJson = nullptr;
	FTopTuning::Get().LoadFromJson(Root.IsValid() && Root->TryGetObjectField(TEXT("tuning"), TuningJson) ? *TuningJson : nullptr);
	const FTopTuning& T = FTopTuning::Get();
	const float W = T.ArenaWidth, H = T.ArenaHeight;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto Prop = [&](const FGreyArt& Art, const FVector2D& Center, const FVector2D& Size, int32 Layer, const FLinearColor& Tint) -> ATopProp*
	{
		ATopProp* P = GetWorld()->SpawnActor<ATopProp>(ATopProp::StaticClass(), FTransform(Clay2D::To3D(Center)), Params);
		if (P)
		{
			P->GetSprite()->SetArt(Art, Size);
			P->GetSprite()->SetLayer(Layer);
			P->GetSprite()->SetTint(Tint);
			LevelActors.Add(P);
		}
		return P;
	};

	// 场地外：深色
	Prop(TopArt::Solid(this), FVector2D(W * 0.5f, H * 0.5f), FVector2D(W + 6000.f, H + 6000.f), LayerVoid, FLinearColor(0.12f, 0.09f, 0.08f, 1.f));
	// 地面：512 的木纹贴片铺满
	const FGreyArt Tile = TopArt::FloorTile(this);
	for (float X = 0.f; X < W; X += 512.f)
	{
		for (float Y = 0.f; Y < H; Y += 512.f)
		{
			const float Tw = FMath::Min(512.f, W - X), Th = FMath::Min(512.f, H - Y);
			if (ATopProp* P = Prop(Tile, FVector2D(X + Tw * 0.5f, Y + Th * 0.5f), FVector2D(Tw, Th), LayerFloor, FLinearColor::White))
			{
				// 边上不满一块的只显示贴图的一部分，木纹不被拉伸
				P->GetSprite()->SetUVRect(FVector2D(0.0, 1.0 - Th / 512.0), FVector2D(Tw / 512.0, 1.0));
			}
		}
	}
	// 围墙
	const float Wall = 40.f;
	const FLinearColor WallColor(0.36f, 0.24f, 0.18f, 1.f);
	Prop(TopArt::Solid(this), FVector2D(W * 0.5f, -Wall * 0.5f), FVector2D(W + Wall * 2.f, Wall), LayerWall, WallColor);
	Prop(TopArt::Solid(this), FVector2D(W * 0.5f, H + Wall * 0.5f), FVector2D(W + Wall * 2.f, Wall), LayerWall, WallColor);
	Prop(TopArt::Solid(this), FVector2D(-Wall * 0.5f, H * 0.5f), FVector2D(Wall, H), LayerWall, WallColor);
	Prop(TopArt::Solid(this), FVector2D(W + Wall * 0.5f, H * 0.5f), FVector2D(Wall, H), LayerWall, WallColor);

	Pillars.Reset();
	Zones.Reset();
	Shards.Reset();
	Bullets.Reset();
	Puffs.Reset();
	Offers.Reset();
	bChoosing = false;
	Kills = 0;
	Boss = nullptr;
	bBossSpawned = bDuel = bResultScreen = bFreePlay = false;
	Popups.Reset();
	MashTimes.Reset();
	ClearTime = 0.f;
	SpawnPoint = FVector2D(W * 0.5f, H * 0.5f);
	if (Root.IsValid())
	{
		const TSharedPtr<FJsonObject>* SpawnJson = nullptr;
		if (Root->TryGetObjectField(TEXT("spawn"), SpawnJson))
		{
			SpawnPoint = FVector2D(Num(**SpawnJson, TEXT("x"), SpawnPoint.X), Num(**SpawnJson, TEXT("y"), SpawnPoint.Y));
		}
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Root->TryGetArrayField(TEXT("pillars"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject>* Obj = nullptr;
				if (V->TryGetObject(Obj))
				{
					FTopPillar P;
					P.Pos = FVector2D(Num(**Obj, TEXT("x"), 0.0), Num(**Obj, TEXT("y"), 0.0));
					P.Radius = Num(**Obj, TEXT("r"), 60.0);
					Pillars.Add(P);
					Prop(TopArt::Pillar(this, P.Radius), P.Pos, FVector2D::ZeroVector, LayerPillar, FLinearColor::White);
				}
			}
		}
		// 场地区块（G-4，决策 G28）：固定布局；"clef" 是高音谱号保险杠（碰撞体，放进 Pillars）
		if (Root->TryGetArrayField(TEXT("zones"), List))
		{
			auto MakeProp = [&](const FGreyArt& Art, const FVector2D& Center, const FVector2D& Size, float Angle, int32 Layer, const FLinearColor& Tint) -> ATopProp*
			{
				ATopProp* P = Prop(Art, Center, Size, Layer, Tint);
				if (P)
				{
					P->SetActorRotation(Clay2D::AngleToRot(Angle));
				}
				return P;
			};
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject>* Obj = nullptr;
				if (!V->TryGetObject(Obj))
				{
					continue;
				}
				FString TypeName;
				(*Obj)->TryGetStringField(TEXT("type"), TypeName);
				if (TypeName.Equals(TEXT("clef"), ESearchCase::IgnoreCase))
				{
					FTopPillar P;
					P.Pos = FVector2D(Num(**Obj, TEXT("x"), 0.0), Num(**Obj, TEXT("y"), 0.0));
					P.Radius = Num(**Obj, TEXT("r"), 55.0);
					P.bBumper = true;
					// 谱号是竖着的，碰撞圆在底部那个圈上
					const FGreyArt Clef = UGreyboxArtSubsystem::Get(this) ? UGreyboxArtSubsystem::Get(this)->FindArt(TEXT("Top.Clef")) : FGreyArt();
					const float ClefH = P.Radius * 3.6f;
					P.PropSize = Clef.Texture ? FVector2D(ClefH * Clef.Size.X / FMath::Max(Clef.Size.Y, 1.0), ClefH) : FVector2D(P.Radius * 2.f, P.Radius * 2.f);
					P.Prop = Prop(Clef.Texture ? Clef : TopArt::Pillar(this, P.Radius), P.Pos + FVector2D(0.0, Clef.Texture ? ClefH * 0.28f : 0.f), P.PropSize, LayerPillar, Clef.Texture ? FLinearColor::White : FLinearColor(1.f, 0.85f, 0.4f, 1.f));
					Pillars.Add(P);
					continue;
				}
				ETopZoneType Type;
				if (!TopZones::ParseType(TypeName, Type))
				{
					UE_LOG(LogTop, Warning, TEXT("未知区块类型：%s"), *TypeName);
					continue;
				}
				FTopZone Z = TopZones::FromJson(**Obj, Type);
				TopZones::BuildVisual(Z, this, MakeProp);
				// 收音机本身是个障碍
				if (Type == ETopZoneType::Speaker)
				{
					FTopPillar P;
					P.Pos = Z.Pos;
					P.Radius = Z.Radius;
					Pillars.Add(P);
				}
				Zones.Add(MoveTemp(Z));
			}
		}
		if (Root->TryGetArrayField(TEXT("dummies"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject>* Obj = nullptr;
				if (V->TryGetObject(Obj))
				{
					const float R = Num(**Obj, TEXT("r"), 40.0);
					if (ATop* Top = SpawnTop((int32)ETopKind::Dummy, R, ColorField(**Obj, DummyColor), FVector2D(Num(**Obj, TEXT("x"), 0.0), Num(**Obj, TEXT("y"), 0.0))))
					{
						Top->MaxSpin = Top->Spin = FoodSpinFor(R, T.PlayerRadius);
					}
				}
			}
		}
	}

	Fx = GetWorld()->SpawnActor<ATopFx>(ATopFx::StaticClass(), FTransform::Identity, Params);
	LevelActors.Add(Fx);
	auto Pool = [&](const FGreyArt& Art, int32 Count, int32 Layer)
	{
		ATopSpritePool* P = GetWorld()->SpawnActor<ATopSpritePool>(ATopSpritePool::StaticClass(), FTransform::Identity, Params);
		if (P)
		{
			P->Setup(Art, Count, Layer);
			LevelActors.Add(P);
		}
		return P;
	};
	ShardPool = Pool(TopArt::Shard(this), ShardPoolSize, LayerShard);
	BladePool = Pool(TopArt::Blade(this), BladePoolSize, LayerBlade);
	WindPool = Pool(TopArt::WindPuff(this), WindPoolSize, LayerWind);
	EnemyBulletPool = Pool(TopArt::EnemyBullet(this), EnemyBulletPoolSize, LayerEnemyBullet);

	// 敌人补满（第 0 档的数量）
	PlayTime = 0.f;
	const int32 Want = FMath::RoundToInt(T.PopBase);
	for (int32 i = 0; i < Want * 2 && GetEnemyCount() < Want; ++i)
	{
		SpawnEnemy();
	}
	UE_LOG(LogTop, Display, TEXT("[Top] 场地 %.0fx%.0f，%d 根立柱，%d 只陀螺"), W, H, Pillars.Num(), Tops.Num());
}

void ATopGameMode::DestroyLevel()
{
	for (const TWeakObjectPtr<AActor>& A : LevelActors)
	{
		if (A.IsValid())
		{
			A->Destroy();
		}
	}
	LevelActors.Reset();
	Tops.Reset();
	Pillars.Reset();
	Zones.Reset();
	Shards.Reset();
	Bullets.Reset();
	Puffs.Reset();
	Offers.Reset();
	CardRects.Reset();
	bChoosing = false;
	PlayerTop = nullptr;
	Fx = nullptr;
	ShardPool = BladePool = WindPool = EnemyBulletPool = nullptr;
	bBuilt = false;
}

void ATopGameMode::ResetLevel()
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC)
	{
		PC->UnPossess();
	}
	DestroyLevel();
	BuildLevel();
	if (PC)
	{
		RestartPlayer(PC);
		if (Camera)
		{
			PC->SetViewTarget(Camera);
		}
	}
	UpdateCamera(0.f, true);
	SimAccumulator = 0.f;
	ShakeAmp = 0.f;
	MessageTimer = 0.f;
	BeginRunFlow();
}

// ============================================================================
// 敌人：种类、刷怪、难度（G-3，决策 G20～G22）
// ============================================================================

int32 ATopGameMode::GetTier() const
{
	const FTopTuning& T = FTopTuning::Get();
	return FMath::Clamp(FMath::FloorToInt(PlayTime / FMath::Max(T.TierSeconds, 1.f)), 0, (int32)T.MaxTier);
}

int32 ATopGameMode::GetEnemyCount() const
{
	int32 N = 0;
	for (const TWeakObjectPtr<ATop>& W : Tops)
	{
		N += W.IsValid() && W->IsEnemy() && W->IsAlive() ? 1 : 0;
	}
	return N;
}

float ATopGameMode::FoodSpinFor(float Radius, float PlayerRadius) const
{
	// 按和玩家的体型比算，玩家长大后新刷的敌人也是「小的一两下、一样大的五六下」
	const float Ratio = Radius / FMath::Max(PlayerRadius, 1.f);
	return FMath::Max(60.f, FTopTuning::Get().DummySpinPerMass * Ratio * Ratio);
}

ETopKind ATopGameMode::PickEnemyKind() const
{
	// 比例从第 0 档的 70 / 15 / 10 / 5 线性变到最高档的 35 / 25 / 25 / 15
	const FTopTuning& T = FTopTuning::Get();
	const float K = T.MaxTier > 0.f ? GetTier() / T.MaxTier : 1.f;
	const float W[4] = { FMath::Lerp(70.f, 35.f, K), FMath::Lerp(15.f, 25.f, K), FMath::Lerp(10.f, 25.f, K), FMath::Lerp(5.f, 15.f, K) };
	const ETopKind Kinds[4] = { ETopKind::Wanderer, ETopKind::Chaser, ETopKind::Shooter, ETopKind::Brute };
	float R = FMath::FRand() * (W[0] + W[1] + W[2] + W[3]);
	for (int32 i = 0; i < 4; ++i)
	{
		if (R < W[i])
		{
			return Kinds[i];
		}
		R -= W[i];
	}
	return ETopKind::Wanderer;
}

ATop* ATopGameMode::SpawnEnemy(int32 KindOverride)
{
	const FTopTuning& T = FTopTuning::Get();
	const ATop* P = PlayerTop.Get();
	const FVector2D Ref = P ? P->Pos : SpawnPoint;
	const float PlayerR = P ? P->Radius : T.PlayerRadius;
	const ETopKind Kind = KindOverride >= 0 ? (ETopKind)KindOverride : PickEnemyKind();

	// 体型（× 玩家半径）、转速倍数、碎片倍数、颜色
	float Ratio = 1.f, SpinMul = 1.f, ShardMul = 1.f;
	switch (Kind)
	{
	case ETopKind::Chaser: Ratio = FMath::FRandRange(0.8f, 1.15f); SpinMul = 1.3f; ShardMul = 1.5f; break;
	case ETopKind::Shooter: Ratio = FMath::FRandRange(0.6f, 0.9f); SpinMul = 0.9f; ShardMul = 1.5f; break;
	case ETopKind::Brute: Ratio = FMath::FRandRange(1.4f, 2.2f); SpinMul = 1.6f; ShardMul = 2.f; break;
	case ETopKind::Dummy: Ratio = 1.f; break;
	default: Ratio = FMath::FRandRange(0.45f, 0.85f); break;
	}
	// 半径取偶数，贴图缓存不会无限增长
	const float R = FMath::Max(18.f, 2.f * FMath::RoundToFloat(PlayerR * Ratio * 0.5f));
	const FLinearColor Color = KindColor(Kind);

	for (int32 Try = 0; Try < 30; ++Try)
	{
		const float Ang = FMath::FRandRange(0.f, 2.f * PI);
		// 镜头拉远后刷得也更远，不在画面里凭空冒出来
		const float Dist = FMath::FRandRange(T.FoodMinDist, T.FoodMaxDist) * FMath::Max(1.f, CamViewWidth / FMath::Max(T.CamWidth, 1.f));
		FVector2D Pos = Ref + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * Dist;
		if (Pos.X < R + 60.f || Pos.X > T.ArenaWidth - R - 60.f || Pos.Y < R + 60.f || Pos.Y > T.ArenaHeight - R - 60.f)
		{
			continue;
		}
		bool bBlocked = false;
		for (const FTopPillar& Pi : Pillars)
		{
			bBlocked |= FVector2D::Distance(Pi.Pos, Pos) < Pi.Radius + R + 40.f;
		}
		for (const TWeakObjectPtr<ATop>& O : Tops)
		{
			bBlocked |= O.IsValid() && FVector2D::Distance(O->Pos, Pos) < O->Radius + R + 40.f;
		}
		if (bBlocked)
		{
			continue;
		}
		ATop* Top = SpawnTop((int32)Kind, R, Color, Pos);
		if (Top)
		{
			Top->MaxSpin = Top->Spin = FoodSpinFor(R, PlayerR) * SpinMul * (1.f + T.SpinPerTier * GetTier());
			Top->ShardMul = ShardMul;
			Top->WanderTarget = Pos;
			Top->OrbitSign = FMath::RandBool() ? 1.f : -1.f;
			Top->Pattern = (uint8)FMath::RandRange(0, 2);
			Top->FireTimer = FMath::FRandRange(0.f, T.FireInterval);
			Top->ChargeCooldown = FMath::FRandRange(0.5f, T.ChargeCooldown);
		}
		return Top;
	}
	return nullptr;
}

void ATopGameMode::MaintainPopulation()
{
	const FTopTuning& T = FTopTuning::Get();
	const ATop* P = PlayerTop.Get();
	for (int32 i = Tops.Num() - 1; i >= 0; --i)
	{
		ATop* Top = Tops[i].Get();
		if (!Top)
		{
			Tops.RemoveAt(i);
			continue;
		}
		if (Top->IsPlayer())
		{
			continue;
		}
		// 倒下的过一会儿删掉；离玩家太远的敌人回收（换到玩家附近重刷）
		const bool bDeadGone = !Top->IsAlive() && Top->RespawnTimer <= 0.f;
		const bool bTooFar = Top->IsEnemy() && Top->Kind != ETopKind::Boss && P && FVector2D::Distance(Top->Pos, P->Pos) > T.DespawnDist * FMath::Max(1.f, CamViewWidth / FMath::Max(T.CamWidth, 1.f));
		if (bDeadGone || bTooFar)
		{
			Top->Destroy();
			Tops.RemoveAt(i);
		}
	}
	// 一帧最多补 2 只，避免卡顿
	const int32 Cap = FMath::RoundToInt(T.PopBase + T.PopPerTier * GetTier());
	for (int32 i = 0; i < 2 && !bTestNoSpawn && GetEnemyCount() < Cap; ++i)
	{
		SpawnEnemy();
	}
}

// ============================================================================
// 镜头
// ============================================================================

void ATopGameMode::SetupCamera()
{
	const FTopTuning& T = FTopTuning::Get();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// 和 2D 关卡一样：相机在 +Y 看向 -Y，屏幕右 = +X，屏幕上 = +Z
	Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(SpawnPoint.X, 3000.f, SpawnPoint.Y), FRotator(0.f, -90.f, 0.f), Params);
	if (!Camera)
	{
		return;
	}
	UCameraComponent* Cam = Camera->GetCameraComponent();
	Cam->SetProjectionMode(ECameraProjectionMode::Orthographic);
	Cam->SetOrthoWidth(T.CamWidth);
	Cam->SetAutoCalculateOrthoPlanes(false);
	Cam->SetOrthoNearClipPlane(1.f);
	Cam->SetOrthoFarClipPlane(10000.f);
	Cam->SetAspectRatio(16.f / 9.f);
	Cam->SetConstraintAspectRatio(true);

	// 关掉会改变颜色的后处理，让程序绘制的颜色原样显示（同 2D 关卡）
	FPostProcessSettings& PP = Cam->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = FClaySettings::Get().BrightnessExposure();
	PP.bOverride_ToneCurveAmount = true;
	PP.ToneCurveAmount = 0.f;
	PP.bOverride_ExpandGamut = true;
	PP.ExpandGamut = 0.f;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = 0.f;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.f;
	PP.bOverride_SceneFringeIntensity = true;
	PP.SceneFringeIntensity = 0.f;
	PP.bOverride_LensFlareIntensity = true;
	PP.LensFlareIntensity = 0.f;
	PP.bOverride_FilmGrainIntensity = true;
	PP.FilmGrainIntensity = 0.f;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.f;
	PP.bOverride_LocalExposureHighlightContrastScale = true;
	PP.LocalExposureHighlightContrastScale = 1.f;
	PP.bOverride_LocalExposureShadowContrastScale = true;
	PP.LocalExposureShadowContrastScale = 1.f;
	Cam->PostProcessBlendWeight = 1.f;

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetViewTarget(Camera);
	}
}

void ATopGameMode::UpdateCamera(float DeltaSeconds, bool bSnap)
{
	const FTopTuning& T = FTopTuning::Get();
	// 自动测试的俯瞰截图：整张地图
	if (TestCamWidth > 0.f)
	{
		CamPos = FVector2D(T.ArenaWidth * 0.5f, T.ArenaHeight * 0.5f);
		CamViewWidth = TestCamWidth;
		if (Camera)
		{
			Camera->SetActorLocation(FVector(CamPos.X, 3000.f, CamPos.Y));
			Camera->GetCameraComponent()->SetOrthoWidth(CamViewWidth);
		}
		return;
	}
	FVector2D Target = SpawnPoint;
	if (const ATop* P = PlayerTop.Get())
	{
		Target = P->Pos + (P->IsAlive() ? P->Vel * T.CamLookAhead : FVector2D::ZeroVector);
	}
	// 咬合：镜头推到两只陀螺中间（决策 G11）
	if (bDuel)
	{
		Target = DuelCenter;
	}
	const float Follow = bDuel ? 8.f : T.CamSmooth;
	CamPos = bSnap ? Target : CamPos + (Target - CamPos) * (1.f - FMath::Exp(-Follow * DeltaSeconds));

	// 玩家越大，镜头拉得越远；咬合时拉近
	const ATop* Pl = PlayerTop.Get();
	const float Growth = Pl ? Pl->Radius / FMath::Max(T.PlayerRadius, 1.f) - 1.f : 0.f;
	const float WantWidth = T.CamWidth * (1.f + T.CamZoomPerGrowth * FMath::Max(Growth, 0.f)) * (bDuel ? T.DuelZoom : 1.f);
	CamViewWidth = bSnap ? WantWidth : CamViewWidth + (WantWidth - CamViewWidth) * (1.f - FMath::Exp(-(bDuel ? 6.f : 2.f) * DeltaSeconds));

	// 镜头不超出场地太多（场地比画面小时就居中）
	const float HalfW = CamViewWidth * 0.5f, HalfH = CamViewWidth * 9.f / 32.f, Margin = 120.f;
	auto ClampAxis = [Margin](double V, float Half, float Size)
	{
		const float Lo = Half - Margin, Hi = Size - Half + Margin;
		return Lo > Hi ? Size * 0.5 : FMath::Clamp(V, (double)Lo, (double)Hi);
	};
	CamPos.X = ClampAxis(CamPos.X, HalfW, T.ArenaWidth);
	CamPos.Y = ClampAxis(CamPos.Y, HalfH, T.ArenaHeight);

	ShakeAmp *= FMath::Exp(-10.f * DeltaSeconds);
	const FVector2D Shake = ShakeAmp > 0.3f ? FVector2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)) * ShakeAmp : FVector2D::ZeroVector;
	if (Camera)
	{
		Camera->SetActorLocation(FVector(CamPos.X + Shake.X, 3000.f, CamPos.Y + Shake.Y));
		Camera->GetCameraComponent()->SetOrthoWidth(CamViewWidth);
	}
}

// ============================================================================
// 每帧
// ============================================================================

void ATopGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (MessageTimer > 0.f)
	{
		MessageTimer -= DeltaSeconds;
	}
	TickAutoTest(DeltaSeconds);
	// 暂停菜单打开：世界停住，这里也不推进
	if (GetWorld()->IsPaused())
	{
		return;
	}

	ATop* P = PlayerTop.Get();
	// 经验够了 → 暂停，三选一（决策 G6）
	if (!IsFrozen() && !bDuel && P && P->IsAlive() && P->Level < FTopTuning::Get().MaxLevel && P->Xp >= XpToNext(P->Level))
	{
		MakeOffers();
	}
	// 满级 → Boss 出场（自由模式不再出，决策 G24、G27）
	if (!IsFrozen() && !bBossSpawned && !bFreePlay && P && P->IsAlive() && P->Level >= FTopTuning::Get().MaxLevel)
	{
		SpawnBoss();
	}
	// 咬合：场上其他东西全停，只演两只陀螺
	if (bDuel)
	{
		TickDuel(DeltaSeconds);
		return;
	}
	// 选卡、完成界面时整个场地停住（火花也停）
	// 开场水泡计时（用真实时间）
	if (IntroTimer >= 0.f)
	{
		IntroTimer += DeltaSeconds;
		if (IntroTimer >= IntroHold + IntroShrink)
		{
			IntroTimer = -1.f;
		}
	}
	const bool bFrozen = IsFrozen();
	if (Fx)
	{
		Fx->CustomTimeDilation = bFrozen ? 0.f : 1.f;
	}
	const float SimDt = bFrozen ? 0.f : DeltaSeconds;
	if (!bFrozen)
	{
		SimAccumulator = FMath::Min(SimAccumulator + DeltaSeconds, SimStep * MaxStepsPerFrame);
		while (SimAccumulator >= SimStep)
		{
			StepSim(SimStep);
			SimAccumulator -= SimStep;
		}
		// 自由模式难度停在当前档（决策 G27）
		if (P && P->IsAlive() && !bFreePlay)
		{
			PlayTime += DeltaSeconds;
		}
		MaintainPopulation();
	}

	const float PlayerRadius = P ? P->Radius : FTopTuning::Get().PlayerRadius;
	for (const TWeakObjectPtr<ATop>& Top : Tops)
	{
		if (Top.IsValid())
		{
			Top->UpdateVisual(SimDt, PlayerRadius, true);
		}
	}
	RenderPools();
	// 倒下 → 1.5 秒后失败界面（决策 G34）
	if (P && !P->IsAlive() && !bFailScreen && FailDelay < 0.f)
	{
		FailDelay = 1.5f;
	}
	if (FailDelay >= 0.f && !bFailScreen)
	{
		FailDelay -= DeltaSeconds;
		if (FailDelay < 0.f)
		{
			bFailScreen = true;
		}
	}
	UpdateCamera(SimDt, false);
}

void ATopGameMode::RenderPools()
{
	const FTopTuning& T = FTopTuning::Get();
	const float Now = GetWorld()->GetTimeSeconds();
	// 区块画面（G-4）
	for (FTopZone& Z : Zones)
	{
		TopZones::RenderVisual(Z, Now);
	}
	// 高音谱号被撞时弹一下
	for (FTopPillar& Pi : Pillars)
	{
		if (Pi.bBumper && Pi.Prop.IsValid())
		{
			Pi.Flash = FMath::Max(0.f, Pi.Flash - GetWorld()->GetDeltaSeconds() * 4.f);
			Pi.Prop->SetActorScale3D(FVector(1.f + 0.15f * Pi.Flash));
		}
	}
	if (ShardPool)
	{
		int32 N = 0;
		for (const FTopShard& S : Shards)
		{
			// 快消失时闪烁
			const bool bBlink = S.Life < T.ShardBlink && FMath::Frac(Now * 4.f) < 0.4f;
			ShardPool->Place(N++, S.Pos, 1.f, Now * 90.f + S.Pos.X, FLinearColor(1.f, 1.f, 1.f, bBlink ? 0.25f : 1.f));
			if (N >= ShardPool->Num())
			{
				break;
			}
		}
		ShardPool->HideFrom(N);
	}
	if (BladePool)
	{
		int32 N = 0;
		for (const FTopBullet& B : Bullets)
		{
			if (B.bFromPlayer)
			{
				BladePool->Place(N++, B.Pos, 1.f, B.Angle, FLinearColor::White);
			}
		}
		// 刃旋风：3 片绕身体转
		const ATop* P = PlayerTop.Get();
		if (P && P->IsAlive() && P->Loadout.Is5(ETopPart::Blade))
		{
			for (int32 i = 0; i < 3; ++i)
			{
				const float A = P->OrbitAngle + i * 120.f;
				const FVector2D Dir(FMath::Cos(FMath::DegreesToRadians(A)), FMath::Sin(FMath::DegreesToRadians(A)));
				// 刀尖朝转动方向（顺时针 = 切线方向 -90°）
				BladePool->Place(N++, P->Pos + Dir * (P->Radius + T.OrbitPad), FMath::Max(1.3f, P->Radius / 45.f), A - 90.f, FLinearColor::White);
			}
		}
		BladePool->HideFrom(N);
	}
	if (EnemyBulletPool)
	{
		// 敌人弹幕：贴图的亮球半径 8，画成碰撞半径的约 1.3 倍（看得清，判定比看到的小一圈，躲起来不憋屈）
		int32 N = 0;
		for (const FTopBullet& B : Bullets)
		{
			if (!B.bFromPlayer && N < EnemyBulletPool->Num())
			{
				EnemyBulletPool->Place(N++, B.Pos, B.Radius / 6.f, 0.f, FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(B.Life * 4.f, 0.f, 1.f)));
			}
		}
		EnemyBulletPool->HideFrom(N);
	}
	if (WindPool)
	{
		int32 N = 0;
		for (const FTopPuff& Pf : Puffs)
		{
			const float K = FMath::Clamp(Pf.Life / FMath::Max(T.WindLife, 0.01f), 0.f, 1.f);
			WindPool->Place(N++, Pf.Pos, 0.6f + 0.8f * (1.f - K), 0.f, FLinearColor(1.f, 1.f, 1.f, K));
			if (N >= WindPool->Num())
			{
				break;
			}
		}
		WindPool->HideFrom(N);
	}
}

// ============================================================================
// 成长：经验、三选一（决策 G6、G15、G18）
// ============================================================================

void ATopGameMode::AddXp(float Amount)
{
	ATop* P = PlayerTop.Get();
	if (P && P->Level < FTopTuning::Get().MaxLevel)
	{
		P->Xp += Amount;
	}
}

void ATopGameMode::MakeOffers()
{
	ATop* P = PlayerTop.Get();
	if (!P)
	{
		return;
	}
	// 加权抽 3 张不重复：已装没满星的（升星）权重 3，空槽能装的 2，要替换别的 1
	struct FCand { ETopPart Part; float Weight; bool bEmptySlot; };
	TArray<FCand> Cands;
	bool bAnyEmpty = false;
	for (int32 i = 0; i < (int32)ETopPart::Count; ++i)
	{
		const ETopPart Part = (ETopPart)i;
		const int32 Star = P->Star(Part);
		if (Star >= FTopLoadout::MaxStar)
		{
			continue;
		}
		const bool bEmpty = P->Loadout.IsSlotEmpty(TopParts::SlotOf(Part));
		bAnyEmpty |= bEmpty;
		Cands.Add({ Part, Star > 0 ? 3.f : bEmpty ? 2.f : 1.f, bEmpty });
	}
	auto Take = [&Cands](bool bOnlyEmpty) -> int32
	{
		float Sum = 0.f;
		for (const FCand& C : Cands)
		{
			Sum += (!bOnlyEmpty || C.bEmptySlot) ? C.Weight : 0.f;
		}
		if (Sum <= 0.f)
		{
			return -1;
		}
		float R = FMath::FRand() * Sum;
		for (int32 i = 0; i < Cands.Num(); ++i)
		{
			const float W = (!bOnlyEmpty || Cands[i].bEmptySlot) ? Cands[i].Weight : 0.f;
			if (R < W)
			{
				return i;
			}
			R -= W;
		}
		return -1;
	};
	TArray<ETopPart> Picked;
	// 有空槽时保证至少一张能装进空槽（前几次升级先把槽装满）
	if (bAnyEmpty)
	{
		const int32 I = Take(true);
		if (I >= 0)
		{
			Picked.Add(Cands[I].Part);
			Cands.RemoveAt(I);
		}
	}
	while (Picked.Num() < 3 && Cands.Num() > 0)
	{
		const int32 I = Take(false);
		if (I < 0)
		{
			break;
		}
		Picked.Add(Cands[I].Part);
		Cands.RemoveAt(I);
	}
	// 卡片顺序打乱，保证的那张不总在第一个
	for (int32 i = Picked.Num() - 1; i > 0; --i)
	{
		Picked.Swap(i, FMath::RandRange(0, i));
	}

	Offers.Reset();
	for (const ETopPart Part : Picked)
	{
		FTopOffer O;
		O.Part = Part;
		O.FromStar = P->Star(Part);
		O.bReplace = P->Loadout.WouldReplace(Part, O.Old, O.OldStar);
		Offers.Add(O);
	}
	if (Offers.Num() == 0)
	{
		// 全部满星：直接升级
		P->Xp -= XpToNext(P->Level);
		++P->Level;
		P->RecomputeStats();
		P->Spin = FMath::Max(P->Spin, P->MaxSpin);
		return;
	}
	bChoosing = true;
	CardRects.Reset();
}

void ATopGameMode::ChooseOffer(int32 Index)
{
	ATop* P = PlayerTop.Get();
	if (!bChoosing || !P || !Offers.IsValidIndex(Index))
	{
		return;
	}
	const FTopOffer O = Offers[Index];
	P->Loadout.Apply(O.Part);
	P->Xp = FMath::Max(0.f, P->Xp - XpToNext(P->Level));
	++P->Level;
	P->RecomputeStats();
	// 升级回满转速（吞噬多出来的部分保留）
	P->Spin = FMath::Max(P->Spin, P->MaxSpin);
	if (O.Part == ETopPart::Shield && O.FromStar == 0)
	{
		P->ShieldTimer = 0.f;
	}
	bChoosing = false;
	Offers.Reset();
	CardRects.Reset();
	if (Fx)
	{
		Fx->Ripple(P->Pos, P->Radius * 2.2f, FLinearColor(1.f, 0.9f, 0.5f, 0.9f));
	}
	const int32 NewStar = P->Star(O.Part);
	ShowMessage(FString::Printf(TEXT("Lv %d  %s ★%d%s"), P->Level, TopParts::Name(O.Part), NewStar,
		NewStar >= FTopLoadout::MaxStar ? *FString::Printf(TEXT("  质变「%s」"), TopParts::Star5Name(O.Part)) : TEXT("")), 2.5f);
	UE_LOG(LogTop, Display, TEXT("[Top] 升到 %d 级：选了 %s（%d → %d 星）%s，半径 %.0f"), P->Level, TopParts::Name(O.Part), O.FromStar, NewStar,
		O.bReplace ? *FString::Printf(TEXT("，替换 %s★%d"), TopParts::Name(O.Old), O.OldStar) : TEXT(""), P->Radius);
}

// ============================================================================
// 伤害、倒下、碎片
// ============================================================================

void ATopGameMode::ApplyDamage(ATop* Target, float Amount, ATop* Source)
{
	if (!Target || !Target->IsAlive() || Amount <= 0.f)
	{
		return;
	}
	const FTopTuning& T = FTopTuning::Get();
	// 护盾：挡掉一次够重的伤害；反甲把伤害按 2 倍还回去
	if (Target->bShield && Amount >= T.ShieldMinDamage)
	{
		Target->bShield = false;
		Target->ShieldTimer = 0.f;
		if (Fx)
		{
			Fx->Ripple(Target->Pos, Target->Radius * 1.8f, ShieldColor);
		}
		if (Source && Source != Target && Target->Loadout.Is5(ETopPart::Shield))
		{
			ApplyDamage(Source, Amount * 2.f, Target);
		}
		return;
	}
	// Boss 咬合前不会倒下：最低剩 BossMinSpinFrac（决策 G24）
	if (Target->Kind == ETopKind::Boss && !bDuel)
	{
		Amount = FMath::Min(Amount, FMath::Max(0.f, Target->Spin - Target->MaxSpin * T.BossMinSpinFrac));
		if (Amount <= 0.f)
		{
			return;
		}
	}
	Target->Damage(Amount);
	if (!Target->IsAlive())
	{
		OnToppled(Target, Source);
	}
}

void ATopGameMode::OnToppled(ATop* Dead, ATop* Killer)
{
	if (!Dead || Dead->IsPlayer())
	{
		return;
	}
	const FTopTuning& T = FTopTuning::Get();
	int32 Count = FMath::Clamp(FMath::RoundToInt((T.ShardBase + Dead->Mass * T.ShardPerMass) * Dead->ShardMul), 1, (int32)T.ShardMax);
	// 碾压：宽盘满星撞倒比自己小的，碎片翻倍
	if (Killer && Killer->IsPlayer() && Killer->Loadout.Is5(ETopPart::Wide) && IsSmaller(*Dead, *Killer))
	{
		Count *= 2;
	}
	DropShards(Dead->Pos, Count);
	if (Killer && Killer->IsPlayer())
	{
		++Kills;
	}
}

void ATopGameMode::DropShards(const FVector2D& Pos, int32 Count)
{
	const FTopTuning& T = FTopTuning::Get();
	for (int32 i = 0; i < Count; ++i)
	{
		FTopShard S;
		const float A = FMath::FRandRange(0.f, 2.f * PI);
		S.Pos = Pos;
		S.Vel = FVector2D(FMath::Cos(A), FMath::Sin(A)) * FMath::FRandRange(150.f, 380.f);
		S.Life = T.ShardLife;
		Shards.Add(S);
	}
}

void ATopGameMode::Shockwave(ATop* Source, ATop* Except, const FVector2D& Center, float Damage)
{
	const FTopTuning& T = FTopTuning::Get();
	if (Fx)
	{
		Fx->Ripple(Center, T.SawShockRadius, ShockColor);
	}
	for (const TWeakObjectPtr<ATop>& W : Tops)
	{
		ATop* O = W.Get();
		if (!O || O == Source || O == Except || !O->IsAlive())
		{
			continue;
		}
		const FVector2D D = O->Pos - Center;
		const double Dist = D.Size();
		if (Dist < T.SawShockRadius + O->Radius)
		{
			O->Vel += D.GetSafeNormal() * T.SawShockPush / FMath::Sqrt(FMath::Max(O->Mass, 0.1f));
			ApplyDamage(O, Damage, Source);
		}
	}
}

// ============================================================================
// 模拟
// ============================================================================

void ATopGameMode::StepSim(float Dt)
{
	for (FTopZone& Z : Zones)
	{
		TopZones::Tick(Z, Dt);
	}
	for (const TWeakObjectPtr<ATop>& Top : Tops)
	{
		if (Top.IsValid())
		{
			StepTop(*Top, Dt);
		}
	}
	if (ATop* P = PlayerTop.Get())
	{
		if (P->IsAlive())
		{
			StepPlayerParts(*P, Dt);
		}
	}
	for (int32 i = 0; i < Tops.Num(); ++i)
	{
		ATop* A = Tops[i].Get();
		if (!A || !A->IsAlive())
		{
			continue;
		}
		for (int32 j = i + 1; j < Tops.Num(); ++j)
		{
			ATop* B = Tops[j].Get();
			if (B && B->IsAlive())
			{
				CollideTops(*A, *B);
			}
			if (!A->IsAlive())
			{
				break;
			}
		}
	}
	for (const TWeakObjectPtr<ATop>& Top : Tops)
	{
		if (Top.IsValid())
		{
			CollideStatic(*Top);
		}
	}
	StepBullets(Dt);
	StepShards(Dt);
}

void ATopGameMode::StepTop(ATop& Top, float Dt)
{
	const FTopTuning& T = FTopTuning::Get();
	Top.DashCooldownLeft = FMath::Max(0.f, Top.DashCooldownLeft - Dt);
	Top.DashTimer = FMath::Max(0.f, Top.DashTimer - Dt);
	Top.OrbitHitCooldown = FMath::Max(0.f, Top.OrbitHitCooldown - Dt);

	if (!Top.IsAlive())
	{
		// 倒下后滑一段停住；木桩陀螺过一会儿被换成新的（ReplaceDeadFood）
		Top.Vel *= FMath::Exp(-4.f * Dt);
		Top.Pos += Top.Vel * Dt;
		if (!Top.IsPlayer())
		{
			Top.RespawnTimer -= Dt;
		}
		return;
	}

	float Damping = T.Damping;
	if (Top.IsPlayer())
	{
		FVector2D Dir = Top.InputDir;
		if (Dir.SizeSquared() > 1.f)
		{
			Dir.Normalize();
		}
		const float Low = FMath::Clamp(1.f - Top.SpinFrac() / FMath::Max(T.LowSpinFrac, 0.01f), 0.f, 1.f);
		float Accel = T.Accel * FMath::Lerp(1.f, T.LowSpinAccelMul, Low) * (Top.bBrake ? T.BrakeAccelMul : 1.f)
			* TopParts::FlatAccelMul(Top.Star(ETopPart::Flat)) * TopParts::HeavySpeedMul(Top.Star(ETopPart::Heavy));
		const double Speed = Top.Vel.Size();
		if (Speed > 1.0 && !Dir.IsNearlyZero())
		{
			// 往反方向推时加速度更大：掉头跟手，但顺着推仍然有惯性
			const float Against = FMath::Max(0.f, -(float)FVector2D::DotProduct(Dir.GetSafeNormal(), Top.Vel / Speed));
			Accel *= FMath::Lerp(1.f, T.ReverseBoost, Against);
		}
		Top.Vel += Dir * Accel * Dt;

		Top.SecondDashLeft = FMath::Max(0.f, Top.SecondDashLeft - Dt);
		if (Top.bDashPressed)
		{
			Top.bDashPressed = false;
			const float Cost = T.DashCost * TopParts::DashCostMul(Top.Star(ETopPart::Dash));
			// 连闪：第一次冲刺后的短时间内可以再冲一次，不耗转速、不看冷却
			const bool bSecond = Top.SecondDashLeft > 0.f;
			if (bSecond || (Top.DashCooldownLeft <= 0.f && Top.Spin > Cost))
			{
				FVector2D DashDir = !Dir.IsNearlyZero() ? Dir.GetSafeNormal() : Top.Vel.GetSafeNormal();
				if (DashDir.IsNearlyZero())
				{
					DashDir = FVector2D(0.0, 1.0);
				}
				// 冲刺：去掉和冲刺方向相反的速度，再加一大截，方向完全听玩家的
				const double Along = FVector2D::DotProduct(Top.Vel, DashDir);
				if (Along < 0.0)
				{
					Top.Vel -= DashDir * Along;
				}
				Top.Vel += DashDir * T.DashSpeed;
				Top.DashTimer = T.DashTime;
				if (bSecond)
				{
					Top.SecondDashLeft = 0.f;
				}
				else
				{
					Top.Spin -= Cost;
					Top.DashCooldownLeft = T.DashCooldown * TopParts::DashCooldownMul(Top.Star(ETopPart::Dash));
					Top.SecondDashLeft = Top.Loadout.Is5(ETopPart::Dash) ? T.DoubleDashWindow : 0.f;
				}
			}
		}
		Damping = (Top.DashTimer > 0.f ? T.DashDamping : Top.bBrake ? T.BrakeDamping : T.Damping) * TopParts::FlatDampingMul(Top.Star(ETopPart::Flat));
		Top.Spin -= T.SpinDecay * (Top.bBrake ? T.BrakeDecayMul : 1.f) * TopParts::SharpDecayMul(Top.Star(ETopPart::Sharp)) * Dt;
		if (Top.Spin <= 0.f)
		{
			Top.Topple();
		}
	}
	else if (Top.IsEnemy())
	{
		Damping = StepEnemyAI(Top, Dt);
	}
	else
	{
		// 木桩陀螺：被撞开后慢慢回原位
		Top.Vel += (Top.Home - Top.Pos) * T.DummyHomeSpring * Dt;
	}
	// 场地区块：推力、冲量、额外阻尼（G-4）
	Damping += ApplyZones(Top, Dt);
	Top.Vel *= FMath::Exp(-Damping * Dt);
	Top.Pos += Top.Vel * Dt;
}

float ATopGameMode::ApplyZones(ATop& Top, float Dt)
{
	// 橡胶轴：区块效果减半，满星「抓地」完全不受影响（G-2 预留，G-4 生效）
	float Mul = 1.f;
	if (Top.IsPlayer())
	{
		const int32 Rubber = Top.Star(ETopPart::Rubber);
		Mul = Rubber >= FTopLoadout::MaxStar ? 0.f : Rubber > 0 ? 0.5f : 1.f;
	}
	if (Mul <= 0.f)
	{
		return 0.f;
	}
	float ExtraDamping = 0.f;
	for (int32 i = 0; i < Zones.Num(); ++i)
	{
		const FTopZone& Z = Zones[i];
		FVector2D Accel;
		float Damp = 0.f;
		if (TopZones::Force(Z, Top, Accel, Damp))
		{
			Top.Vel += Accel * Mul * Dt;
			ExtraDamping += Damp * Mul;
		}
		FVector2D Imp;
		float Dmg = 0.f;
		if (TopZones::Impulse(Z, i, Top, Imp, Dmg))
		{
			Top.Vel += Imp * Mul;
			if (Fx)
			{
				Fx->Burst(Top.Pos - Imp.GetSafeNormal() * Top.Radius, -Imp.GetSafeNormal(), 4, 300.f);
			}
			if (Top.IsPlayer())
			{
				ShakeAmp = FMath::Max(ShakeAmp, 6.f);
			}
			if (Dmg > 0.f)
			{
				ApplyDamage(&Top, Dmg * Mul, nullptr);
			}
		}
	}
	return ExtraDamping;
}

float ATopGameMode::StepEnemyAI(ATop& E, float Dt)
{
	const FTopTuning& T = FTopTuning::Get();
	const ATop* P = PlayerTop.Get();
	const bool bHasPlayer = P && P->IsAlive();
	const FVector2D ToP = bHasPlayer ? P->Pos - E.Pos : FVector2D::ZeroVector;
	const float Dist = (float)ToP.Size();
	const FVector2D ToPDir = Dist > 1.f ? ToP / Dist : FVector2D::ZeroVector;
	const int32 Tier = GetTier();
	const float SpeedMul = 1.f + T.SpeedPerTier * Tier;

	FVector2D Dir = FVector2D::ZeroVector;
	float Accel = 0.f;
	float Damping = T.Damping;
	E.AiTimer -= Dt;
	E.ChargeCooldown = FMath::Max(0.f, E.ChargeCooldown - Dt);

	// 随便逛：到了目标点或者时间到就换一个
	auto Wander = [&](float A)
	{
		if (E.AiTimer <= 0.f || FVector2D::Distance(E.Pos, E.WanderTarget) < 80.f)
		{
			const float Ang = FMath::FRandRange(0.f, 2.f * PI);
			const FVector2D Target = E.Pos + FVector2D(FMath::Cos(Ang), FMath::Sin(Ang)) * FMath::FRandRange(250.f, 700.f);
			E.WanderTarget = FVector2D(FMath::Clamp(Target.X, 200.0, (double)T.ArenaWidth - 200.0), FMath::Clamp(Target.Y, 200.0, (double)T.ArenaHeight - 200.0));
			E.AiTimer = FMath::FRandRange(2.f, 4.f);
		}
		Dir = (E.WanderTarget - E.Pos).GetSafeNormal();
		Accel = A;
	};

	switch (E.Kind)
	{
	case ETopKind::Wanderer:
		// 小鱼：比玩家小时，玩家靠近就逃
		if (bHasPlayer && IsSmaller(E, *P) && Dist < T.FleeRange + P->Radius)
		{
			Dir = -ToPDir;
			Accel = T.WanderAccel * 1.3f;
			E.WanderTarget = E.Pos - ToPDir * 500.f;
		}
		else
		{
			Wander(T.WanderAccel * 0.6f);
		}
		break;

	case ETopKind::Chaser:
		if (E.WindUp > 0.f)
		{
			// 蓄力：刹住，原地发抖（画面在 UpdateVisual），然后朝玩家预判的位置冲过去
			E.WindUp -= Dt;
			Damping = 6.f;
			if (E.WindUp <= 0.f && bHasPlayer)
			{
				const FVector2D Aim = (P->Pos + P->Vel * 0.25f - E.Pos).GetSafeNormal();
				E.Vel = Aim * T.ChargeSpeed * SpeedMul;
				// 冲刺状态要撑到撞上玩家（蓄力距离 450 / 冲刺速度 900 ≈ 0.5 秒）
				E.DashTimer = 0.6f;
				E.ChargeCooldown = T.ChargeCooldown;
			}
		}
		else if (E.DashTimer > 0.f)
		{
			Damping = T.DashDamping;
		}
		else if (bHasPlayer && Dist < T.ChaseRange + P->Radius)
		{
			if (Dist < T.ChargeRange + P->Radius && E.ChargeCooldown <= 0.f)
			{
				E.WindUp = T.WindUpTime;
			}
			else
			{
				Dir = ToPDir;
				Accel = T.ChaserAccel;
			}
		}
		else
		{
			Wander(T.WanderAccel * 0.6f);
		}
		break;

	case ETopKind::Shooter:
		if (bHasPlayer && Dist < T.ShooterFar * 1.8f + P->Radius)
		{
			// 保持距离 + 绕着玩家转
			const float Gap = Dist - P->Radius;
			const float Radial = Gap < T.ShooterNear ? -1.f : Gap > T.ShooterFar ? 1.f : 0.f;
			const FVector2D Tangent(-ToPDir.Y * E.OrbitSign, ToPDir.X * E.OrbitSign);
			Dir = (ToPDir * Radial * 1.2f + Tangent).GetSafeNormal();
			Accel = T.ShooterAccel;

			E.FireTimer -= Dt * (1.f + T.FirePerTier * Tier);
			if (E.FireTimer <= 0.f)
			{
				E.FireTimer = T.FireInterval;
				if (E.Pattern == 0)
				{
					// 环形：一圈 12 颗
					const float Start = FMath::FRandRange(0.f, 30.f);
					for (int32 i = 0; i < 12; ++i)
					{
						const float A = FMath::DegreesToRadians(Start + i * 30.f);
						FireEnemyBullet(E, FVector2D(FMath::Cos(A), FMath::Sin(A)));
					}
				}
				else if (E.Pattern == 1)
				{
					// 螺旋：接下来 1.5 秒连续旋转喷射
					E.SpiralLeft = 1.5f;
					E.SpiralAngle = FMath::FRandRange(0.f, 360.f);
				}
				else
				{
					// 扇形：朝玩家 5 颗
					const float Base = FMath::RadiansToDegrees(FMath::Atan2(ToPDir.Y, ToPDir.X));
					for (int32 i = -2; i <= 2; ++i)
					{
						const float A = FMath::DegreesToRadians(Base + i * 14.f);
						FireEnemyBullet(E, FVector2D(FMath::Cos(A), FMath::Sin(A)));
					}
				}
			}
		}
		else
		{
			Wander(T.WanderAccel * 0.5f);
		}
		if (E.SpiralLeft > 0.f)
		{
			E.SpiralLeft -= Dt;
			E.SpiralEmit -= Dt;
			if (E.SpiralEmit <= 0.f)
			{
				E.SpiralEmit = 0.09f;
				E.SpiralAngle += 27.f * E.OrbitSign;
				for (int32 k = 0; k < 2; ++k)
				{
					const float A = FMath::DegreesToRadians(E.SpiralAngle + k * 180.f);
					FireEnemyBullet(E, FVector2D(FMath::Cos(A), FMath::Sin(A)));
				}
			}
		}
		break;

	case ETopKind::Brute:
		// 大块头：一直慢慢逼近
		if (bHasPlayer && Dist < 1800.f)
		{
			Dir = ToPDir;
			Accel = T.BruteAccel;
		}
		else
		{
			Wander(T.BruteAccel);
		}
		break;

	case ETopKind::Boss:
		// Boss：一直逼近，靠近了蓄力冲撞；同时轮流甩环形和螺旋弹幕（决策 G24）
		if (E.WindUp > 0.f)
		{
			E.WindUp -= Dt;
			Damping = 6.f;
			if (E.WindUp <= 0.f && bHasPlayer)
			{
				E.Vel = (P->Pos + P->Vel * 0.3f - E.Pos).GetSafeNormal() * T.ChargeSpeed * 1.1f;
				E.DashTimer = 0.7f;
				E.ChargeCooldown = T.BossChargeCooldown;
			}
		}
		else if (E.DashTimer > 0.f)
		{
			Damping = T.DashDamping;
		}
		else if (bHasPlayer)
		{
			if (Dist < T.ChargeRange + P->Radius + E.Radius && E.ChargeCooldown <= 0.f)
			{
				E.WindUp = T.BossWindUp;
			}
			Dir = ToPDir;
			Accel = T.BossAccel;
		}
		if (bHasPlayer)
		{
			E.FireTimer -= Dt;
			if (E.FireTimer <= 0.f)
			{
				E.FireTimer = T.BossFireInterval;
				E.Pattern = E.Pattern == 0 ? 1 : 0;
				if (E.Pattern == 0)
				{
					const float Start = FMath::FRandRange(0.f, 22.5f);
					for (int32 i = 0; i < 16; ++i)
					{
						const float A = FMath::DegreesToRadians(Start + i * 22.5f);
						FireEnemyBullet(E, FVector2D(FMath::Cos(A), FMath::Sin(A)));
					}
				}
				else
				{
					E.SpiralLeft = 1.5f;
					E.SpiralAngle = FMath::FRandRange(0.f, 360.f);
				}
			}
		}
		if (E.SpiralLeft > 0.f)
		{
			E.SpiralLeft -= Dt;
			E.SpiralEmit -= Dt;
			if (E.SpiralEmit <= 0.f)
			{
				E.SpiralEmit = 0.08f;
				E.SpiralAngle += 23.f;
				for (int32 k = 0; k < 3; ++k)
				{
					const float A = FMath::DegreesToRadians(E.SpiralAngle + k * 120.f);
					FireEnemyBullet(E, FVector2D(FMath::Cos(A), FMath::Sin(A)));
				}
			}
		}
		break;

	default:
		break;
	}
	E.Vel += Dir * Accel * SpeedMul * Dt;
	return Damping;
}

// ============================================================================
// Boss 与咬合（G-5，决策 G24～G27）
// ============================================================================

ATop* ATopGameMode::SpawnBoss()
{
	const FTopTuning& T = FTopTuning::Get();
	ATop* P = PlayerTop.Get();
	if (!P)
	{
		return nullptr;
	}
	bBossSpawned = true;
	const float R = 2.f * FMath::RoundToFloat(P->Radius * T.BossRadiusMul * 0.5f);
	// 找一个离玩家 BossSpawnDist、不压着立柱的位置；找不到就放场地中间
	FVector2D Pos(T.ArenaWidth * 0.5f, T.ArenaHeight * 0.5f);
	for (int32 Try = 0; Try < 40; ++Try)
	{
		const float A = FMath::FRandRange(0.f, 2.f * PI);
		const FVector2D C = P->Pos + FVector2D(FMath::Cos(A), FMath::Sin(A)) * T.BossSpawnDist;
		bool bOk = C.X > R + 80.f && C.X < T.ArenaWidth - R - 80.f && C.Y > R + 80.f && C.Y < T.ArenaHeight - R - 80.f;
		for (const FTopPillar& Pi : Pillars)
		{
			bOk &= FVector2D::Distance(Pi.Pos, C) > Pi.Radius + R + 40.f;
		}
		if (bOk)
		{
			Pos = C;
			break;
		}
	}
	ATop* B = SpawnTop((int32)ETopKind::Boss, R, KindColor(ETopKind::Boss), Pos);
	if (B)
	{
		B->MaxSpin = B->Spin = T.BossSpin;
		B->ShardMul = 3.f;
		B->FireTimer = 2.f;
		B->ChargeCooldown = 2.f;
		Boss = B;
		if (Fx)
		{
			Fx->Ripple(Pos, R * 3.f, FLinearColor(1.f, 0.3f, 0.3f, 0.9f));
		}
		ShowMessage(TEXT("Boss 出现了！碰到它就会咬合 —— 先回满转速"), 4.f);
		UE_LOG(LogTop, Display, TEXT("[Top] Boss 出场：半径 %.0f，转速 %.0f，位置 (%.0f, %.0f)"), R, B->Spin, Pos.X, Pos.Y);
	}
	return B;
}

void ATopGameMode::StartDuel(ATop& Player, ATop& TheBoss)
{
	bDuel = true;
	Boss = &TheBoss;
	Duel = FTopDuelState();
	Duel.PlayerSpin = Player.Spin;
	Duel.PlayerCap = Player.SpinCap();
	Duel.BossSpin = TheBoss.Spin;
	Duel.BossStart = TheBoss.MaxSpin;
	DuelCenter = (Player.Pos * TheBoss.Radius + TheBoss.Pos * Player.Radius) / FMath::Max(Player.Radius + TheBoss.Radius, 1.f);
	const FVector2D D = TheBoss.Pos - Player.Pos;
	DuelAngle = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	DuelClock = 0.f;
	DuelEndTimer = 0.f;
	DuelSparkTimer = 0.f;
	MashTimes.Reset();
	Popups.Reset();
	Bullets.Reset();
	Player.Vel = TheBoss.Vel = FVector2D::ZeroVector;
	Player.WindUp = TheBoss.WindUp = 0.f;
	Player.bDashPressed = false;
	ShakeAmp = FTopTuning::Get().ShakeMax;
	if (Fx)
	{
		Fx->Ripple(DuelCenter, TheBoss.Radius * 2.5f, FLinearColor(1.f, 0.85f, 0.4f, 1.f));
		Fx->Burst(DuelCenter, D.GetSafeNormal(), 24, 900.f);
	}
	UE_LOG(LogTop, Display, TEXT("[Top] 咬合开始：玩家转速 %.0f / %.0f，Boss 转速 %.0f，你每秒打 %.0f，减伤 ×%.2f"),
		Duel.PlayerSpin, Duel.PlayerCap, Duel.BossSpin, TopDuel::AttackPerSec(Player.Loadout), TopDuel::DefenseMul(Player.Loadout));
}

void ATopGameMode::OnMashPressed()
{
	if (bDuel && !Duel.IsOver())
	{
		MashTimes.Add(FPlatformTime::Seconds());
	}
}

float ATopGameMode::GetMash() const
{
	const double Now = FPlatformTime::Seconds();
	int32 N = 0;
	for (const double Tm : MashTimes)
	{
		N += Now - Tm <= 1.0 ? 1 : 0;
	}
	return TopDuel::MashFromPresses(N);
}

void ATopGameMode::TickDuel(float DeltaSeconds)
{
	const FTopTuning& T = FTopTuning::Get();
	ATop* P = PlayerTop.Get();
	ATop* B = Boss.Get();
	if (!P || !B)
	{
		bDuel = false;
		return;
	}
	DuelClock += DeltaSeconds;
	// 开头慢动作、结尾慢动作
	const bool bOver = Duel.IsOver();
	const float Scale = bOver ? 0.25f : DuelClock < T.DuelIntroTime ? T.DuelIntroScale : 1.f;
	const float Dt = DeltaSeconds * Scale;
	if (Fx)
	{
		Fx->CustomTimeDilation = Scale;
	}

	// 只保留最近 1 秒的连打记录
	const double Now = FPlatformTime::Seconds();
	MashTimes.RemoveAll([Now](double Tm) { return Now - Tm > 1.0; });

	if (!bOver)
	{
		TopDuel::Step(Duel, P->Loadout, Dt, GetMash());
		P->Spin = FMath::Max(Duel.PlayerSpin, 0.f);
		B->Spin = FMath::Max(Duel.BossSpin, 0.f);
		for (const FTopDuelEvent& E : Duel.Events)
		{
			Popups.Add({ E.Text, E.Part, E.bPlayerSide, 1.8f });
			// Boss 猛击：大震一下、火花爆一团
			if (!E.bPlayerSide)
			{
				ShakeAmp = FMath::Max(ShakeAmp, T.ShakeMax);
				if (Fx)
				{
					Fx->Burst(DuelCenter, FVector2D(FMath::Cos(FMath::DegreesToRadians(DuelAngle)), FMath::Sin(FMath::DegreesToRadians(DuelAngle))), 16, 1000.f);
				}
			}
			else if (Fx)
			{
				Fx->Ripple(P->Pos, P->Radius * 1.6f, E.Part >= 0 ? TopParts::Color((ETopPart)E.Part) : FLinearColor::White);
			}
			if (AutoShotTime >= 0.f)
			{
				UE_LOG(LogTop, Display, TEXT("[Top] 咬合 %.1fs：%s（玩家 %.0f，Boss %.0f）"), Duel.Time, *E.Text, Duel.PlayerSpin, Duel.BossSpin);
			}
		}
		Duel.Events.Reset();
		if (Duel.IsOver())
		{
			DuelEndTimer = 1.6f;
			const bool bWon = Duel.PlayerWon();
			UE_LOG(LogTop, Display, TEXT("[Top] 咬合结束：%s，用时 %.1f 秒，玩家剩 %.0f，Boss 剩 %.0f"), bWon ? TEXT("玩家赢") : TEXT("玩家输"), Duel.Time, Duel.PlayerSpin, Duel.BossSpin);
			if (bWon)
			{
				B->Topple();
				DropShards(B->Pos, 40);
				++Kills;
				ClearTime = PlayTime;
				if (Fx)
				{
					Fx->Ripple(B->Pos, B->Radius * 4.f, FLinearColor(1.f, 0.85f, 0.35f, 1.f));
				}
			}
			else
			{
				P->Topple();
			}
			ShakeAmp = T.ShakeMax * 1.5f;
		}
	}
	else
	{
		DuelEndTimer -= DeltaSeconds;
		if (DuelEndTimer <= 0.f)
		{
			bDuel = false;
			Popups.Reset();
			if (Duel.PlayerWon())
			{
				bResultScreen = true;
				Boss = nullptr;
			}
			else
			{
				// 咬合输了：失败界面（倒下的演出已经放过了，短一点）
				FailDelay = 0.3f;
			}
		}
	}

	// 两只陀螺贴在一起，绕咬合点慢慢转
	DuelAngle += 40.f * Dt;
	const FVector2D Dir(FMath::Cos(FMath::DegreesToRadians(DuelAngle)), FMath::Sin(FMath::DegreesToRadians(DuelAngle)));
	if (!bOver)
	{
		P->Pos = DuelCenter - Dir * P->Radius;
		B->Pos = DuelCenter + Dir * B->Radius;
		P->Vel = B->Vel = FVector2D::ZeroVector;
	}
	else
	{
		// 分出胜负：输的一方被弹开滑出去
		ATop* Loser = Duel.PlayerWon() ? B : P;
		const float Sign = Loser == B ? 1.f : -1.f;
		Loser->Pos += Dir * Sign * 260.f * Dt;
	}

	// 咬合点火花：越往后越密；震屏越来越大
	const float Intensity = FMath::Clamp(Duel.Time / 15.f, 0.f, 1.f);
	DuelSparkTimer -= Dt;
	if (!bOver && DuelSparkTimer <= 0.f && Fx)
	{
		DuelSparkTimer = FMath::Lerp(0.09f, 0.03f, Intensity);
		Fx->Burst(DuelCenter, Dir, 2 + FMath::RoundToInt(Intensity * 4.f), 450.f + 700.f * Intensity);
	}
	if (!bOver)
	{
		ShakeAmp = FMath::Max(ShakeAmp, 2.f + 10.f * Intensity);
	}

	for (int32 i = Popups.Num() - 1; i >= 0; --i)
	{
		Popups[i].Life -= DeltaSeconds;
		if (Popups[i].Life <= 0.f)
		{
			Popups.RemoveAt(i);
		}
	}
	const float PlayerRadius = P->Radius;
	for (const TWeakObjectPtr<ATop>& Top : Tops)
	{
		if (Top.IsValid())
		{
			Top->UpdateVisual(Top.Get() == P || Top.Get() == B ? Dt : 0.f, PlayerRadius, Top.Get() != B);
		}
	}
	RenderPools();
	UpdateCamera(DeltaSeconds, false);
}

// ============================================================================
// 流程：教学、开场水泡、失败、画面设置（G-6，决策 G33、G34）
// ============================================================================

namespace
{
	const TCHAR* FlowSection = TEXT("TopLevel");
	const TCHAR* TutorialKey = TEXT("TutorialSeen");
}

void ATopGameMode::BeginRunFlow()
{
	// 自动测试不弹（第 12 段单独测）
	if (IsScripted())
	{
		return;
	}
	bool bSeen = false;
	if (GConfig)
	{
		GConfig->GetBool(FlowSection, TutorialKey, bSeen, GGameUserSettingsIni);
	}
	if (!bSeen)
	{
		TutorialPage = 0;
		bTutorialAtStart = true;
	}
	else
	{
		IntroTimer = 0.f;
	}
}

void ATopGameMode::NextTutorial()
{
	if (TutorialPage < 0)
	{
		return;
	}
	if (++TutorialPage >= TutorialPages)
	{
		SkipTutorial();
	}
}

void ATopGameMode::SkipTutorial()
{
	if (TutorialPage < 0)
	{
		return;
	}
	TutorialPage = -1;
	if (GConfig && !IsScripted())
	{
		GConfig->SetBool(FlowSection, TutorialKey, true, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	// 开局时的教学看完放开场水泡；中途按 H 重看的直接继续
	if (bTutorialAtStart)
	{
		bTutorialAtStart = false;
		IntroTimer = 0.f;
	}
}

void ATopGameMode::ShowTutorial()
{
	if (bDuel || bChoosing || bResultScreen || bFailScreen)
	{
		return;
	}
	TutorialPage = 0;
	bTutorialAtStart = IntroTimer >= 0.f;
	IntroTimer = -1.f;
}

void ATopGameMode::ApplyDisplaySettings()
{
	if (Camera)
	{
		Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = FClaySettings::Get().BrightnessExposure();
	}
}

void ATopGameMode::ConfirmReturn()
{
	// 返回卧室：两个目标「长到 10 级」「打败 Boss」的完成数交给 3D 卧室（设计文档 10-15「关卡状态」）
	FGreyboxLevelResult Result;
	Result.LevelIndex = UTaptapGameInstance::TopLevelIndex;
	Result.GoalsTotal = 2;
	const ATop* P = PlayerTop.Get();
	Result.GoalsDone = (P && P->Level >= FTopTuning::Get().MaxLevel ? 1 : 0) + (ClearTime > 0.f ? 1 : 0);
	UE_LOG(LogTop, Display, TEXT("[Top] 返回卧室：目标 %d / %d"), Result.GoalsDone, Result.GoalsTotal);
	UTaptapGameInstance* GI = UTaptapGameInstance::Get(this);
	if (GI && GI->ReturnToBedroom(Result))
	{
		return;
	}
	// 3D 卧室还没接上（同 2D 关卡，决策 F2），现在先整局重开
	ResetLevel();
	ShowMessage(TEXT("返回卧室（卧室还没接上，先重新开始本关）"), 3.f);
}

void ATopGameMode::ContinueFreePlay()
{
	bResultScreen = false;
	bFreePlay = true;
	ShowMessage(TEXT("自由模式：难度不再上涨，按 Esc 回到完成界面"), 3.f);
}

void ATopGameMode::OpenResult()
{
	if (bFreePlay && !bDuel)
	{
		bResultScreen = true;
	}
}

void ATopGameMode::FireEnemyBullet(ATop& From, const FVector2D& Dir)
{
	const FTopTuning& T = FTopTuning::Get();
	FTopBullet B;
	B.Radius = T.EnemyBulletRadius * FMath::Max(0.7f, From.Radius / FMath::Max(T.PlayerRadius, 1.f));
	B.Pos = From.Pos + Dir * (From.Radius + B.Radius);
	B.Vel = Dir * T.EnemyBulletSpeed;
	B.Life = T.EnemyBulletLife;
	B.bFromPlayer = false;
	B.Source = &From;
	B.SourceRadius = From.Radius;
	Bullets.Add(B);
}

FVector2D ATopGameMode::FireBlade(const ATop& From, const FVector2D& Dir)
{
	const FTopTuning& T = FTopTuning::Get();
	FTopBullet B;
	B.Pos = From.Pos + Dir * (From.Radius + T.BladeRadius);
	B.Vel = Dir * T.BladeSpeed + From.Vel * 0.5f;
	B.Life = T.BladeLife;
	B.Damage = T.BladeDamage;
	B.Radius = T.BladeRadius;
	B.Angle = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
	B.bFromPlayer = From.IsPlayer();
	Bullets.Add(B);
	return B.Pos;
}

void ATopGameMode::StepPlayerParts(ATop& P, float Dt)
{
	const FTopTuning& T = FTopTuning::Get();

	// 护盾核：隔一段时间生成一层
	const int32 ShieldStar = P.Star(ETopPart::Shield);
	if (ShieldStar > 0 && !P.bShield)
	{
		P.ShieldTimer += Dt;
		if (P.ShieldTimer >= TopParts::ShieldInterval(ShieldStar))
		{
			P.bShield = true;
			P.ShieldTimer = 0.f;
		}
	}

	// 飞刃环：定时向四周甩出一圈
	const int32 BladeStar = P.Star(ETopPart::Blade);
	if (BladeStar > 0)
	{
		P.BladeTimer += Dt;
		if (P.BladeTimer >= TopParts::BladeInterval(BladeStar))
		{
			P.BladeTimer = 0.f;
			const int32 Count = TopParts::BladeCount(BladeStar);
			const float Start = FMath::FRandRange(0.f, 360.f);
			for (int32 i = 0; i < Count; ++i)
			{
				const float A = FMath::DegreesToRadians(Start + i * 360.f / Count);
				FireBlade(P, FVector2D(FMath::Cos(A), FMath::Sin(A)));
			}
		}
		// 刃旋风：3 片绕身体转，碰到就掉转速
		if (P.Loadout.Is5(ETopPart::Blade))
		{
			P.OrbitAngle -= T.OrbitSpeed * Dt;
			for (int32 i = 0; i < 3; ++i)
			{
				const float A = FMath::DegreesToRadians(P.OrbitAngle + i * 120.f);
				const FVector2D BladePos = P.Pos + FVector2D(FMath::Cos(A), FMath::Sin(A)) * (P.Radius + T.OrbitPad);
				for (const TWeakObjectPtr<ATop>& W : Tops)
				{
					ATop* O = W.Get();
					if (O && O != &P && O->IsAlive() && O->OrbitHitCooldown <= 0.f && FVector2D::Distance(O->Pos, BladePos) < O->Radius + T.BladeRadius)
					{
						O->OrbitHitCooldown = T.OrbitHitInterval;
						O->Vel += (O->Pos - P.Pos).GetSafeNormal() * 220.f / FMath::Max(O->Mass, 0.2f);
						if (Fx)
						{
							Fx->Burst(BladePos, (O->Pos - BladePos).GetSafeNormal(), 4, 350.f);
						}
						ApplyDamage(O, T.OrbitDamage, &P);
					}
				}
			}
		}
	}

	// 磁环：把比自己小的陀螺拉过来；黑洞：小 0.7 倍以下的吸住贴身，每秒磨掉转速
	const int32 MagnetStar = P.Star(ETopPart::Magnet);
	if (MagnetStar > 0)
	{
		const float Range = PickupRange() * 1.5f;
		const bool bHole = P.Loadout.Is5(ETopPart::Magnet);
		for (const TWeakObjectPtr<ATop>& W : Tops)
		{
			ATop* O = W.Get();
			if (!O || O == &P || !O->IsAlive() || !IsSmaller(*O, P))
			{
				continue;
			}
			const FVector2D D = P.Pos - O->Pos;
			const double Dist = D.Size();
			if (Dist > Range + O->Radius || Dist < 1.0)
			{
				continue;
			}
			const FVector2D Dir = D / Dist;
			if (bHole && O->Radius < P.Radius * T.BlackHoleRatio)
			{
				// 吸住：强拉到贴身，速度跟着玩家走
				O->Vel += Dir * 2500.f * Dt;
				if (Dist < P.Radius + O->Radius + 8.f)
				{
					O->Vel = FMath::Lerp(O->Vel, P.Vel, FMath::Min(1.f, 8.f * Dt));
					ApplyDamage(O, T.BlackHoleDrain * O->MaxSpin * Dt, &P);
				}
			}
			else
			{
				O->Vel += Dir * T.MagnetPull * MagnetStar * (1.f - (float)Dist / (Range + O->Radius)) * Dt;
			}
		}
	}

	// 疾风：高速时留下气流尾迹，碰到的敌人掉转速
	if (P.Loadout.Is5(ETopPart::Flat) && P.Vel.Size() > T.WindSpeed)
	{
		P.WindEmitTimer -= Dt;
		if (P.WindEmitTimer <= 0.f)
		{
			P.WindEmitTimer = 0.035f;
			Puffs.Add({ P.Pos - P.Vel.GetSafeNormal() * P.Radius * 0.6f, T.WindLife });
		}
	}
	for (int32 i = Puffs.Num() - 1; i >= 0; --i)
	{
		Puffs[i].Life -= Dt;
		if (Puffs[i].Life <= 0.f)
		{
			Puffs.RemoveAt(i);
		}
	}
	if (Puffs.Num() > 0)
	{
		for (const TWeakObjectPtr<ATop>& W : Tops)
		{
			ATop* O = W.Get();
			if (!O || O == &P || !O->IsAlive())
			{
				continue;
			}
			for (const FTopPuff& Pf : Puffs)
			{
				if (FVector2D::Distance(Pf.Pos, O->Pos) < O->Radius + 22.f)
				{
					ApplyDamage(O, T.WindDrain * Dt, &P);
					break;
				}
			}
		}
	}

	P.BallDashCooldown = FMath::Max(0.f, P.BallDashCooldown - Dt);
}

void ATopGameMode::StepBullets(float Dt)
{
	const FTopTuning& T = FTopTuning::Get();
	ATop* P = PlayerTop.Get();
	for (int32 i = Bullets.Num() - 1; i >= 0; --i)
	{
		FTopBullet& B = Bullets[i];
		B.Life -= Dt;
		B.Pos += B.Vel * Dt;
		B.Angle -= 900.f * Dt; // 飞刃自己也在转
		bool bHit = B.Life <= 0.f || B.Pos.X < 0.0 || B.Pos.Y < 0.0 || B.Pos.X > T.ArenaWidth || B.Pos.Y > T.ArenaHeight;
		for (const FTopPillar& Pi : Pillars)
		{
			bHit |= FVector2D::Distance(Pi.Pos, B.Pos) < Pi.Radius + B.Radius;
		}
		if (!bHit)
		{
			for (const TWeakObjectPtr<ATop>& W : Tops)
			{
				ATop* O = W.Get();
				if (!O || !O->IsAlive() || O->IsPlayer() == B.bFromPlayer)
				{
					continue;
				}
				if (FVector2D::Distance(O->Pos, B.Pos) < O->Radius + B.Radius)
				{
					O->Vel += B.Vel.GetSafeNormal() * 160.f / FMath::Max(O->Mass, 0.2f);
					if (Fx)
					{
						Fx->Burst(B.Pos, B.Vel.GetSafeNormal(), 3, 300.f);
					}
					float Damage = B.Damage;
					if (!B.bFromPlayer)
					{
						// 敌人弹幕：按发射者和玩家的体型比（决策 G23），比你小的几乎不疼
						const float Ratio = B.SourceRadius / FMath::Max(O->Radius, 1.f);
						Damage = T.EnemyBulletDamage * FMath::Clamp(FMath::Pow(Ratio, T.SizeDamageExp), 0.05f, 2.5f);
						if (O == P)
						{
							LastHit.Closing = 0.f;
							LastHit.DamageToPlayer = Damage;
							LastHit.DamageToOther = 0.f;
							LastHit.OtherRadius = B.SourceRadius;
							LastHit.bCrit = false;
							LastHit.Time = GetWorld()->GetTimeSeconds();
							ShakeAmp = FMath::Max(ShakeAmp, FMath::Min(T.ShakeMax, Damage * 0.15f));
							if (AutoShotTime >= 0.f)
							{
								UE_LOG(LogTop, Display, TEXT("[Top] 弹幕打中玩家：发射者半径 %.0f，玩家半径 %.0f，掉 %.1f"), B.SourceRadius, O->Radius, Damage);
							}
						}
					}
					ApplyDamage(O, Damage, B.bFromPlayer ? P : B.Source.Get());
					bHit = true;
					break;
				}
			}
		}
		if (bHit)
		{
			Bullets.RemoveAtSwap(i);
		}
	}
}

void ATopGameMode::StepShards(float Dt)
{
	const FTopTuning& T = FTopTuning::Get();
	ATop* P = PlayerTop.Get();
	const bool bCanPick = P && P->IsAlive();
	const float Range = PickupRange();
	for (int32 i = Shards.Num() - 1; i >= 0; --i)
	{
		FTopShard& S = Shards[i];
		S.Life -= Dt;
		if (S.Life <= 0.f)
		{
			Shards.RemoveAtSwap(i);
			continue;
		}
		if (bCanPick)
		{
			const FVector2D D = P->Pos - S.Pos;
			const double Dist = D.Size();
			if (Dist < P->Radius * 0.9)
			{
				// 吸到：经验 +1，回转速（回转核多回）
				AddXp(1.f);
				P->Spin = FMath::Min(P->SpinCap(), P->Spin + T.ShardSpin + TopParts::RegenBonus(P->Star(ETopPart::Regen)));
				Shards.RemoveAtSwap(i);
				continue;
			}
			S.bAttracted |= Dist < Range;
			if (S.bAttracted)
			{
				// 飞向玩家，越飞越快
				const FVector2D Want = D / FMath::Max(Dist, 1.0) * (T.ShardFlySpeed + P->Vel.Size());
				S.Vel = FMath::Lerp(S.Vel, Want, FMath::Min(1.f, 10.f * Dt));
			}
		}
		if (!S.bAttracted)
		{
			S.Vel *= FMath::Exp(-3.f * Dt);
			// 磁铁区也吸碎片
			for (const FTopZone& Z : Zones)
			{
				if (Z.Type == ETopZoneType::Magnet && Z.Contains(S.Pos))
				{
					S.Vel += (Z.Pos - S.Pos).GetSafeNormal() * 900.f * Dt;
				}
			}
		}
		S.Pos += S.Vel * Dt;
	}
}

void ATopGameMode::CollideTops(ATop& A, ATop& B)
{
	const FTopTuning& T = FTopTuning::Get();
	const FVector2D D = B.Pos - A.Pos;
	const double Dist = D.Size();
	const double Overlap = A.Radius + B.Radius - Dist;
	if (Overlap <= 0.0)
	{
		return;
	}
	// 和 Boss 任何接触都开始咬合（决策 G24）
	if (!bDuel && ((A.IsPlayer() && B.Kind == ETopKind::Boss) || (B.IsPlayer() && A.Kind == ETopKind::Boss)))
	{
		StartDuel(A.IsPlayer() ? A : B, A.IsPlayer() ? B : A);
		return;
	}
	const FVector2D N = Dist > 0.001 ? D / Dist : FVector2D(1.0, 0.0);
	const float InvA = 1.f / FMath::Max(A.EffectiveMass(), 0.001f);
	const float InvB = 1.f / FMath::Max(B.EffectiveMass(), 0.001f);
	const float InvSum = InvA + InvB;
	// 橡胶轴：玩家被撞飞的距离变短
	const float KnockA = A.IsPlayer() ? TopParts::RubberKnockMul(A.Star(ETopPart::Rubber)) : 1.f;
	const float KnockB = B.IsPlayer() ? TopParts::RubberKnockMul(B.Star(ETopPart::Rubber)) : 1.f;

	// 先把重叠推开（按质量分）
	A.Pos -= N * Overlap * (InvA / InvSum);
	B.Pos += N * Overlap * (InvB / InvSum);

	const float Vn = (float)FVector2D::DotProduct(B.Vel - A.Vel, N);
	if (Vn >= 0.f)
	{
		return; // 已经在分开
	}
	const float Closing = -Vn;
	const float Strength = FMath::Clamp(Closing / 400.f, 0.3f, 1.5f);

	// 1) 弹性碰撞
	float J = (1.f + T.Restitution) * Closing;
	// 2) 转起来的陀螺互相排斥：额外分离速度
	J += T.SpinRepel * (A.SpinFrac() + B.SpinFrac()) * 0.5f * Strength;
	A.Vel -= N * (J * InvA / InvSum) * KnockA;
	B.Vel += N * (J * InvB / InvSum) * KnockB;

	// 3) 都是顺时针转：接触点的表面互相摩擦，把 A 往一侧、B 往另一侧甩
	const FVector2D Tangent(N.Y, -N.X);
	const float Kick = T.SpinKick * FMath::Min(A.SpinFrac(), B.SpinFrac()) * Strength;
	A.Vel -= Tangent * (Kick * InvA / InvSum) * KnockA;
	B.Vel += Tangent * (Kick * InvB / InvSum) * KnockB;

	OnImpact(&A, &B, A.Pos + N * A.Radius, N, Closing);
}

void ATopGameMode::OnImpact(ATop* A, ATop* B, const FVector2D& Point, const FVector2D& Normal, float Closing)
{
	const FTopTuning& T = FTopTuning::Get();
	if (Closing < T.HitMinSpeed)
	{
		return;
	}
	float DmgA = 0.f, DmgB = 0.f;
	bool bCrit = false;
	if (B)
	{
		// X 打出的伤害倍数：冲刺、锯齿环、偏心盘暴击
		bool bKillA = false, bKillB = false;
		auto DealMul = [&](ATop& X, ATop& Victim, bool& bOutKill)
		{
			float M = (X.DashTimer > 0.f ? T.DashDamageMul : 1.f) * TopParts::SawDamageMul(X.Star(ETopPart::Saw));
			const int32 Ecc = X.Star(ETopPart::Eccentric);
			if (Ecc > 0 && FMath::FRand() < TopParts::EccentricChance(Ecc))
			{
				M *= 2.f;
				bCrit = true;
				// 一击必杀：暴击撞到比自己小的，直接撞倒
				bOutKill = X.Loadout.Is5(ETopPart::Eccentric) && IsSmaller(Victim, X);
			}
			return M;
		};
		const float MulByB = DealMul(*B, *A, bKillA);
		const float MulByA = DealMul(*A, *B, bKillB);
		// 对方越重，自己掉得越多；对方比自己小，自己几乎不掉（G16）；稳住的一方受到的伤害更低
		const float Base = Closing * T.HitDamage * 2.f;
		DmgA = Base * MassShare(*A, *B) * SizeFactor(*A, *B) * MulByB * (A->bBrake ? T.BrakeDamageMul : 1.f);
		DmgB = Base * MassShare(*B, *A) * SizeFactor(*B, *A) * MulByA * (B->bBrake ? T.BrakeDamageMul : 1.f);
		if (bKillA) { DmgA = FMath::Max(DmgA, A->Spin + 1.f); }
		if (bKillB) { DmgB = FMath::Max(DmgB, B->Spin + 1.f); }
		ApplyDamage(A, DmgA, B);
		ApplyDamage(B, DmgB, A);
		// 震荡：锯齿环满星的一方撞人时，周围的陀螺也受一半伤害
		if (A->Loadout.Is5(ETopPart::Saw)) { Shockwave(A, B, Point, DmgB * 0.5f); }
		if (B->Loadout.Is5(ETopPart::Saw)) { Shockwave(B, A, Point, DmgA * 0.5f); }
	}
	else
	{
		// 球轴：撞墙不掉转速
		if (!(A->IsPlayer() && A->Star(ETopPart::Ball) > 0))
		{
			DmgA = Closing * T.WallDamage * (A->bBrake ? T.BrakeDamageMul : 1.f);
			ApplyDamage(A, DmgA, nullptr);
		}
	}

	const int32 Count = FMath::Clamp(FMath::RoundToInt(Closing / 90.f), 2, 14) * (bCrit ? 2 : 1);
	if (Fx)
	{
		Fx->Burst(Point, Normal, Count, 250.f + Closing * 0.6f);
	}
	const bool bPlayerA = A->IsPlayer(), bPlayerB = B && B->IsPlayer();
	if (bPlayerA || bPlayerB)
	{
		ShakeAmp = FMath::Max(ShakeAmp, FMath::Min(T.ShakeMax, Closing * T.ShakePerSpeed * (B ? 1.f : 0.5f) * (bCrit ? 1.6f : 1.f)));
		LastHit.Closing = Closing;
		LastHit.DamageToPlayer = bPlayerA ? DmgA : DmgB;
		LastHit.DamageToOther = B ? (bPlayerA ? DmgB : DmgA) : 0.f;
		LastHit.OtherRadius = B ? (bPlayerA ? B->Radius : A->Radius) : 0.f;
		LastHit.bCrit = bCrit;
		LastHit.Time = GetWorld()->GetTimeSeconds();
		if (AutoShotTime >= 0.f)
		{
			if (B && SparkShotAt < 0.f)
			{
				SparkShotAt = ElapsedTime + 0.05f;
			}
			UE_LOG(LogTop, Display, TEXT("[Top] 撞击 %s：接近速度 %.0f，玩家掉 %.1f，对方掉 %.1f（对方半径 %.0f，玩家半径 %.0f）%s"),
				B ? TEXT("陀螺") : TEXT("墙/柱"), Closing, LastHit.DamageToPlayer, LastHit.DamageToOther, LastHit.OtherRadius,
				bPlayerA ? A->Radius : B->Radius, bCrit ? TEXT(" 暴击") : TEXT(""));
		}
	}
}

void ATopGameMode::CollideStatic(ATop& Top)
{
	const FTopTuning& T = FTopTuning::Get();
	const float R = Top.Radius;
	// 球轴：反弹更快；弹球：撞完自动向反弹方向冲刺
	const int32 BallStar = Top.IsPlayer() ? Top.Star(ETopPart::Ball) : 0;
	const float Rest = T.WallRestitution + TopParts::BallBounceBonus(BallStar);
	bool bBounced = false;
	float BounceClosing = 0.f;
	auto Wall = [&](int32 Axis, double Limit, double Sign)
	{
		// Sign = +1：下限墙（坐标不能小于 Limit），-1：上限墙
		double& P = Axis == 0 ? Top.Pos.X : Top.Pos.Y;
		double& V = Axis == 0 ? Top.Vel.X : Top.Vel.Y;
		if ((P - Limit) * Sign < 0.0)
		{
			P = Limit;
			if (V * Sign < 0.0)
			{
				const float Closing = (float)FMath::Abs(V);
				V = -V * Rest;
				if (Top.IsAlive())
				{
					const FVector2D N = Axis == 0 ? FVector2D(-Sign, 0.0) : FVector2D(0.0, -Sign);
					OnImpact(&Top, nullptr, Top.Pos + N * R, N, Closing);
					bBounced = true;
					BounceClosing = FMath::Max(BounceClosing, Closing);
				}
			}
		}
	};
	Wall(0, R, 1.0);
	Wall(0, T.ArenaWidth - R, -1.0);
	Wall(1, R, 1.0);
	Wall(1, T.ArenaHeight - R, -1.0);

	for (FTopPillar& P : Pillars)
	{
		const FVector2D D = Top.Pos - P.Pos;
		const double Dist = D.Size();
		const double Overlap = P.Radius + R - Dist;
		if (Overlap <= 0.0)
		{
			continue;
		}
		const FVector2D N = Dist > 0.001 ? D / Dist : FVector2D(1.0, 0.0);
		Top.Pos += N * Overlap;
		const float Vn = (float)FVector2D::DotProduct(Top.Vel, N);
		if (Vn < 0.f && P.bBumper)
		{
			// 高音谱号保险杠：比撞进来更快地弹出去，再额外推一把；不掉转速（球轴更快）
			Top.Vel -= N * Vn * (1.f + 1.25f + TopParts::BallBounceBonus(BallStar));
			Top.Vel += N * 250.f;
			P.Flash = 1.f;
			if (Fx)
			{
				Fx->Ripple(P.Pos, P.Radius * 2.2f, FLinearColor(1.f, 0.85f, 0.4f, 0.9f));
				Fx->Burst(Top.Pos - N * R, -N, 6, 400.f);
			}
			if (Top.IsPlayer())
			{
				ShakeAmp = FMath::Max(ShakeAmp, 5.f);
			}
			bBounced = Top.IsAlive();
			BounceClosing = FMath::Max(BounceClosing, -Vn);
		}
		else if (Vn < 0.f)
		{
			Top.Vel -= N * Vn * (1.f + Rest);
			if (Top.IsAlive())
			{
				OnImpact(&Top, nullptr, Top.Pos - N * R, -N, -Vn);
				bBounced = true;
				BounceClosing = FMath::Max(BounceClosing, -Vn);
			}
		}
	}

	if (bBounced && Top.IsPlayer() && Top.Loadout.Is5(ETopPart::Ball) && Top.BallDashCooldown <= 0.f && BounceClosing > 250.f)
	{
		Top.Vel += Top.Vel.GetSafeNormal() * T.DashSpeed;
		Top.DashTimer = T.DashTime;
		Top.BallDashCooldown = 0.5f;
		if (Fx)
		{
			Fx->Ripple(Top.Pos, Top.Radius * 1.6f, FLinearColor(1.f, 0.6f, 0.25f, 0.8f));
		}
	}
}

// ============================================================================
// 自动测试：-GreyboxLevel=3 -GreyboxShot=<秒> [-GreyboxTest]
// 截图在 Saved/GreyboxTest/shot_top_*.png，日志搜 [Top]
// ============================================================================

void ATopGameMode::TickAutoTest(float DeltaSeconds)
{
	if (AutoShotTime < 0.f)
	{
		return;
	}
	const float Prev = ElapsedTime;
	ElapsedTime += DeltaSeconds;
	auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");
	auto Shot = [&](float At, const TCHAR* Name)
	{
		if (Crossed(At))
		{
			FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("shot_top_%s.png"), Name), true, false);
		}
	};
	ATop* P = PlayerTop.Get();
	if (!FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest")))
	{
		Shot(AutoShotTime, TEXT("1"));
		if (Crossed(AutoShotTime + 0.5f))
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (!P)
	{
		return;
	}
	const float S = AutoShotTime;
	auto Log = [&](const TCHAR* What)
	{
		UE_LOG(LogTop, Display, TEXT("[Top] %.2fs %s：位置 (%.0f, %.0f)，速度 %.0f，转速 %.0f，Lv %d，经验 %.0f，半径 %.0f，碎片 %d，撞倒 %d"),
			ElapsedTime - S, What, P->Pos.X, P->Pos.Y, P->Vel.Size(), P->Spin, P->Level, P->Xp, P->Radius, Shards.Num(), Kills);
	};
	auto Teleport = [&](const FVector2D& Pos)
	{
		P->Pos = Pos;
		P->Vel = FVector2D::ZeroVector;
		UpdateCamera(0.f, true);
	};
	// 在玩家周围摆几只指定大小的木桩（测试配件效果用）
	auto Ring = [&](int32 Count, float Ratio, float Dist)
	{
		for (int32 i = 0; i < Count; ++i)
		{
			const float A = 2.f * PI * i / Count + 0.3f;
			const float R = 2.f * FMath::RoundToFloat(P->Radius * Ratio * 0.5f);
			if (ATop* Top = SpawnTop((int32)ETopKind::Dummy, R, FoodColor(), P->Pos + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Dist))
			{
				Top->MaxSpin = Top->Spin = FoodSpinFor(R, P->Radius);
				TestTops.Add(Top);
			}
		}
	};
	if (ElapsedTime < S)
	{
		return;
	}
	if (SparkShotAt >= 0.f) { Shot(SparkShotAt, TEXT("hit")); }

	// 摆一只指定种类、大小的陀螺
	auto Place = [&](ETopKind Kind, float Radius, const FVector2D& Pos) -> ATop*
	{
		ATop* Top = SpawnTop((int32)Kind, Radius, Kind == ETopKind::Dummy ? FoodColor() : KindColor(Kind), Pos);
		if (Top)
		{
			Top->MaxSpin = Top->Spin = FoodSpinFor(Radius, P->Radius);
			Top->WanderTarget = Pos;
			TestTops.Add(Top);
		}
		return Top;
	};

	// ---- 1. 撞同体型：先清掉自然刷的敌人，出生点右边 500 摆一只半径 40 的木桩 ----
	if (Crossed(S))
	{
		bTestNoSpawn = true;
		bBossSpawned = true; // Boss 留到第 10 段再出
		for (const TWeakObjectPtr<ATop>& W : Tops)
		{
			if (W.IsValid() && !W->IsPlayer())
			{
				W->Destroy();
			}
		}
		Tops.RemoveAll([](const TWeakObjectPtr<ATop>& W) { return !W.IsValid() || !W->IsPlayer(); });
		Teleport(SpawnPoint);
		Place(ETopKind::Dummy, 40.f, SpawnPoint + FVector2D(500.0, 0.0));
		Log(TEXT("开始：按住 D 向右推"));
	}
	if (ElapsedTime < S + 1.6f) { P->InputDir = FVector2D(1.0, 0.0); }
	if (Crossed(S + 1.6f)) { P->InputDir = FVector2D::ZeroVector; Log(TEXT("松手")); }

	// ---- 2. 吃小鱼：冲进左下的一群小陀螺 ----
	if (Crossed(S + 2.0f))
	{
		Teleport(FVector2D(650.0, 1300.0));
		const FVector3f Smalls[] = { { 900.f, 1300.f, 26.f }, { 1000.f, 1200.f, 28.f }, { 1100.f, 1330.f, 24.f }, { 980.f, 1420.f, 30.f }, { 1150.f, 1150.f, 26.f } };
		for (const FVector3f& Sm : Smalls)
		{
			Place(ETopKind::Dummy, Sm.Z, FVector2D(Sm.X, Sm.Y));
		}
		Log(TEXT("传送到小陀螺群左边"));
	}
	if (Crossed(S + 2.1f)) { P->InputDir = FVector2D(1.0, 0.0); P->bDashPressed = true; }
	if (ElapsedTime > S + 2.1f && ElapsedTime < S + 3.2f) { P->InputDir = FVector2D(1.0, -0.15).GetSafeNormal(); }
	Shot(S + 2.45f, TEXT("eat"));
	if (Crossed(S + 3.2f)) { P->InputDir = FVector2D::ZeroVector; Log(TEXT("冲完")); }
	Shot(S + 3.4f, TEXT("shards"));
	if (Crossed(S + 4.4f)) { Log(TEXT("碎片吸收后")); }

	// ---- 3. 升级三选一：直接给经验，脚本选第 1 张，刷到 10 级 ----
	if (Crossed(S + 4.5f)) { P->Xp = FMath::Max(P->Xp, XpToNext(P->Level)); NextTestStep = S + 5.2f; }
	Shot(S + 4.8f, TEXT("cards"));
	if (ElapsedTime >= NextTestStep && NextTestStep > 0.f && ElapsedTime < S + 11.f)
	{
		NextTestStep = ElapsedTime + 0.25f;
		if (bChoosing)
		{
			ChooseOffer(0);
		}
		else if (P->Level < FTopTuning::Get().MaxLevel)
		{
			P->Xp = FMath::Max(P->Xp, XpToNext(P->Level));
		}
	}
	if (Crossed(S + 11.f))
	{
		NextTestStep = -1.f;
		FString Parts;
		for (int32 i = 0; i < (int32)ETopSlot::Count; ++i)
		{
			const int8 Part = P->Loadout.Part[i];
			Parts += FString::Printf(TEXT("%s=%s★%d "), TopParts::SlotName((ETopSlot)i), Part >= 0 ? TopParts::Name((ETopPart)Part) : TEXT("空"), P->Loadout.Star[i]);
		}
		UE_LOG(LogTop, Display, TEXT("[Top] 10 级配件：%s"), *Parts);
		Log(TEXT("刷到满级"));
	}
	Shot(S + 11.2f, TEXT("lv10"));

	// ---- 4. 5 星展示 A：刃旋风 + 碾压 + 疾风 + 反甲 ----
	if (Crossed(S + 11.5f))
	{
		P->Loadout = FTopLoadout();
		P->Loadout.Part[0] = (int8)ETopPart::Blade; P->Loadout.Part[1] = (int8)ETopPart::Wide;
		P->Loadout.Part[2] = (int8)ETopPart::Flat; P->Loadout.Part[3] = (int8)ETopPart::Shield;
		for (uint8& St : P->Loadout.Star) { St = 5; }
		P->RecomputeStats();
		P->bShield = true;
		P->BladeTimer = 10.f;
		Teleport(FVector2D(2600.0, 3300.0));
		Ring(5, 0.5f, P->Radius + 160.f);
	}
	if (ElapsedTime > S + 11.6f && ElapsedTime < S + 12.9f) { P->InputDir = FVector2D(1.0, 0.0); }
	Shot(S + 12.6f, TEXT("star5_blade_wind"));
	if (Crossed(S + 12.9f)) { P->InputDir = FVector2D::ZeroVector; Log(TEXT("5 星展示 A 结束")); }

	// ---- 5. 黑洞 ----
	if (Crossed(S + 13.2f))
	{
		P->Loadout.Part[0] = (int8)ETopPart::Magnet;
		P->RecomputeStats();
		Teleport(FVector2D(2000.0, 2750.0));
		TestTops.Reset();
		Ring(4, 0.5f, P->Radius + 140.f);
	}
	Shot(S + 14.0f, TEXT("star5_blackhole"));
	if (Crossed(S + 14.6f))
	{
		for (const TWeakObjectPtr<ATop>& W : TestTops)
		{
			if (W.IsValid())
			{
				UE_LOG(LogTop, Display, TEXT("[Top] 黑洞：半径 %.0f 的陀螺离玩家 %.0f，转速 %.0f / %.0f%s"), W->Radius, FVector2D::Distance(W->Pos, P->Pos) - P->Radius - W->Radius, W->Spin, W->MaxSpin, W->IsAlive() ? TEXT("") : TEXT("（倒下）"));
			}
		}
	}

	// ---- 6. 震荡：锯齿环满星冲进一群 ----
	if (Crossed(S + 14.8f))
	{
		P->Loadout.Part[0] = (int8)ETopPart::Saw;
		P->RecomputeStats();
		Teleport(FVector2D(1300.0, 1300.0));
		TestTops.Reset();
		Ring(6, 0.8f, P->Radius + 70.f);
	}
	if (Crossed(S + 15.0f)) { P->InputDir = FVector2D(1.0, 0.0); P->bDashPressed = true; }
	Shot(S + 15.15f, TEXT("star5_shock"));
	if (Crossed(S + 15.6f)) { P->InputDir = FVector2D::ZeroVector; Log(TEXT("震荡后")); }

	// ---- 7. 敌人（G-3）：回到 1 级、不装配件，周围摆四种敌人，站着不动看它们的行为 ----
	if (Crossed(S + 16.f))
	{
		P->Level = 1;
		P->Xp = 0.f;
		P->Loadout = FTopLoadout();
		P->bShield = false;
		P->RecomputeStats();
		P->Spin = P->MaxSpin;
		// 清掉前面几段留下的木桩，换到没有区块的空地
		for (const TWeakObjectPtr<ATop>& W : Tops)
		{
			if (W.IsValid() && !W->IsPlayer())
			{
				W->Destroy();
			}
		}
		Tops.RemoveAll([](const TWeakObjectPtr<ATop>& W) { return !W.IsValid() || !W->IsPlayer(); });
		Teleport(FVector2D(1300.0, 1300.0));
		Bullets.Reset();
		TestTops.Reset();
		const FVector2D C = P->Pos;
		if (ATop* E = Place(ETopKind::Chaser, 40.f, C + FVector2D(420.0, 0.0))) { E->ChargeCooldown = 0.f; }
		if (ATop* E = Place(ETopKind::Shooter, 30.f, C + FVector2D(0.0, 560.0))) { E->Pattern = 0; E->FireTimer = 0.3f; }
		if (ATop* E = Place(ETopKind::Shooter, 30.f, C + FVector2D(-620.0, 0.0))) { E->Pattern = 2; E->FireTimer = 0.6f; }
		if (ATop* E = Place(ETopKind::Shooter, 60.f, C + FVector2D(600.0, -500.0))) { E->Pattern = 1; E->FireTimer = 0.9f; }
		Place(ETopKind::Brute, 80.f, C + FVector2D(-300.0, -900.0));
		for (int32 i = 0; i < 3; ++i)
		{
			Place(ETopKind::Wanderer, 24.f, C + FVector2D(-250.0 + i * 70.0, 250.0));
		}
		Log(TEXT("敌人测试开始"));
	}
	if (Crossed(S + 16.4f))
	{
		for (const TWeakObjectPtr<ATop>& W : TestTops)
		{
			if (W.IsValid() && W->Kind == ETopKind::Chaser)
			{
				UE_LOG(LogTop, Display, TEXT("[Top] 追击型：蓄力 %.2f，离玩家 %.0f"), W->WindUp, FVector2D::Distance(W->Pos, P->Pos));
			}
		}
	}
	Shot(S + 16.45f, TEXT("enemy_windup"));
	Shot(S + 17.6f, TEXT("enemy_bullets"));
	if (Crossed(S + 18.5f))
	{
		int32 EnemyBullets = 0;
		for (const FTopBullet& B : Bullets) { EnemyBullets += B.bFromPlayer ? 0 : 1; }
		UE_LOG(LogTop, Display, TEXT("[Top] 场上敌人弹幕 %d 颗"), EnemyBullets);
		for (const TWeakObjectPtr<ATop>& W : TestTops)
		{
			if (W.IsValid())
			{
				static const TCHAR* Names[] = { TEXT("玩家"), TEXT("木桩"), TEXT("游走型"), TEXT("追击型"), TEXT("弹幕型"), TEXT("大块头") };
				UE_LOG(LogTop, Display, TEXT("[Top] %s 半径 %.0f：离玩家 %.0f，转速 %.0f / %.0f%s"), Names[(int32)W->Kind], W->Radius, FVector2D::Distance(W->Pos, P->Pos), W->Spin, W->MaxSpin, W->IsAlive() ? TEXT("") : TEXT("（倒下）"));
			}
		}
		Log(TEXT("敌人测试 2.5 秒后"));
	}

	// ---- 8. 难度：跳到第 5 分钟，打开自然刷怪，看数量和种类 ----
	if (Crossed(S + 18.8f))
	{
		P->Spin = P->MaxSpin;
		PlayTime = 300.f;
		bTestNoSpawn = false;
	}
	if (Crossed(S + 21.5f))
	{
		int32 Count[6] = { 0 };
		for (const TWeakObjectPtr<ATop>& W : Tops)
		{
			if (W.IsValid() && W->IsAlive())
			{
				++Count[(int32)W->Kind];
			}
		}
		UE_LOG(LogTop, Display, TEXT("[Top] 难度 %d：敌人 %d（游走 %d / 追击 %d / 弹幕 %d / 大块头 %d），上限 %.0f"), GetTier(), GetEnemyCount(),
			Count[(int32)ETopKind::Wanderer], Count[(int32)ETopKind::Chaser], Count[(int32)ETopKind::Shooter], Count[(int32)ETopKind::Brute],
			FTopTuning::Get().PopBase + FTopTuning::Get().PopPerTier * GetTier());
		Log(TEXT("难度测试"));
	}
	Shot(S + 21.6f, TEXT("tier5"));

	// ---- 9. 咬合对拼：离线模拟几种搭配（校准 Boss 难度，决策 G26） ----
	if (Crossed(S + 22.f))
	{
		auto Build = [](std::initializer_list<TPair<ETopPart, int32>> Parts)
		{
			FTopLoadout L;
			for (const TPair<ETopPart, int32>& Pr : Parts)
			{
				const int32 Slot = (int32)TopParts::SlotOf(Pr.Key);
				L.Part[Slot] = (int8)Pr.Key;
				L.Star[Slot] = (uint8)Pr.Value;
			}
			return L;
		};
		struct FCase { const TCHAR* Name; FTopLoadout L; float Spin; float Mash; };
		const FTopLoadout Reasonable = Build({ { ETopPart::Saw, 3 }, { ETopPart::Heavy, 2 }, { ETopPart::Sharp, 2 }, { ETopPart::Regen, 2 } });
		const FTopLoadout Spread = Build({ { ETopPart::Blade, 2 }, { ETopPart::Wide, 2 }, { ETopPart::Flat, 3 }, { ETopPart::Dash, 2 } });
		const FTopLoadout Strong = Build({ { ETopPart::Saw, 5 }, { ETopPart::Heavy, 2 }, { ETopPart::Sharp, 1 }, { ETopPart::Shield, 1 } });
		const FCase Cases[] = {
			{ TEXT("不装配件 满转速"), FTopLoadout(), 1000.f, 0.5f },
			{ TEXT("合理搭配 满转速 不连打"), Reasonable, 1000.f, 0.f },
			{ TEXT("合理搭配 满转速 一般连打"), Reasonable, 1000.f, 0.5f },
			{ TEXT("合理搭配 满转速 狂连打"), Reasonable, 1000.f, 1.f },
			{ TEXT("合理搭配 半管转速 狂连打"), Reasonable, 500.f, 1.f },
			{ TEXT("偏攻击的散搭配 不连打"), Spread, 1000.f, 0.f },
			{ TEXT("偏攻击的散搭配 狂连打"), Spread, 1000.f, 1.f },
			{ TEXT("强搭配（锯齿环 5 星）"), Strong, 1000.f, 0.5f },
		};
		for (const FCase& C : Cases)
		{
			float Time = 0.f, PL = 0.f, BL = 0.f;
			const bool bWin = TopDuel::Simulate(C.L, C.Spin, 1000.f, FTopTuning::Get().BossSpin, C.Mash, Time, PL, BL);
			UE_LOG(LogTop, Display, TEXT("[Top] 对拼模拟 %s：%s，%.1f 秒，玩家剩 %.0f，Boss 剩 %.0f"), C.Name, bWin ? TEXT("赢") : TEXT("输"), Time, PL, BL);
		}
	}

	// ---- 10. 实战：10 级合理搭配，Boss 摆在右边，脚本每 0.12 秒按一次空格 ----
	if (Crossed(S + 22.2f))
	{
		bTestNoSpawn = true;
		for (const TWeakObjectPtr<ATop>& W : Tops)
		{
			if (W.IsValid() && !W->IsPlayer())
			{
				W->Destroy();
			}
		}
		Tops.RemoveAll([](const TWeakObjectPtr<ATop>& W) { return !W.IsValid() || !W->IsPlayer(); });
		Bullets.Reset();
		P->Level = FTopTuning::Get().MaxLevel;
		P->Loadout = FTopLoadout();
		P->Loadout.Part[0] = (int8)ETopPart::Saw; P->Loadout.Star[0] = 3;
		P->Loadout.Part[1] = (int8)ETopPart::Heavy; P->Loadout.Star[1] = 2;
		P->Loadout.Part[2] = (int8)ETopPart::Sharp; P->Loadout.Star[2] = 2;
		P->Loadout.Part[3] = (int8)ETopPart::Regen; P->Loadout.Star[3] = 2;
		P->RecomputeStats();
		P->Spin = P->MaxSpin;
		Teleport(FVector2D(1300.0, 1300.0));
		bBossSpawned = false;
		bFreePlay = false;
		TestShotMask = 0;
	}
	if (ElapsedTime > S + 22.3f && Boss.IsValid() && !bDuel && !(TestShotMask & 1))
	{
		// Boss 出场后摆到玩家右边，让它冲过来
		TestShotMask |= 1;
		Boss->Pos = P->Pos + FVector2D(P->Radius + Boss->Radius + 380.0, 0.0);
		Log(TEXT("Boss 摆好"));
	}
	Shot(S + 22.9f, TEXT("boss_field"));
	if (bDuel && !Duel.IsOver() && FPlatformTime::Seconds() >= NextMashAt)
	{
		NextMashAt = FPlatformTime::Seconds() + 0.12;
		OnMashPressed();
	}
	auto ShotOnce = [&](int32 Bit, bool bWhen, const TCHAR* Name)
	{
		if (bWhen && !(TestShotMask & Bit))
		{
			TestShotMask |= Bit;
			FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("shot_top_%s.png"), Name), true, false);
		}
	};
	ShotOnce(2, bDuel && DuelClock > 0.35f, TEXT("duel_start"));
	ShotOnce(4, bDuel && Duel.Time > 8.f, TEXT("duel_mid"));
	ShotOnce(8, bDuel && Duel.IsOver(), TEXT("duel_end"));
	if (bResultScreen && !(TestShotMask & 16))
	{
		TestShotMask |= 16;
		NextTestStep = ElapsedTime + 0.6f;
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_top_result.png"), true, false);
		Log(TEXT("完成界面"));
	}
	if ((TestShotMask & 16) && !(TestShotMask & 32) && ElapsedTime >= NextTestStep)
	{
		TestShotMask |= 32;
		ContinueFreePlay();
		NextTestStep = ElapsedTime + 1.5f;
	}
	if ((TestShotMask & 32) && !(TestShotMask & 64) && ElapsedTime >= NextTestStep)
	{
		TestShotMask |= 64;
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_top_freeplay.png"), true, false);
		Log(TEXT("自由模式"));
		NextTestStep = ElapsedTime + 0.5f;
	}
	// ---- 11. 场地区块（G-4）：1 级不装配件，放进每个区块不操作，看被推了多远 ----
	auto ClearOthers = [&]()
	{
		for (const TWeakObjectPtr<ATop>& W : Tops)
		{
			if (W.IsValid() && !W->IsPlayer())
			{
				W->Destroy();
			}
		}
		Tops.RemoveAll([](const TWeakObjectPtr<ATop>& W) { return !W.IsValid() || !W->IsPlayer(); });
		Bullets.Reset();
	};
	// 测试点：圆形区块放在偏右 60% 处（唱盘看带着转、凹地 / 磁铁看往里吸），音箱放在波会经过的地方，长条放在中间
	auto ZoneTestPoint = [&](const FTopZone& Z)
	{
		switch (Z.Type)
		{
		case ETopZoneType::Speaker: return Z.Pos + FVector2D(Z.Radius + 250.0, 0.0);
		case ETopZoneType::Bubbles: return Z.Pos;
		default: return Z.IsRect() ? Z.Pos : Z.Pos + FVector2D(Z.Radius * 0.6, 0.0);
		}
	};
	const int32 ExtraTests = 2; // 高音谱号、橡胶轴满星
	if ((TestShotMask & 64) && !(TestShotMask & 128) && ElapsedTime >= NextTestStep)
	{
		TestShotMask |= 128;
		bResultScreen = false;
		ClearOthers();
		P->Level = 1;
		P->Xp = 0.f;
		P->Loadout = FTopLoadout();
		P->bShield = false;
		P->RecomputeStats();
		ZoneTestIndex = 0;
		ZoneTestAt = -1.f;
	}
	if (ZoneTestIndex >= 0 && ZoneTestIndex < Zones.Num() + ExtraTests)
	{
		const bool bZone = ZoneTestIndex < Zones.Num();
		if (ZoneTestAt < 0.f)
		{
			// 开始这一项
			P->Spin = P->MaxSpin;
			P->InputDir = FVector2D::ZeroVector;
			ZoneTestAt = ElapsedTime;
			ZoneTestWait = 1.2f;
			if (bZone)
			{
				const FTopZone& Z = Zones[ZoneTestIndex];
				Teleport(ZoneTestPoint(Z));
				// 泡泡区：带着速度冲进去，看减速
				if (Z.Type == ETopZoneType::Bubbles)
				{
					Teleport(Z.Pos - FVector2D(Z.Radius * 0.8, 0.0));
					P->Vel = FVector2D(700.0, 0.0);
				}
				ZoneTestWait = Z.Type == ETopZoneType::Speaker ? 3.8f : Z.Type == ETopZoneType::Piano ? 2.6f : 1.2f;
			}
			else if (ZoneTestIndex == Zones.Num())
			{
				// 高音谱号：从左边 400 以 900 的速度撞过去
				const FTopPillar* Clef = Pillars.FindByPredicate([](const FTopPillar& Pi) { return Pi.bBumper; });
				if (Clef)
				{
					Teleport(Clef->Pos - FVector2D(400.0, 0.0));
					P->Vel = FVector2D(900.0, 0.0);
				}
				ZoneTestWait = 0.7f;
			}
			else
			{
				// 橡胶轴满星：再进一次唱盘，应该几乎不动
				P->Loadout.Part[(int32)ETopSlot::Tip] = (int8)ETopPart::Rubber;
				P->Loadout.Star[(int32)ETopSlot::Tip] = 5;
				const FTopZone* Turn = Zones.FindByPredicate([](const FTopZone& Z) { return Z.Type == ETopZoneType::Turntable; });
				if (Turn)
				{
					Teleport(ZoneTestPoint(*Turn));
				}
			}
			ZoneTestStart = P->Pos;
		}
		else
		{
			if (bZone && ElapsedTime - ZoneTestAt >= 0.5f && ElapsedTime - ZoneTestAt - DeltaSeconds < 0.5f)
			{
				const ETopZoneType Type = Zones[ZoneTestIndex].Type;
				if (Type == ETopZoneType::Turntable || Type == ETopZoneType::Staff || Type == ETopZoneType::Magnet || Type == ETopZoneType::Current)
				{
					FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("shot_top_zone_%d.png"), ZoneTestIndex), true, false);
				}
			}
			if (ElapsedTime - ZoneTestAt >= ZoneTestWait)
			{
				const FString What = bZone ? FString(TopZones::TypeName(Zones[ZoneTestIndex].Type))
					: ZoneTestIndex == Zones.Num() ? FString(TEXT("高音谱号（以 900 撞上去）")) : FString(TEXT("橡胶轴满星进唱盘"));
				UE_LOG(LogTop, Display, TEXT("[Top] 区块测试 %s：%.1f 秒后位移 (%.0f, %.0f)，速度 %.0f，转速 %.0f"),
					*What, ZoneTestWait, P->Pos.X - ZoneTestStart.X, P->Pos.Y - ZoneTestStart.Y, P->Vel.Size(), P->Spin);
				++ZoneTestIndex;
				ZoneTestAt = -1.f;
				if (ZoneTestIndex >= Zones.Num() + ExtraTests)
				{
					// 全部测完：整张地图俯瞰
					TestCamWidth = FMath::Max(FTopTuning::Get().ArenaWidth, FTopTuning::Get().ArenaHeight * 16.f / 9.f) + 400.f;
					NextTestStep = ElapsedTime + 0.6f;
					TestShotMask |= 256;
				}
			}
		}
	}
	if ((TestShotMask & 256) && !(TestShotMask & 512) && ElapsedTime >= NextTestStep - 0.3f)
	{
		TestShotMask |= 512;
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_top_map.png"), true, false);
	}
	// ---- 12. 流程与换皮（G-6）：平时 HUD、教学、开场水泡、暂停菜单、设置、失败界面 ----
	if ((TestShotMask & 512) && !(TestShotMask & 1024) && ElapsedTime >= NextTestStep)
	{
		TestShotMask |= 1024;
		TestCamWidth = 0.f;
		ClearOthers();
		bTestNoSpawn = false;
		Teleport(SpawnPoint);
		P->Spin = P->MaxSpin;
		G6At = ElapsedTime;
	}
	if (TestShotMask & 1024)
	{
		const float G = ElapsedTime - G6At;
		auto At = [&](float Tm) { return Prev - G6At < Tm && G >= Tm; };
		ATopPlayerController* PC = Cast<ATopPlayerController>(GetWorld()->GetFirstPlayerController());
		auto G6Shot = [&](float Tm, const TCHAR* Name)
		{
			if (At(Tm))
			{
				FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("shot_top_%s.png"), Name), true, false);
			}
		};
		G6Shot(1.5f, TEXT("hud"));
		if (At(1.8f)) { ShowTutorial(); }
		G6Shot(2.1f, TEXT("tutorial_0"));
		if (At(2.3f)) { NextTutorial(); NextTutorial(); }
		G6Shot(2.6f, TEXT("tutorial_2"));
		if (At(2.8f)) { NextTutorial(); NextTutorial(); }
		G6Shot(3.1f, TEXT("tutorial_4"));
		if (At(3.3f)) { SkipTutorial(); IntroTimer = 0.f; }
		G6Shot(3.9f, TEXT("intro"));
		G6Shot(6.1f, TEXT("intro_shrink"));
		if (At(7.0f) && PC) { PC->DebugSetMenu(true); }
		G6Shot(7.3f, TEXT("pause"));
		if (At(7.5f) && PC) { PC->DebugSetMenu(true, 2); }
		G6Shot(7.8f, TEXT("pause_settings"));
		if (At(8.0f) && PC) { PC->DebugSetMenu(false); }
		if (At(8.3f)) { P->Topple(); Log(TEXT("玩家倒下（测失败界面）")); }
		G6Shot(10.3f, TEXT("fail"));
		if (At(10.6f))
		{
			UE_LOG(LogTop, Display, TEXT("[Top] G-6：失败界面=%d，教学=%d，开场=%d"), bFailScreen ? 1 : 0, TutorialPage, IntroTimer >= 0.f ? 1 : 0);
			// 返回卧室：报告目标完成数（这时 1 级、之前打赢过 Boss → 1 / 2）
			ConfirmReturn();
			FPlatformMisc::RequestExit(false);
		}
	}
	if (Crossed(S + 130.f))
	{
		FPlatformMisc::RequestExit(false);
	}
}
