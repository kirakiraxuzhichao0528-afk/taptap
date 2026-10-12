#include "Top/TopGameMode.h"
#include "Top/TopActor.h"
#include "Top/TopArt.h"
#include "Top/TopHUD.h"
#include "Top/TopPlayerController.h"
#include "Top/TopTuning.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/GreyboxArt.h"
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
	constexpr int32 LayerPillar = 5;

	const FLinearColor PlayerColor(0.32f, 0.58f, 0.92f, 1.f);
	const FLinearColor DummyColor(0.72f, 0.66f, 0.58f, 1.f);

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
}

ATopGameMode::ATopGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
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
		if (Root->TryGetArrayField(TEXT("dummies"), List))
		{
			for (const TSharedPtr<FJsonValue>& V : *List)
			{
				const TSharedPtr<FJsonObject>* Obj = nullptr;
				if (V->TryGetObject(Obj))
				{
					SpawnTop((int32)ETopKind::Dummy, Num(**Obj, TEXT("r"), 40.0), ColorField(**Obj, DummyColor),
						FVector2D(Num(**Obj, TEXT("x"), 0.0), Num(**Obj, TEXT("y"), 0.0)));
				}
			}
		}
	}

	Fx = GetWorld()->SpawnActor<ATopFx>(ATopFx::StaticClass(), FTransform::Identity, Params);
	LevelActors.Add(Fx);
	UE_LOG(LogTop, Display, TEXT("[Top] 场地 %.0fx%.0f，%d 根立柱，%d 只木桩陀螺"), W, H, Pillars.Num(), Tops.Num());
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
	PlayerTop = nullptr;
	Fx = nullptr;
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
	FVector2D Target = SpawnPoint;
	if (const ATop* P = PlayerTop.Get())
	{
		Target = P->Pos + (P->IsAlive() ? P->Vel * T.CamLookAhead : FVector2D::ZeroVector);
	}
	CamPos = bSnap ? Target : CamPos + (Target - CamPos) * (1.f - FMath::Exp(-T.CamSmooth * DeltaSeconds));

	// 镜头不超出场地太多（场地比画面小时就居中）
	const float HalfW = T.CamWidth * 0.5f, HalfH = T.CamWidth * 9.f / 32.f, Margin = 120.f;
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
	}
}

// ============================================================================
// 模拟
// ============================================================================

void ATopGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (MessageTimer > 0.f)
	{
		MessageTimer -= DeltaSeconds;
	}
	TickAutoTest(DeltaSeconds);

	SimAccumulator = FMath::Min(SimAccumulator + DeltaSeconds, SimStep * MaxStepsPerFrame);
	while (SimAccumulator >= SimStep)
	{
		StepSim(SimStep);
		SimAccumulator -= SimStep;
	}

	const float PlayerRadius = PlayerTop.IsValid() ? PlayerTop->Radius : FTopTuning::Get().PlayerRadius;
	for (const TWeakObjectPtr<ATop>& Top : Tops)
	{
		if (Top.IsValid())
		{
			Top->UpdateVisual(DeltaSeconds, PlayerRadius, true);
		}
	}
	if (PlayerTop.IsValid() && !PlayerTop->IsAlive() && !bPlayerDownShown)
	{
		bPlayerDownShown = true;
		ShowMessage(TEXT("陀螺倒下了 —— 按 R 重来"), 1000.f);
	}
	UpdateCamera(DeltaSeconds, false);
}

void ATopGameMode::StepSim(float Dt)
{
	for (const TWeakObjectPtr<ATop>& Top : Tops)
	{
		if (Top.IsValid())
		{
			StepTop(*Top, Dt);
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
		}
	}
	for (const TWeakObjectPtr<ATop>& Top : Tops)
	{
		if (Top.IsValid())
		{
			CollideStatic(*Top);
		}
	}
}

void ATopGameMode::StepTop(ATop& Top, float Dt)
{
	const FTopTuning& T = FTopTuning::Get();
	Top.DashCooldownLeft = FMath::Max(0.f, Top.DashCooldownLeft - Dt);
	Top.DashTimer = FMath::Max(0.f, Top.DashTimer - Dt);

	if (!Top.IsAlive())
	{
		// 倒下后滑一段停住；木桩陀螺过一会儿复活
		Top.Vel *= FMath::Exp(-4.f * Dt);
		Top.Pos += Top.Vel * Dt;
		if (!Top.IsPlayer())
		{
			Top.RespawnTimer -= Dt;
			if (Top.RespawnTimer <= 0.f)
			{
				Top.Revive();
			}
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
		float Accel = T.Accel * FMath::Lerp(1.f, T.LowSpinAccelMul, Low) * (Top.bBrake ? T.BrakeAccelMul : 1.f);
		const double Speed = Top.Vel.Size();
		if (Speed > 1.0 && !Dir.IsNearlyZero())
		{
			// 往反方向推时加速度更大：掉头跟手，但顺着推仍然有惯性
			const float Against = FMath::Max(0.f, -(float)FVector2D::DotProduct(Dir.GetSafeNormal(), Top.Vel / Speed));
			Accel *= FMath::Lerp(1.f, T.ReverseBoost, Against);
		}
		Top.Vel += Dir * Accel * Dt;

		if (Top.bDashPressed)
		{
			Top.bDashPressed = false;
			if (Top.DashCooldownLeft <= 0.f && Top.Spin > T.DashCost)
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
				Top.Spin -= T.DashCost;
				Top.DashTimer = T.DashTime;
				Top.DashCooldownLeft = T.DashCooldown;
			}
		}
		Damping = Top.DashTimer > 0.f ? T.DashDamping : Top.bBrake ? T.BrakeDamping : T.Damping;
		Top.Spin -= T.SpinDecay * (Top.bBrake ? T.BrakeDecayMul : 1.f) * Dt;
		if (Top.Spin <= 0.f)
		{
			Top.Topple();
		}
	}
	else
	{
		// 木桩陀螺：被撞开后慢慢回原位
		Top.Vel += (Top.Home - Top.Pos) * T.DummyHomeSpring * Dt;
	}
	Top.Vel *= FMath::Exp(-Damping * Dt);
	Top.Pos += Top.Vel * Dt;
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
	const FVector2D N = Dist > 0.001 ? D / Dist : FVector2D(1.0, 0.0);
	const float InvA = 1.f / FMath::Max(A.EffectiveMass(), 0.001f);
	const float InvB = 1.f / FMath::Max(B.EffectiveMass(), 0.001f);
	const float InvSum = InvA + InvB;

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
	A.Vel -= N * (J * InvA / InvSum);
	B.Vel += N * (J * InvB / InvSum);

	// 3) 都是顺时针转：接触点的表面互相摩擦，把 A 往一侧、B 往另一侧甩
	const FVector2D Tangent(N.Y, -N.X);
	const float Kick = T.SpinKick * FMath::Min(A.SpinFrac(), B.SpinFrac()) * Strength;
	A.Vel -= Tangent * (Kick * InvA / InvSum);
	B.Vel += Tangent * (Kick * InvB / InvSum);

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
	if (B)
	{
		// 对方越重，自己掉得越多；冲刺的一方伤害更高，稳住的一方受到的伤害更低
		const float Base = Closing * T.HitDamage * 2.f;
		DmgA = Base * MassShare(*A, *B) * (B->DashTimer > 0.f ? T.DashDamageMul : 1.f) * (A->bBrake ? T.BrakeDamageMul : 1.f);
		DmgB = Base * MassShare(*B, *A) * (A->DashTimer > 0.f ? T.DashDamageMul : 1.f) * (B->bBrake ? T.BrakeDamageMul : 1.f);
		A->Damage(DmgA);
		B->Damage(DmgB);
	}
	else
	{
		DmgA = Closing * T.WallDamage * (A->bBrake ? T.BrakeDamageMul : 1.f);
		A->Damage(DmgA);
	}

	const int32 Count = FMath::Clamp(FMath::RoundToInt(Closing / 90.f), 2, 14);
	if (Fx)
	{
		Fx->Burst(Point, Normal, Count, 250.f + Closing * 0.6f);
	}
	const bool bPlayerA = A->IsPlayer(), bPlayerB = B && B->IsPlayer();
	if (bPlayerA || bPlayerB)
	{
		ShakeAmp = FMath::Max(ShakeAmp, FMath::Min(T.ShakeMax, Closing * T.ShakePerSpeed * (B ? 1.f : 0.5f)));
		LastHit.Closing = Closing;
		LastHit.DamageToPlayer = bPlayerA ? DmgA : DmgB;
		LastHit.DamageToOther = B ? (bPlayerA ? DmgB : DmgA) : 0.f;
		LastHit.OtherRadius = B ? (bPlayerA ? B->Radius : A->Radius) : 0.f;
		LastHit.Time = GetWorld()->GetTimeSeconds();
		if (AutoShotTime >= 0.f)
		{
			if (B && SparkShotAt < 0.f)
			{
				SparkShotAt = ElapsedTime + 0.05f;
			}
			UE_LOG(LogTop, Display, TEXT("[Top] 撞击 %s：接近速度 %.0f，玩家掉 %.1f，对方掉 %.1f（对方半径 %.0f）"),
				B ? TEXT("陀螺") : TEXT("墙/柱"), Closing, LastHit.DamageToPlayer, LastHit.DamageToOther, LastHit.OtherRadius);
		}
	}
}

void ATopGameMode::CollideStatic(ATop& Top)
{
	const FTopTuning& T = FTopTuning::Get();
	const float R = Top.Radius;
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
				V = -V * T.WallRestitution;
				if (Top.IsAlive())
				{
					const FVector2D N = Axis == 0 ? FVector2D(-Sign, 0.0) : FVector2D(0.0, -Sign);
					OnImpact(&Top, nullptr, Top.Pos + N * R, N, Closing);
				}
			}
		}
	};
	Wall(0, R, 1.0);
	Wall(0, T.ArenaWidth - R, -1.0);
	Wall(1, R, 1.0);
	Wall(1, T.ArenaHeight - R, -1.0);

	for (const FTopPillar& P : Pillars)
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
		if (Vn < 0.f)
		{
			Top.Vel -= N * Vn * (1.f + T.WallRestitution);
			if (Top.IsAlive())
			{
				OnImpact(&Top, nullptr, Top.Pos - N * R, -N, -Vn);
			}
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
		UE_LOG(LogTop, Display, TEXT("[Top] %.2fs %s：位置 (%.0f, %.0f)，速度 %.0f，转速 %.0f"), ElapsedTime - S, What, P->Pos.X, P->Pos.Y, P->Vel.Size(), P->Spin);
	};
	// 布局见 Level3_Layout.json：出生点 (1200, 2000)，右边一排木桩陀螺
	if (ElapsedTime < S)
	{
		return;
	}
	if (Crossed(S)) { Log(TEXT("开始：按住 D 向右推")); TestMark = P->Pos; }
	if (ElapsedTime < S + 1.6f) { P->InputDir = FVector2D(1.0, 0.0); }
	if (Crossed(S + 0.8f)) { Log(TEXT("推了 0.8 秒")); }
	Shot(S + 1.0f, TEXT("push"));
	if (SparkShotAt >= 0.f) { Shot(SparkShotAt, TEXT("hit")); }
	if (Crossed(S + 1.6f)) { P->InputDir = FVector2D::ZeroVector; Log(TEXT("松手")); }
	if (Crossed(S + 2.6f)) { Log(TEXT("松手 1 秒后（惯性滑行）")); }
	// 冲刺撞大块头
	if (Crossed(S + 2.8f)) { P->InputDir = FVector2D(1.0, 0.0); P->bDashPressed = true; Log(TEXT("向右冲刺")); }
	Shot(S + 3.05f, TEXT("dash"));
	if (Crossed(S + 3.6f)) { Log(TEXT("冲刺后")); }
	// 稳住：对比刹车距离
	if (Crossed(S + 3.8f)) { P->InputDir = FVector2D(0.0, 1.0); }
	if (Crossed(S + 4.6f)) { P->InputDir = FVector2D::ZeroVector; P->bBrake = true; Log(TEXT("按住 Shift 稳住")); }
	if (Crossed(S + 5.1f)) { Log(TEXT("稳住 0.5 秒后")); P->bBrake = false; }
	// 低转速晃动，然后倒下
	if (Crossed(S + 5.3f)) { P->Spin = 120.f; Log(TEXT("把转速调到 120")); }
	Shot(S + 5.8f, TEXT("wobble"));
	if (Crossed(S + 6.0f)) { P->Spin = 1.f; }
	Shot(S + 7.4f, TEXT("topple"));
	if (Crossed(S + 7.5f))
	{
		for (const TWeakObjectPtr<ATop>& Top : Tops)
		{
			if (Top.IsValid() && !Top->IsPlayer())
			{
				UE_LOG(LogTop, Display, TEXT("[Top] 木桩 半径 %.0f：离原位 %.0f，转速 %.0f%s"), Top->Radius, (Top->Pos - Top->Home).Size(), Top->Spin, Top->IsAlive() ? TEXT("") : TEXT("（倒下）"));
			}
		}
		Log(TEXT("结束"));
	}
	if (Crossed(S + 8.0f))
	{
		FPlatformMisc::RequestExit(false);
	}
}
