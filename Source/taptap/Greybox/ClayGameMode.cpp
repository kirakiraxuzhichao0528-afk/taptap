#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayHUD.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayPlayerController.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/ClayAnim.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "GenericPlatform/GenericPlatformMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogClayGreybox, Log, All);

AClayGameMode::AClayGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true; // 暂停菜单打开时自动测试和消息计时仍要走
	DefaultPawnClass = AClayPlayer::StaticClass();
	PlayerControllerClass = AClayPlayerController::StaticClass();
	HUDClass = AClayHUD::StaticClass();
}

AClayGameMode* AClayGameMode::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? Cast<AClayGameMode>(World->GetAuthGameMode()) : nullptr;
}

FString AClayGameMode::GetLayoutPath() const
{
	return FPaths::ProjectContentDir() / TEXT("Greybox/Level1_Layout.json");
}

// ============================================================================
// 关卡构建
// ============================================================================

void AClayGameMode::StartPlay()
{
	if (!bBuilt)
	{
		BuildLevel();
	}
	Super::StartPlay();
	SetupCamera();
	FParse::Value(FCommandLine::Get(), TEXT("GreyboxShot="), AutoShotTime);
}

void AClayGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!bBuilt)
	{
		BuildLevel();
	}
	const FClayTuning& T = FClayTuning::Get();
	const FVector Loc(SpawnPoint.X, 0.0, T.FloorZ + T.BodyHeight(T.BodyMax) * 0.5f + 2.f);
	RestartPlayerAtTransform(NewPlayer, FTransform(FRotator::ZeroRotator, Loc));
}

TSharedPtr<FJsonObject> AClayGameMode::LoadLayout()
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (FFileHelper::LoadFileToString(Text, *GetLayoutPath()))
	{
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			UE_LOG(LogClayGreybox, Error, TEXT("布局 JSON 解析失败：%s"), *Reader->GetErrorMessage());
			ShowMessage(FString::Printf(TEXT("布局 JSON 解析失败：%s"), *Reader->GetErrorMessage()), 8.f);
			Root.Reset();
		}
	}
	else
	{
		UE_LOG(LogClayGreybox, Error, TEXT("找不到布局文件 %s"), *GetLayoutPath());
		ShowMessage(TEXT("找不到 Content/Greybox/Level1_Layout.json"), 8.f);
	}
	return Root;
}

template<typename T>
T* AClayGameMode::SpawnLevelActor(const FVector& Location, const FJsonObject* Json)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = true;
	T* Actor = GetWorld()->SpawnActor<T>(T::StaticClass(), FTransform(Location), Params);
	if (!Actor)
	{
		return nullptr;
	}
	if (Json)
	{
		Actor->Configure(*Json);
	}
	// 与生成时相同的变换 → 保留 Configure 里设置的位置
	Actor->FinishSpawning(FTransform(Location));
	TrackActor(Actor);
	return Actor;
}

void AClayGameMode::TrackActor(AActor* Actor)
{
	if (Actor)
	{
		LevelActors.Add(Actor);
	}
}

void AClayGameMode::BuildLevel()
{
	bBuilt = true;
	RingsDone = RingsTotal = StarsGot = StarsTotal = 0;
	bExitOpen = bComplete = false;
	Pegs.Reset();
	Pumps.Reset();

	if (UGreyboxArtSubsystem* Art = UGreyboxArtSubsystem::Get(this))
	{
		Art->ReloadManifest();
	}
	FClayUILayout::Reload();
	FClayAnimSet::Reload();
	const TSharedPtr<FJsonObject> Root = LoadLayout();

	// Mission 面板内容
	Mission = FMissionInfo();
	const TSharedPtr<FJsonObject>* MissionJson = nullptr;
	if (Root.IsValid() && Root->TryGetObjectField(TEXT("mission"), MissionJson))
	{
		(*MissionJson)->TryGetStringField(TEXT("title"), Mission.Title);
		(*MissionJson)->TryGetStringField(TEXT("footer"), Mission.Footer);
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if ((*MissionJson)->TryGetArrayField(TEXT("items"), Items))
		{
			for (const TSharedPtr<FJsonValue>& V : *Items)
			{
				const TSharedPtr<FJsonObject>* ItemJson = nullptr;
				if (V->TryGetObject(ItemJson))
				{
					FMissionItem Item;
					(*ItemJson)->TryGetStringField(TEXT("line1"), Item.Line1);
					(*ItemJson)->TryGetStringField(TEXT("line2"), Item.Line2);
					(*ItemJson)->TryGetStringField(TEXT("counter"), Item.Counter);
					Mission.Items.Add(Item);
				}
			}
		}
	}
	const TSharedPtr<FJsonObject>* Tuning = nullptr;
	FClayTuning::Get().LoadFromJson(Root.IsValid() && Root->TryGetObjectField(TEXT("tuning"), Tuning) ? *Tuning : nullptr);
	const FClayTuning& T = FClayTuning::Get();

	// 背景、地面、边界
	SpawnLevelActor<ABackdrop>(FVector::ZeroVector, Root.Get());
	auto Wall = [this](const FVector2D& Center, const FVector2D& Extent)
	{
		if (ASolidBlock* Block = SpawnLevelActor<ASolidBlock>(Clay2D::To3D(Center)))
		{
			Block->Setup(Center, Extent, false);
		}
	};
	Wall(FVector2D(T.LevelWidth * 0.5f, T.FloorZ - 100.f), FVector2D(T.LevelWidth * 0.5f + 200.f, 100.f));
	Wall(FVector2D(-100.f, T.LevelHeight * 0.5f), FVector2D(100.f, T.LevelHeight));
	Wall(FVector2D(T.LevelWidth + 100.f, T.LevelHeight * 0.5f), FVector2D(100.f, T.LevelHeight));
	Wall(FVector2D(T.LevelWidth * 0.5f, T.LevelHeight + 100.f), FVector2D(T.LevelWidth * 0.5f + 200.f, 100.f));

	const TArray<TSharedPtr<FJsonValue>>* Objects = nullptr;
	if (Root.IsValid() && Root->TryGetArrayField(TEXT("objects"), Objects))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Objects)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (Value.IsValid() && Value->TryGetObject(Obj))
			{
				SpawnFromJson(**Obj);
			}
		}
	}
	UE_LOG(LogClayGreybox, Display, TEXT("关卡已生成：%d 个物件，%d 根木棍，%d 个奖励"), LevelActors.Num(), RingsTotal, StarsTotal);
}

void AClayGameMode::SpawnFromJson(const FJsonObject& Obj)
{
	FString Type;
	Obj.TryGetStringField(TEXT("type"), Type);
	FString Content;
	Obj.TryGetStringField(TEXT("content"), Content);

	if (Type == TEXT("Spawn"))
	{
		SpawnPoint = FVector2D(AGreyboxActor::Num(Obj, TEXT("x"), 420.0), 0.0);
	}
	else if (Type == TEXT("Platform")) { SpawnLevelActor<ASolidBlock>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Pump"))
	{
		Pumps.Add(SpawnLevelActor<APump>(FVector::ZeroVector, &Obj));
	}
	else if (Type == TEXT("WaterBaby"))
	{
		SpawnLevelActor<AWaterBaby>(FVector::ZeroVector, &Obj);
		StarsTotal += Content == TEXT("star") ? 1 : 0;
	}
	else if (Type == TEXT("Star"))
	{
		SpawnLevelActor<ARewardStar>(FVector::ZeroVector, &Obj);
		++StarsTotal;
	}
	else if (Type == TEXT("Stick"))
	{
		SpawnLevelActor<AStick>(FVector::ZeroVector, &Obj);
		++RingsTotal;
	}
	else if (Type == TEXT("Fish")) { SpawnLevelActor<AFish>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Jelly")) { SpawnLevelActor<AJellyfish>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Seesaw")) { SpawnLevelActor<ASeesaw>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Exit")) { ExitGate = SpawnLevelActor<AExitGate>(FVector::ZeroVector, &Obj); }
	else
	{
		UE_LOG(LogClayGreybox, Warning, TEXT("未知物件类型：%s"), *Type);
	}
}

void AClayGameMode::DestroyLevel()
{
	for (const TWeakObjectPtr<AClayPiece>& P : Pieces)
	{
		if (P.IsValid()) { P->Destroy(); }
	}
	for (const TWeakObjectPtr<AActor>& A : LevelActors)
	{
		if (A.IsValid()) { A->Destroy(); }
	}
	Pieces.Reset();
	LevelActors.Reset();
	Pumps.Reset();
	Pegs.Reset();
	ExitGate = nullptr;
	bBuilt = false;
}

void AClayGameMode::ResetLevel()
{
	DestroyLevel();
	BuildLevel();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			PC->UnPossess();
			Pawn->Destroy();
		}
		RestartPlayer(PC);
		if (Camera)
		{
			PC->SetViewTarget(Camera);
		}
	}
	ShowMessage(TEXT("关卡已重置（已重新读取布局 JSON）"), 2.f);
}

void AClayGameMode::SetupCamera()
{
	const FClayTuning& T = FClayTuning::Get();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// 相机在 +Y 看向 -Y：屏幕右 = 世界 +X，屏幕上 = 世界 +Z；对准整张 1920x1080 画面的中心
	const FVector2D Center = T.ScreenCenter();
	Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(Center.X, 3000.f, Center.Y), FRotator(0.f, -90.f, 0.f), Params);
	if (!Camera)
	{
		return;
	}
	UCameraComponent* Cam = Camera->GetCameraComponent();
	Cam->SetProjectionMode(ECameraProjectionMode::Orthographic);
	Cam->SetOrthoWidth(T.ScreenWidth);
	Cam->SetAutoCalculateOrthoPlanes(false);
	Cam->SetOrthoNearClipPlane(1.f);
	Cam->SetOrthoFarClipPlane(10000.f);
	Cam->SetAspectRatio(T.ScreenWidth / T.ScreenHeight);
	Cam->SetConstraintAspectRatio(true);

	// 关掉会改变颜色的后处理，让程序绘制的颜色原样显示
	FPostProcessSettings& PP = Cam->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = T.ExposureBias;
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

// ============================================================================
// 运行时
// ============================================================================

void AClayGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	MessageTimer = FMath::Max(0.f, MessageTimer - DeltaSeconds);

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (Camera && PC->GetViewTarget() != Camera)
		{
			PC->SetViewTarget(Camera);
		}
	}
	Pieces.RemoveAll([](const TWeakObjectPtr<AClayPiece>& P) { return !P.IsValid(); });
	TickAutoTest(DeltaSeconds);
}

void AClayGameMode::ShowMessage(const FString& Text, float Duration)
{
	Message = Text;
	MessageTimer = Duration;
}

FFlowSample AClayGameMode::SampleFlow(const FVector& Pos, const AActor* Who) const
{
	FFlowSample Out;
	for (const TWeakObjectPtr<APump>& Pump : Pumps)
	{
		if (Pump.IsValid() && Pump->SampleFlow(Pos, Who, Out))
		{
			break;
		}
	}
	return Out;
}

FVector AClayGameMode::FlowAccel(const FFlowSample& Flow, const FVector& Pos, const FVector& Vel, float Gravity) const
{
	if (!Flow.bActive)
	{
		return FVector(0.0, 0.0, -Gravity);
	}
	// 水流内：抵消下沉并追随目标上升速度，同时往水柱中线收拢
	const FClayTuning& T = FClayTuning::Get();
	const float Ax = (Flow.CenterX - Pos.X) * T.FlowCentering - Vel.X * 0.5f;
	const float Az = (Flow.TargetVz - Vel.Z) * T.FlowGain;
	return FVector(Ax, 0.0, Az);
}

void AClayGameMode::RegisterPiece(AClayPiece* Piece)
{
	Pieces.AddUnique(Piece);
}

void AClayGameMode::UnregisterPiece(AClayPiece* Piece)
{
	Pieces.Remove(Piece);
}

AClayPiece* AClayGameMode::FindPieceAt(const FVector2D& Point) const
{
	for (int32 i = Pieces.Num() - 1; i >= 0; --i)
	{
		AClayPiece* P = Pieces[i].Get();
		if (P && !P->IsRecalling() && P->ContainsPoint(Point))
		{
			return P;
		}
	}
	return nullptr;
}

void AClayGameMode::RefreshStuckPieces()
{
	for (int32 Pass = 0; Pass < 6; ++Pass)
	{
		bool bChanged = false;
		for (const TWeakObjectPtr<AClayPiece>& Weak : Pieces)
		{
			AClayPiece* P = Weak.Get();
			if (!P || !P->IsStuck() || P->IsRecalling())
			{
				continue;
			}
			const AClayPiece::FPlacementTest Test = AClayPiece::TestPlacement(GetWorld(), P->GetBody(), P->GetActorLocation(), P->GetActorQuat(), { P });
			if (!Test.bSticky)
			{
				P->SetStuck(false);
				bChanged = true;
			}
		}
		if (!bChanged)
		{
			break;
		}
	}
}

int32 AClayGameMode::AddPeg(const FPegInfo& Peg)
{
	return Pegs.Add(Peg);
}

ARing* AClayGameMode::SpawnRing(const FVector2D& Pos, const FString& Label)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARing* Ring = GetWorld()->SpawnActor<ARing>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
	if (Ring)
	{
		Ring->Label = Label;
		Ring->SetFree();
		TrackActor(Ring);
	}
	return Ring;
}

void AClayGameMode::OnRingCaptured()
{
	RingsDone = 0;
	for (const FPegInfo& Peg : Pegs)
	{
		RingsDone += (Peg.bGoal && Peg.Occupant.IsValid()) ? 1 : 0;
	}
	if (RingsTotal > 0 && RingsDone >= RingsTotal && !bExitOpen)
	{
		bExitOpen = true;
		if (ExitGate.IsValid())
		{
			ExitGate->Open();
		}
		ShowMessage(TEXT("三个圆环都套上了！出口升起——分裂3块浮上去吧"), 4.f);
	}
	else
	{
		ShowMessage(FString::Printf(TEXT("套中了！圆环 %d / %d"), RingsDone, RingsTotal), 2.f);
	}
}

AActor* AClayGameMode::SpawnStar(const FVector2D& Pos, const FString& Label)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARewardStar* Star = GetWorld()->SpawnActor<ARewardStar>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
	if (Star)
	{
		Star->Label = Label;
		TrackActor(Star);
	}
	return Star;
}

void AClayGameMode::OnStarCollected()
{
	++StarsGot;
	ShowMessage(FString::Printf(TEXT("拿到奖励！%d / %d"), StarsGot, StarsTotal), 2.f);
}

void AClayGameMode::OnExitReached()
{
	if (bExitOpen && !bComplete)
	{
		bComplete = true;
		ShowMessage(TEXT("通关！"), 5.f);
	}
}

bool AClayGameMode::GetMissionProgress(const FString& Counter, int32& Done, int32& Total) const
{
	if (Counter == TEXT("rings"))
	{
		Done = RingsDone;
		Total = RingsTotal;
		return true;
	}
	if (Counter == TEXT("stars"))
	{
		Done = StarsGot;
		Total = StarsTotal;
		return true;
	}
	return false;
}

void AClayGameMode::GetLabeledActors(TArray<AGreyboxActor*>& Out) const
{
	for (const TWeakObjectPtr<AActor>& A : LevelActors)
	{
		AGreyboxActor* G = Cast<AGreyboxActor>(A.Get());
		if (G && !G->Label.IsEmpty())
		{
			Out.Add(G);
		}
	}
}

// ============================================================================
// 自动测试：-GreyboxShot=<秒> 截图后退出；-GreyboxTest 额外自动执行几个机关
// ============================================================================

void AClayGameMode::TickAutoTest(float DeltaSeconds)
{
	if (AutoShotTime < 0.f)
	{
		return;
	}
	const float Prev = ElapsedTime;
	ElapsedTime += DeltaSeconds;
	auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
	const bool bScenario = FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest"));
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");

	auto Spawn = [this](EClayShape Shape, const FVector2D& Pos, bool bStuck)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params))
		{
			Piece->Init(Shape, 0.f, bStuck, false);
			RegisterPiece(Piece);
		}
	};

	if (bScenario && Crossed(1.0f))
	{
		UE_LOG(LogClayGreybox, Display, TEXT("[Test] 扎水宝宝A / 压水泵A / 扎圆环水宝宝 / 砸跷跷板"));
		Spawn(EClayShape::Triangle, FVector2D(170.0, 198.0 + 62.0 + 60.0), false);
		Spawn(EClayShape::Block, FVector2D(552.0, 46.0 + 30.5), true);
		Spawn(EClayShape::Triangle, FVector2D(864.0, 505.0 + 58.0 + 70.0), false);
		Spawn(EClayShape::Block, FVector2D(1244.0, 290.0), false);
	}
	if (bScenario && Crossed(AutoShotTime + 0.5f))
	{
		// 回收「默认开启水泵」上的额外粘土 → 水流关闭，圆环2 落下
		AClayPlayer* Player = Cast<AClayPlayer>(GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr);
		for (const TWeakObjectPtr<AClayPiece>& P : Pieces)
		{
			if (P.IsValid() && P->IsBonus() && Player)
			{
				P->BeginRecall(Player);
				RefreshStuckPieces();
				UE_LOG(LogClayGreybox, Display, TEXT("[Test] 回收额外粘土"));
			}
		}
	}
	// 角色浮力分层：分裂 2 块 → 下 2/3 漂浮；分裂 3 块 → 浮到上 1/3
	if (bScenario && (Crossed(AutoShotTime + 1.5f) || Crossed(AutoShotTime + 4.f)))
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr))
		{
			// 前三块放在木棍1 附近的地面上，第四块临时放在右上角空处
			static const FVector2D Spots[4] = { FVector2D(640.0, 30.5), FVector2D(702.0, 30.5), FVector2D(764.0, 30.5), FVector2D(1380.0, 700.0) };
			const int32 TargetSplits = Crossed(AutoShotTime + 1.5f) ? 2 : 3;
			for (int32 Guard = 0; Guard < 4 && ClayPawn->Splits() < TargetSplits && ClayPawn->CanSplit(); ++Guard)
			{
				const FVector2D Pos = Spots[FMath::Clamp(ClayPawn->GetPieceCount(), 0, 3)];
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params))
				{
					Piece->Init(EClayShape::Block, 0.f, true, false);
					RegisterPiece(Piece);
					ClayPawn->OnPiecePlaced(Piece);
				}
			}
			UE_LOG(LogClayGreybox, Display, TEXT("[Test] 本体分裂 %d 块（共放出 %d 块，临时粘土剩 %d）"), ClayPawn->Splits(), ClayPawn->GetPieceCount(), ClayPawn->GetTempLeft());
		}
	}
	// 推圆环：圆环2 被水流顶出鱼刺后停在分界线，角色从左边推它
	if (bScenario && ElapsedTime >= AutoShotTime + 2.0f && ElapsedTime < AutoShotTime + 3.0f)
	{
		APlayerController* PushPC = GetWorld()->GetFirstPlayerController();
		if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(PushPC ? PushPC->GetPawn() : nullptr))
		{
			if (Crossed(AutoShotTime + 2.0f))
			{
				ClayPawn->SetActorLocation(FVector(470.0, 0.0, 525.0), false, nullptr, ETeleportType::TeleportPhysics);
			}
			ClayPawn->MoveInput(1.f);
		}
	}
	if (bScenario && ElapsedTime >= AutoShotTime + 1.9f && ElapsedTime < AutoShotTime + 4.5f && FMath::FloorToInt(Prev * 4.f) != FMath::FloorToInt(ElapsedTime * 4.f))
	{
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			if (const ARing* Ring = Cast<ARing>(A.Get()); Ring && Ring->Label == TEXT("圆环2"))
			{
				const APlayerController* PushPC = GetWorld()->GetFirstPlayerController();
				const APawn* P = PushPC ? PushPC->GetPawn() : nullptr;
				UE_LOG(LogClayGreybox, Display, TEXT("[Push] t=%.2f 圆环2 state=%d pos=(%.0f, %.0f) vel=(%.0f, %.0f)  角色=(%.0f, %.0f)"), ElapsedTime, (int32)Ring->GetState(),
					Ring->GetActorLocation().X, Ring->GetActorLocation().Z, Ring->GetVelocity2D().X, Ring->GetVelocity2D().Y, P ? P->GetActorLocation().X : 0.f, P ? P->GetActorLocation().Z : 0.f);
			}
		}
	}
	// 出口流程：把圆环1 直接挂到空着的木棍上 → 出口升起 → 角色漂到门口
	if (bScenario && Crossed(AutoShotTime + 5.f))
	{
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			ARing* Ring = Cast<ARing>(A.Get());
			if (Ring && Ring->GetState() != ARing::EState::OnStick)
			{
				for (int32 i = 0; i < Pegs.Num(); ++i)
				{
					if (Pegs[i].bGoal && !Pegs[i].Occupant.IsValid())
					{
						Ring->AttachToPeg(i, true);
						break;
					}
				}
			}
		}
	}
	if (bScenario && Crossed(AutoShotTime + 8.f))
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (APawn* ClayPawn = PC ? PC->GetPawn() : nullptr)
		{
			ClayPawn->SetActorLocation(FVector(864.0, 0.0, 675.0), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	// 操作改版：分裂轮盘、暂停菜单截图
	if (bScenario)
	{
		APlayerController* FirstPC = GetWorld()->GetFirstPlayerController();
		if (AClayPlayerController* ClayPC = Cast<AClayPlayerController>(FirstPC))
		{
			if (Crossed(AutoShotTime + 2.5f)) { ClayPC->DebugEnterSplit(2); }
			if (Crossed(AutoShotTime + 2.6f)) { ClayPC->DebugShowPreview(FVector2D(250.0, 136.0 + 31.0), EClayShape::Block); }
			if (Crossed(AutoShotTime + 2.8f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_wheel.png"), true, false); }
			if (Crossed(AutoShotTime + 3.0f)) { ClayPC->DebugEnterSplit(-1); ClayPC->DebugSetMenu(true); }
			if (Crossed(AutoShotTime + 3.2f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_menu.png"), true, false); }
			if (Crossed(AutoShotTime + 3.4f)) { ClayPC->DebugSetMenu(false); }
		}
	}
	// 主角动画截图：起跳 / 空中 / 分裂转换
	if (bScenario)
	{
		APlayerController* AnimPC = GetWorld()->GetFirstPlayerController();
		if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(AnimPC ? AnimPC->GetPawn() : nullptr))
		{
			if (Crossed(AutoShotTime - 2.4f)) { ClayPawn->JumpInput(); }
			if (Crossed(AutoShotTime - 2.25f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_jump.png"), true, false); }
			if (Crossed(AutoShotTime + 1.6f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_split.png"), true, false); }
			// 钻平台：在吸收额外粘土之前，分裂 2 块（状态 3，高 100）从右边走进低矮平台下方（空隙 106），再收回
			// 两块粘土临时放在右上角空处，不影响任何机关
			if (Crossed(AutoShotTime - 1.6f))
			{
				for (int32 i = 0; i < 2; ++i)
				{
					FActorSpawnParameters Params;
					Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(FVector(1380.0 + i * 70.0, 0.0, 700.0), FRotator::ZeroRotator, Params))
					{
						Piece->Init(EClayShape::Block, 0.f, true, false);
						RegisterPiece(Piece);
						ClayPawn->OnPiecePlaced(Piece);
					}
				}
				ClayPawn->SetActorLocation(FVector(380.0, 0.0, 60.0), false, nullptr, ETeleportType::TeleportPhysics);
			}
			if (ElapsedTime > AutoShotTime - 1.6f && ElapsedTime < AutoShotTime - 0.4f)
			{
				ClayPawn->MoveInput(-1.f);
				if (FMath::FloorToInt(Prev * 5.f) != FMath::FloorToInt(ElapsedTime * 5.f))
				{
					const UCharacterMovementComponent* CM = ClayPawn->GetCharacterMovement();
					UE_LOG(LogClayGreybox, Display, TEXT("[Under] t=%.2f x=%.0f z=%.0f v=(%.0f,%.0f) mode=%d maxspeed=%.0f"), ElapsedTime, ClayPawn->GetActorLocation().X, ClayPawn->GetActorLocation().Z, CM->Velocity.X, CM->Velocity.Z, (int32)CM->MovementMode.GetValue(), CM->GetMaxSpeed());
				}
			}
			if (Crossed(AutoShotTime - 0.4f))
			{
				UE_LOG(LogClayGreybox, Display, TEXT("[Test] 钻平台：状态 %d 位置=(%.0f, %.0f) 半高=%.0f（平台右缘 x=300，下沿 z=106）"), ClayPawn->GetBody(), ClayPawn->GetActorLocation().X, ClayPawn->GetActorLocation().Z, ClayPawn->GetSimpleCollisionHalfHeight());
				FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_under.png"), true, false);
			}
			if (Crossed(AutoShotTime - 0.35f))
			{
				for (const TWeakObjectPtr<AClayPiece>& P : Pieces)
				{
					if (P.IsValid() && !P->IsBonus() && ClayPawn->OwnsPiece(P.Get()))
					{
						P->BeginRecall(ClayPawn);
					}
				}
			}
		}
	}
	if (Crossed(AutoShotTime))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_1.png"), true, false);
	}
	if (bScenario && Crossed(AutoShotTime + 3.5f))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_2.png"), true, false);
	}
	if (bScenario && Crossed(AutoShotTime + 7.f))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_3.png"), true, false);
	}
	if (bScenario && Crossed(AutoShotTime + 9.f))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_4.png"), true, false);
	}
	if (FMath::FloorToInt(Prev) != FMath::FloorToInt(ElapsedTime))
	{
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			if (const ARing* Ring = Cast<ARing>(A.Get()))
			{
				UE_LOG(LogClayGreybox, Display, TEXT("[Test] t=%.0f %s state=%d pos=(%.0f, %.0f)"), ElapsedTime, *Ring->Label, (int32)Ring->GetState(), Ring->GetActorLocation().X, Ring->GetActorLocation().Z);
			}
		}
		UE_LOG(LogClayGreybox, Display, TEXT("[Test] t=%.0f rings=%d/%d stars=%d/%d exit=%d"), ElapsedTime, RingsDone, RingsTotal, StarsGot, StarsTotal, bExitOpen ? 1 : 0);
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (const AClayPlayer* ClayPawn = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr))
		{
			UE_LOG(LogClayGreybox, Display, TEXT("[Test] t=%.0f player splits=%d body=%d/%d temp=%d z=%.0f"), ElapsedTime, ClayPawn->Splits(), ClayPawn->GetBody(), ClayPawn->GetBodyMax(), ClayPawn->GetTempLeft(), ClayPawn->GetActorLocation().Z);
		}
	}
	if (Crossed(AutoShotTime + (bScenario ? 10.f : 1.5f)))
	{
		if (UGreyboxArtSubsystem* Art = UGreyboxArtSubsystem::Get(this))
		{
			Art->ExportAll(FPaths::ProjectSavedDir() / TEXT("GreyboxArt"));
		}
		FPlatformMisc::RequestExit(false);
	}
}
