// 音乐关02 / 03 的自动测试（-GreyboxLevel=4 或 5 -GreyboxShot=1 -GreyboxTest）。
// 按路线一段一段真的走、跳、挂摆锤、放粘土；某一段做不到（超时 / 掉下去）就传送补上，日志里写明是哪一段、为什么。
// 设计见 Docs/系统设计/2D关卡-音乐关02-03.md，技术档案《2D关卡-音乐关02-03》。
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayerController.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/Level2Actors.h"
#include "Greybox/MusicActors.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "GenericPlatform/GenericPlatformMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogMusicTest, Log, All);

namespace
{
	enum class EMusicStep : uint8
	{
		Hop,          // 跳到 Target（按住方向，走到脚下平台边缘起跳；目标是移动平台时等它靠近）
		Walk,         // 不跳，一直走到站在 Target 上（走下边缘、滑下斜面）
		Place,        // 放一块粘土：Shape、Pos、Angle（瞬间）
		PlaceOn,      // 放一块方块到 Target（开关）上面（角色挡着时先走开）
		PlaceBeside,  // 在脚下的平台上、离角色远的那一头放一块方块
		Recall,       // 回收范围内的粘土
		Wait,         // 原地等 Param 秒
		WaitMover,    // 站着等移动平台 Target 走到 Param（0～1）
		Bounce,       // 站在音箱上等被震起，空中按住方向落到 Target
		Grab,         // 跳去挂 Target 摆锤（站着的平台是移动平台时等它到高处）
		Ride,         // 挂在摆锤上滑到头再松手，落到 Target。Param 0 = 摆到中间、往右最快时松手；1 = 摆到最右边时松手
		PushRing,     // 把圆环往右推，直到套中
		Seesaw,       // 站到称重跷跷板的小刀那头，等泡泡破、拿到钥匙
		Door,         // 走到门口按 E
		Shot,         // 截图 Name
	};

	struct FMusicStep
	{
		EMusicStep Type;
		FString Target;
		float Param = 0.f;
		EClayShape Shape = EClayShape::Block;
		FVector2D Pos = FVector2D::ZeroVector;
		float Angle = 0.f;
		FString Name;
	};

	FMusicStep Step(EMusicStep Type, const TCHAR* Target = TEXT(""), float Param = 0.f)
	{
		FMusicStep S{ Type, Target };
		S.Param = Param;
		return S;
	}
	FMusicStep PlaceStep(EClayShape Shape, const FVector2D& Pos, float Angle = 0.f)
	{
		FMusicStep S{ EMusicStep::Place };
		S.Shape = Shape;
		S.Pos = Pos;
		S.Angle = Angle;
		return S;
	}
	FMusicStep ShotStep(const TCHAR* Name)
	{
		FMusicStep S{ EMusicStep::Shot };
		S.Name = Name;
		return S;
	}

	/** 两关的路线。Target 是布局 JSON 里 label 的开头（唯一即可） */
	TArray<FMusicStep> BuildRoute(int32 Level)
	{
		using E = EMusicStep;
		TArray<FMusicStep> R;
		if (Level == 4)
		{
			R = {
				ShotStep(TEXT("shot_m2_start.png")),
				Step(E::Hop, TEXT("唱片（左右移动）#1")),
				Step(E::Hop, TEXT("平台1")), Step(E::Hop, TEXT("平台2")), Step(E::Hop, TEXT("平台3")), Step(E::Hop, TEXT("平台4")),
				Step(E::Hop, TEXT("平台5")), Step(E::Hop, TEXT("平台6")), Step(E::Hop, TEXT("平台7")),
				Step(E::Hop, TEXT("海报（上下移动）#1")),
				Step(E::Grab, TEXT("五线谱摆锤")),
				ShotStep(TEXT("shot_m2_hang.png")),
				Step(E::Ride, TEXT("摆锤终点旁的专辑"), 1.f),
				Step(E::Hop, TEXT("平台8")), Step(E::Hop, TEXT("平台9")), Step(E::Hop, TEXT("平台10")),
				Step(E::Hop, TEXT("音箱")),
				Step(E::PlaceOn, TEXT("开关")),
				Step(E::Bounce, TEXT("唱片（左右移动）#2")),
				ShotStep(TEXT("shot_m2_speaker.png")),
				Step(E::Recall),
				Step(E::Hop, TEXT("平台11")), Step(E::Hop, TEXT("平台12")),
				// 平台12 → 13 跳不过：落到收音机上，放一块（分裂 1 块才会被震起）
				Step(E::Walk, TEXT("第二台收音机")),
				Step(E::PlaceBeside),
				Step(E::Bounce, TEXT("平台13")),
				Step(E::Recall),
				ShotStep(TEXT("shot_m2_radio.png")),
				Step(E::WaitMover, TEXT("平台（在浅灰"), 0.05f),
				Step(E::Walk, TEXT("平台（在浅灰")),
				ShotStep(TEXT("shot_m2_slide.png")),
				Step(E::Seesaw, TEXT("称重跷跷板")),
				ShotStep(TEXT("shot_m2_key.png")),
				Step(E::Hop, TEXT("海报（上下移动）#2")),
				Step(E::Hop, TEXT("门下的台子")),
				Step(E::Door),
			};
		}
		else
		{
			R = {
				ShotStep(TEXT("shot_m3_start.png")),
				// 出生点左右的地上放 4 块（分裂 4 块才会被震到高空）
				// 素材放大 1.3 倍后音箱变宽（右边缘 286），紧贴着放（决策 T26）；粘土没放大，间隔还是 62；挂上摆锤时最远那块要在回收范围内
				PlaceStep(EClayShape::Block, FVector2D(320.0, 31.0)), PlaceStep(EClayShape::Block, FVector2D(382.0, 31.0)),
				PlaceStep(EClayShape::Block, FVector2D(444.0, 31.0)), PlaceStep(EClayShape::Block, FVector2D(506.0, 31.0)),
				Step(E::Grab, TEXT("五线谱摆锤1")),
				Step(E::Recall),
				ShotStep(TEXT("shot_m3_hang.png")),
				Step(E::Ride, TEXT("钢琴键A")),
				Step(E::Hop, TEXT("钢琴键B")), Step(E::Hop, TEXT("钢琴键C")),
				// 长条搭桥：C 的右上角 → D 的左上角（决策 M8）
				PlaceStep(EClayShape::Bar, FVector2D::ZeroVector, -1.f),
				Step(E::Walk, TEXT("钢琴键D")),
				Step(E::Recall),
				ShotStep(TEXT("shot_m3_bridge.png")),
				Step(E::Walk, TEXT("专辑（上面有开关）")),
				Step(E::PlaceOn, TEXT("开关")),
				Step(E::Hop, TEXT("钢琴键（开关控制")),
				Step(E::WaitMover, TEXT("钢琴键（开关控制"), 1.f),
				ShotStep(TEXT("shot_m3_lift.png")),
				Step(E::Hop, TEXT("钢琴键G")), Step(E::Hop, TEXT("钢琴键H")), Step(E::Hop, TEXT("钢琴键I")),
				// 长条梯子：J 的右上角 → K（圆环从上面滚下去）。先搭好再跳上 J，免得跳上去时把圆环直接推下去
				PlaceStep(EClayShape::Bar, FVector2D::ZeroVector, -2.f),
				Step(E::Hop, TEXT("钢琴键J")),
				Step(E::PushRing),
				ShotStep(TEXT("shot_m3_ring.png")),
				Step(E::Recall),
				Step(E::Hop, TEXT("钢琴键L")),
				ShotStep(TEXT("shot_m3_key.png")),
				Step(E::Hop, TEXT("唱片（左右移动）")),
				Step(E::Hop, TEXT("钢琴键M")), Step(E::Hop, TEXT("钢琴键N")), Step(E::Hop, TEXT("钢琴键O")),
				Step(E::Hop, TEXT("海报（上下移动）")),
				Step(E::Grab, TEXT("五线谱摆锤2")),
				Step(E::Ride, TEXT("钢琴键P"), 1.f),
				Step(E::Hop, TEXT("钢琴键Q")), Step(E::Hop, TEXT("钢琴键R")),
				Step(E::Walk, TEXT("收音机")),
				Step(E::Bounce, TEXT("钢琴键S")),
				Step(E::Hop, TEXT("钢琴键T")),
				Step(E::Door),
			};
		}
		return R;
	}
}

void AClayGameMode::TickAutoTestMusic(float DeltaSeconds, float Prev)
{
	auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
	const FString ShotDir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");
	auto Shot = [&](const FString& Name) { FScreenshotRequest::RequestScreenshot(ShotDir / Name, true, false); };
	if (!FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest")))
	{
		if (Crossed(AutoShotTime))
		{
			Shot(FString::Printf(TEXT("shot_m%d_start.png"), LevelIndex - 2));
		}
		if (Crossed(AutoShotTime + 1.5f))
		{
			FinishAutoTest();
		}
		return;
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AClayPlayer* P = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr);
	if (!P || ElapsedTime < AutoShotTime)
	{
		return;
	}
	static TArray<FMusicStep> Route;
	static int32 RouteLevel = -1;
	static int32 Teleports = 0;
	static int32 LastFallCount = 0;
	static TArray<FString> Notes;
	static int32 StageTeleports = 0;
	if (RouteLevel != LevelIndex)
	{
		Route = BuildRoute(LevelIndex);
		RouteLevel = LevelIndex;
		MusicStage = 0;
		MusicStageTime = 0.f;
		Teleports = 0;
		LastFallCount = FallCount;
		Notes.Reset();
	}

	UCharacterMovementComponent* Move = P->GetCharacterMovement();
	const FVector Loc = P->GetActorLocation();
	const float HalfH = P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Feet = Loc.Z - HalfH;
	const bool bGround = Move->IsMovingOnGround();
	const FClayTuning& T = FClayTuning::Get();
	MusicStageTime += DeltaSeconds;

	if (FMath::FloorToInt(Prev * 4.f) != FMath::FloorToInt(ElapsedTime * 4.f))
	{
		UE_LOG(LogMusicTest, Display, TEXT("[Music] t=%.2f 段 %d 角色=(%.0f, %.0f) v=(%.0f, %.0f) 地面=%d 挂着=%d 本体=%d"), ElapsedTime, MusicStage, Loc.X, Feet, Move->Velocity.X, Move->Velocity.Z, bGround ? 1 : 0, P->IsHanging() ? 1 : 0, P->GetBody());
	}

	// ---- 小工具 ----
	auto FindLabeled = [this](const FString& Key) -> AGreyboxActor*
	{
		// "名字#2" = 第 2 个以「名字」开头的物件
		FString Prefix = Key;
		int32 Nth = 1;
		FString Left, Right;
		if (Key.Split(TEXT("#"), &Left, &Right))
		{
			Prefix = Left;
			Nth = FCString::Atoi(*Right);
		}
		TArray<AGreyboxActor*> All;
		GetLabeledActors(All);
		for (AGreyboxActor* A : All)
		{
			if (A->Label.StartsWith(Prefix) && --Nth == 0)
			{
				return A;
			}
		}
		return nullptr;
	};
	auto BoxOf = [](const AActor* A) -> FBox
	{
		if (const AStaffRail* Rail = Cast<AStaffRail>(A))
		{
			const FVector2D B = Rail->GetBobPos();
			return FBox(FVector(B.X - 20.0, -10.0, B.Y - 20.0), FVector(B.X + 20.0, 10.0, B.Y + 20.0));
		}
		// 根是挡人的碰撞体（平台、移动平台、音箱机身）就只用它，不算天线之类的附件
		if (const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(A->GetRootComponent()))
		{
			if (Root->IsCollisionEnabled() && Root->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
			{
				return Root->Bounds.GetBox();
			}
		}
		FBox Box(ForceInit);
		A->ForEachComponent<UPrimitiveComponent>(false, [&](const UPrimitiveComponent* C)
		{
			if (C->IsCollisionEnabled() && C->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
			{
				Box += C->Bounds.GetBox();
			}
		});
		return Box;
	};
	auto Next = [&](const TCHAR* Note)
	{
		UE_LOG(LogMusicTest, Display, TEXT("[Music] 段 %d 完成：%s（t=%.2f 角色=(%.0f, %.0f) 本体=%d）"), MusicStage, Note, ElapsedTime, Loc.X, Feet, P->GetBody());
		++MusicStage;
		MusicStageTime = 0.f;
		StageTeleports = 0;
		P->MoveInput(0.f);
	};
	auto TeleportOnto = [&](const AActor* Target, const TCHAR* Why)
	{
		const FBox B = BoxOf(Target);
		const FVector2D Pos(B.GetCenter().X, B.Max.Z + HalfH + 4.0);
		const FString Note = FString::Printf(TEXT("段 %d「%s」%s → 传送到 (%.0f, %.0f)"), MusicStage, *Route[MusicStage].Target, Why, Pos.X, Pos.Y - HalfH);
		UE_LOG(LogMusicTest, Warning, TEXT("[Music] 用传送补上：%s"), *Note);
		Notes.Add(Note);
		++Teleports;
		MusicStageTime = 0.f;
		if (++StageTeleports > 2)
		{
			UE_LOG(LogMusicTest, Error, TEXT("[Music] 段 %d 传送了 3 次还不行，跳过"), MusicStage);
			Next(TEXT("跳过"));
			return;
		}
		if (AStaffRail* Rail = Cast<AStaffRail>(P->GetHangingOn()))
		{
			Rail->Release();
		}
		P->SetActorLocation(Clay2D::To3D(Pos), false, nullptr, ETeleportType::TeleportPhysics);
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity = FVector::ZeroVector;
		LastFallCount = FallCount;
	};
	auto PlacePiece = [&](EClayShape Shape, const FVector2D& Pos, float Angle) -> AClayPiece*
	{
		if (!P->CanSplit())
		{
			UE_LOG(LogMusicTest, Warning, TEXT("[Music] 不能再分裂了，跳过 (%.0f, %.0f)"), Pos.X, Pos.Y);
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
		if (Piece)
		{
			Piece->Init(Shape, Angle, true, false);
			RegisterPiece(Piece);
			P->OnPiecePlaced(Piece);
		}
		return Piece;
	};
	auto RecallInRange = [&]()
	{
		int32 Count = 0;
		for (const TWeakObjectPtr<AClayPiece>& Piece : Pieces)
		{
			if (Piece.IsValid() && P->OwnsPiece(Piece.Get()) && !Piece->IsRecalling()
				&& FVector2D::Distance(Piece->GetPos2D(), Clay2D::To2D(Loc)) <= T.PlaceRange)
			{
				Piece->BeginRecall(P);
				++Count;
			}
		}
		RefreshStuckPieces();
		return Count;
	};
	auto OnTarget = [&](const AActor* Target)
	{
		if (!bGround || !Target)
		{
			return false;
		}
		const AActor* FloorActor = Move->CurrentFloor.HitResult.GetActor();
		if (FloorActor == Target)
		{
			return true;
		}
		// 站在目标顶上的小物件上（专辑上的开关）也算
		const FBox TB = BoxOf(Target);
		return Loc.X > TB.Min.X && Loc.X < TB.Max.X && FMath::Abs(Feet - TB.Max.Z) < 20.f;
	};

	if (!Route.IsValidIndex(MusicStage))
	{
		if (MusicStage == Route.Num() && MusicStageTime > 1.f)
		{
			int32 GoalsDone = 0, GoalsTotal = 0;
			GetGoalProgress(GoalsDone, GoalsTotal);
			UE_LOG(LogMusicTest, Display, TEXT("[Music] 结果：关卡 %d 钥匙=%d 收集物=%d/%d 通关=%d 目标=%d/%d 掉地=%d 传送补救=%d"), LevelIndex, bHasKey ? 1 : 0, StarsGot, StarsTotal, bComplete ? 1 : 0, GoalsDone, GoalsTotal, FallCount, Teleports);
			for (const FString& N : Notes)
			{
				UE_LOG(LogMusicTest, Display, TEXT("[Music]   传送：%s"), *N);
			}
			Shot(FString::Printf(TEXT("shot_m%d_end.png"), LevelIndex - 2));
			++MusicStage;
			MusicStageTime = 0.f;
		}
		else if (MusicStage > Route.Num() && MusicStageTime > 1.f)
		{
			FinishAutoTest();
		}
		return;
	}

	const FMusicStep& S = Route[MusicStage];
	AGreyboxActor* Target = S.Target.IsEmpty() ? nullptr : FindLabeled(S.Target);
	const bool bNeedsTarget = S.Type == EMusicStep::Hop || S.Type == EMusicStep::PlaceOn || S.Type == EMusicStep::Walk || S.Type == EMusicStep::WaitMover || S.Type == EMusicStep::Bounce
		|| S.Type == EMusicStep::Grab || S.Type == EMusicStep::Ride || S.Type == EMusicStep::PlaceOn || S.Type == EMusicStep::Seesaw;
	if (bNeedsTarget && !Target)
	{
		UE_LOG(LogMusicTest, Error, TEXT("[Music] 段 %d 找不到物件「%s」，跳过"), MusicStage, *S.Target);
		Next(TEXT("跳过"));
		return;
	}
	// 掉到地面（被送回起点）：这一段失败，传送补上
	if (FallCount != LastFallCount && Target && S.Type != EMusicStep::Grab)
	{
		TeleportOnto(Target, TEXT("掉到地面"));
		return;
	}
	const float Timeout = S.Type == EMusicStep::Ride ? 20.f : 12.f;

	switch (S.Type)
	{
	case EMusicStep::Shot:
		Shot(S.Name);
		Next(*S.Name);
		break;

	case EMusicStep::Hop:
	case EMusicStep::Walk:
	{
		if (OnTarget(Target))
		{
			const FBox TB = BoxOf(Target);
			// 站稳到平台中间附近再算完成（移动平台上不追）
			if (Cast<AMovingPlatform>(Target) || FMath::Abs(Loc.X - TB.GetCenter().X) < FMath::Max(TB.GetExtent().X - 45.0, 10.0))
			{
				Next(S.Type == EMusicStep::Hop ? TEXT("跳到了") : TEXT("走到了"));
				break;
			}
			P->MoveInput(FMath::Sign(TB.GetCenter().X - Loc.X));
			break;
		}
		if (MusicStageTime > Timeout)
		{
			TeleportOnto(Target, TEXT("超时"));
			break;
		}
		const FBox TB = BoxOf(Target);
		const float Dir = TB.GetCenter().X >= Loc.X ? 1.f : -1.f;
		if (!bGround)
		{
			// 空中：到了目标上方就不再往前（免得冲过头）
			const bool bAbove = Loc.X > TB.Min.X + 30.0 && Loc.X < TB.Max.X - 30.0 && Feet > TB.Max.Z - 5.0;
			P->MoveInput(bAbove ? 0.f : Dir);
			break;
		}
		if (S.Type == EMusicStep::Walk)
		{
			P->MoveInput(Dir);
			break;
		}
		const UPrimitiveComponent* FloorComp = Move->CurrentFloor.HitResult.GetComponent();
		const FBox FB = FloorComp ? FloorComp->Bounds.GetBox() : FBox(Loc, Loc);
		const bool bAtEdge = Dir > 0.f ? Loc.X > FB.Max.X - 16.0 : Loc.X < FB.Min.X + 16.0;
		const float Gap = Dir > 0.f ? TB.Min.X - Loc.X : Loc.X - TB.Max.X;
		const float Rise = TB.Max.Z - Feet;
		if (!bAtEdge && Gap > 0.f)
		{
			P->MoveInput(Dir);
			break;
		}
		// 目标是移动平台：等它靠近、高度合适再跳
		const float Apex = FMath::Square(T.JumpBase + T.JumpPerSplit * P->Splits()) / (2.f * 980.f * T.HeavyGravityScale);
		const bool bGood = Rise < Apex - 12.f && Gap < 175.f && Rise > -350.f;
		const bool bMoving = Cast<AMovingPlatform>(Target) || Cast<AMovingPlatform>(Move->CurrentFloor.HitResult.GetActor());
		if (bMoving && !bGood && MusicStageTime < 9.f)
		{
			P->MoveInput(0.f);
			break;
		}
		P->JumpInput();
		P->MoveInput(Dir);
		break;
	}

	case EMusicStep::Place:
	{
		FVector2D Pos = S.Pos;
		float Angle = S.Angle;
		if (S.Angle < 0.f)
		{
			// 长条：按两个平台的角算位置和角度（-1 = C → D 的桥，-2 = J → K 的梯子）
			const bool bBridge = S.Angle > -1.5f;
			const AActor* A = FindLabeled(bBridge ? TEXT("钢琴键C") : TEXT("钢琴键J"));
			const AActor* B = FindLabeled(bBridge ? TEXT("钢琴键D") : TEXT("钢琴键K"));
			if (A && B)
			{
				const FBox BA = BoxOf(A), BB = BoxOf(B);
				// 桥：两头各搭在平台角上 10；梯子：从 J 的右上角开始，按长条全长往右下搭到 K 上
				const float Len = GreyArt::ClaySize(EClayShape::Bar).X;
				const FVector2D From(BA.Max.X - (bBridge ? 10.0 : 0.0), BA.Max.Z);
				FVector2D To(BB.Min.X + 10.0, BB.Max.Z);
				if (!bBridge)
				{
					const float Drop = From.Y - To.Y;
					To = FVector2D(From.X + FMath::Sqrt(FMath::Max(Len * Len - Drop * Drop, 1.f)), To.Y);
				}
				const FVector2D D = (To - From).GetSafeNormal();
				Angle = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
				const float Thick = GreyArt::ClaySize(EClayShape::Bar).Y;
				Pos = (From + To) * 0.5 + FVector2D(-D.Y, D.X) * (Thick * 0.5 + 1.0);
				UE_LOG(LogMusicTest, Display, TEXT("[Music] 长条：(%.0f, %.0f) → (%.0f, %.0f)，长 %.0f（长条 %.0f），角度 %.1f°"), From.X, From.Y, To.X, To.Y, (To - From).Size(), GreyArt::ClaySize(EClayShape::Bar).X, Angle);
				// 桥：用玩家拖放时的吸附算出来的位置放（验证决策 T24 的吸附）
				FVector2D SnapPos = Pos;
				float SnapAngle = Angle;
				if (bBridge && AClayPlayerController::DebugSnapBar(GetWorld(), SnapPos, SnapAngle))
				{
					UE_LOG(LogMusicTest, Display, TEXT("[Music] 长条吸附：(%.0f, %.0f) %.1f° → (%.0f, %.0f) %.1f°"), Pos.X, Pos.Y, Angle, SnapPos.X, SnapPos.Y, SnapAngle);
					Pos = SnapPos;
					Angle = SnapAngle;
				}
				else if (bBridge)
				{
					UE_LOG(LogMusicTest, Warning, TEXT("[Music] 长条没有吸附到 C / D 的边角上"));
				}
			}
		}
		PlacePiece(S.Shape, Pos, Angle);
		Next(TEXT("放下粘土"));
		break;
	}

	case EMusicStep::PlaceOn:
	{
		const FBox TB = BoxOf(Target);
		const float Half = GreyArt::ClaySize(EClayShape::Block).X * 0.5f;
		const float Radius = P->GetCapsuleComponent()->GetScaledCapsuleRadius();
		const float Clear = Radius + Half + 4.f;
		const float Dx = Loc.X - TB.GetCenter().X;
		if (FMath::Abs(Dx) < Clear && MusicStageTime < 3.f)
		{
			P->MoveInput(Dx >= 0.f ? 1.f : -1.f); // 角色挡着开关：先走开一点
			break;
		}
		P->MoveInput(0.f);
		PlacePiece(EClayShape::Block, FVector2D(TB.GetCenter().X, TB.Max.Z + GreyArt::ClaySize(EClayShape::Block).Y * 0.5f + 1.0), 0.f);
		Next(TEXT("粘土压在开关上"));
		break;
	}

	case EMusicStep::PlaceBeside:
	{
		if (!bGround)
		{
			break;
		}
		const UPrimitiveComponent* FloorComp = Move->CurrentFloor.HitResult.GetComponent();
		const FBox FB = FloorComp ? FloorComp->Bounds.GetBox() : FBox(Loc, Loc);
		const FVector2D Size = GreyArt::ClaySize(EClayShape::Block);
		const float X = Loc.X > FB.GetCenter().X ? FB.Min.X + Size.X * 0.5f + 2.0 : FB.Max.X - Size.X * 0.5f - 2.0;
		PlacePiece(EClayShape::Block, FVector2D(X, FB.Max.Z + Size.Y * 0.5f + 1.0), 0.f);
		Next(TEXT("脚下放一块"));
		break;
	}

	case EMusicStep::Recall:
		UE_LOG(LogMusicTest, Display, TEXT("[Music] 回收了 %d 块"), RecallInRange());
		Next(TEXT("回收"));
		break;

	case EMusicStep::Wait:
		if (MusicStageTime > S.Param)
		{
			Next(TEXT("等待"));
		}
		break;

	case EMusicStep::WaitMover:
	{
		const AMovingPlatform* M = Cast<AMovingPlatform>(Target);
		P->MoveInput(0.f);
		if (M && FMath::Abs(M->GetAlpha() - S.Param) < 0.03f)
		{
			Next(TEXT("移动平台到位"));
		}
		else if (MusicStageTime > 15.f)
		{
			Next(TEXT("超时：移动平台没到位"));
		}
		break;
	}

	case EMusicStep::Bounce:
	{
		if (OnTarget(Target))
		{
			Next(TEXT("被音箱震上去了"));
			break;
		}
		if (MusicStageTime > Timeout)
		{
			TeleportOnto(Target, TEXT("没被震上去"));
			break;
		}
		const FBox TB = BoxOf(Target);
		const float Dir = TB.GetCenter().X >= Loc.X ? 1.f : -1.f;
		// 目标是左右移动的平台（唱片）：起跳那一刻估一下飞到唱片高度时（约 0.9 秒后、往前飞 285，再远就低于唱片顶面了）唱片在不在脚下，
		// 不在就不往前飞，落回音箱等下一拍。
		// 不等的话，前面挂摆锤早一个周期或晚一个周期，到这里唱片的位置就不一样，有时会掉到地上
		if (Cast<AMovingPlatform>(Target))
		{
			const float MX = TB.GetCenter().X;
			BounceMoverVX = (MusicStageTime > DeltaSeconds * 1.5f && DeltaSeconds > 0.f) ? (MX - BounceMoverPrevX) / DeltaSeconds : 0.f;
			BounceMoverPrevX = MX;
			if (bGround)
			{
				bBounceGo = false;
			}
			else if (bBounceWasGround)
			{
				const float Land = Loc.X + Dir * 285.f;
				// 只在唱片朝这边走的时候飞：停在近端的那一下不知道还要停多久，飞到一半它往回走就落空了
				bBounceGo = BounceMoverVX * Dir < -20.f && FMath::Abs(MX + BounceMoverVX * 0.9f - Land) < TB.GetExtent().X - 15.f;
				UE_LOG(LogMusicTest, Display, TEXT("[Music] 段 %d 起跳：唱片 x=%.0f 速度 %.0f 半宽 %.0f，预计落点 %.0f → %s"), MusicStage, MX, BounceMoverVX, TB.GetExtent().X, Land, bBounceGo ? TEXT("飞过去") : TEXT("等下一拍"));
			}
			bBounceWasGround = bGround;
		}
		else
		{
			bBounceGo = true;
		}
		// 被震起来往上飞时就按方向键（音箱放大后变宽，要飞得更远，决策 T26）；在音箱上站着不动
		// 移动平台要飞到中间附近才松手（落在边上的话，平台往外走就从脚下滑走了）
		const bool bAbove = Cast<AMovingPlatform>(Target) ? FMath::Abs(Loc.X - TB.GetCenter().X) < 25.0 : (Loc.X > TB.Min.X + 30.0 && Loc.X < TB.Max.X - 30.0);
		const bool bRising = P->GetVelocity().Z > 250.0;
		P->MoveInput(!bGround && bBounceGo && (Feet > TB.Max.Z + 10.0 || bRising) && !bAbove ? Dir : 0.f);
		break;
	}

	case EMusicStep::Grab:
	{
		AStaffRail* Rail = Cast<AStaffRail>(Target);
		if (P->IsHanging())
		{
			Next(TEXT("挂上摆锤"));
			break;
		}
		if (MusicStageTime > Timeout + 8.f)
		{
			const FVector2D Bob = Rail->GetBobPos();
			UE_LOG(LogMusicTest, Warning, TEXT("[Music] 用传送补上：段 %d 没挂上摆锤 → 传送到音符旁"), MusicStage);
			Notes.Add(FString::Printf(TEXT("段 %d「%s」没挂上 → 传送到音符旁"), MusicStage, *S.Target));
			++Teleports;
			P->SetActorLocation(Clay2D::To3D(Bob + FVector2D(0.0, -HalfH - 10.0)), false, nullptr, ETeleportType::TeleportPhysics);
			MusicStageTime = 0.f;
			LastFallCount = FallCount;
			break;
		}
		if (FallCount != LastFallCount)
		{
			UE_LOG(LogMusicTest, Warning, TEXT("[Music] 段 %d：没挂上，掉到地面（回起点后再试）"), MusicStage);
			LastFallCount = FallCount;
		}
		const FVector2D Bob = Rail->GetBobPos();
		const float Dir = Bob.X >= Loc.X ? 1.f : -1.f;
		if (!bGround)
		{
			// 空中：往音符那边靠（被音箱震起来的，到了音符高度附近才靠过去）
			P->MoveInput(Feet > Bob.Y - HalfH * 2.0 - 40.0 ? Dir : 0.f);
			break;
		}
		// 站在移动平台（上下移动的海报）上：等升到高处、音符摆过来再跳
		const AActor* FloorActor = Move->CurrentFloor.HitResult.GetActor();
		if (const AMovingPlatform* M = Cast<AMovingPlatform>(FloorActor))
		{
			const bool bHigh = M->GetAlpha() > 0.9f;
			const bool bComing = FMath::Abs(Bob.X - Loc.X) < 180.f && Rail->GetBobVelocity().X * Dir < 0.f;
			if (bHigh && bComing)
			{
				P->JumpInput();
				P->MoveInput(Dir);
			}
			else
			{
				P->MoveInput(0.f);
			}
			break;
		}
		// 站在音箱上（出生点）：不动，等音箱把人震起来
		P->MoveInput(0.f);
		break;
	}

	case EMusicStep::Ride:
	{
		AStaffRail* Rail = Cast<AStaffRail>(P->GetHangingOn());
		if (Rail)
		{
			// 到头后松手：摆到中间往右最快时（飞得远），或摆到最右边时（几乎直着落下）
			const FVector2D Bob = Rail->GetBobPos();
			const float Vx = Rail->GetBobVelocity().X;
			const bool bFast = Vx > 120.f && Bob.X > Rail->GetEnd().X - 10.0;
			const bool bExtreme = FMath::Abs(Vx) < 40.f && Bob.X > Rail->GetEnd().X + 20.0;
			if (Rail->IsAtEnd() && (S.Param > 0.5f ? bExtreme : bFast))
			{
				Rail->Release();
			}
			break;
		}
		if (OnTarget(Target))
		{
			Next(TEXT("松手落到平台"));
			break;
		}
		if (MusicStageTime > Timeout)
		{
			TeleportOnto(Target, TEXT("松手后没落到平台"));
			break;
		}
		const FBox TB = BoxOf(Target);
		const bool bAbove = Loc.X > TB.Min.X + 30.0 && Loc.X < TB.Max.X - 30.0;
		P->MoveInput(bGround || bAbove ? 0.f : (TB.GetCenter().X > Loc.X ? 1.f : -1.f));
		break;
	}

	case EMusicStep::PushRing:
	{
		ARing* Ring = nullptr;
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			Ring = Ring ? Ring : Cast<ARing>(A.Get());
		}
		if (RingsTotal > 0 && RingsDone >= RingsTotal)
		{
			Next(TEXT("圆环套中"));
			break;
		}
		if (!Ring || MusicStageTime > 20.f)
		{
			UE_LOG(LogMusicTest, Warning, TEXT("[Music] 用传送补上：段 %d 圆环没推进针里 → 圆环放到针尖上方"), MusicStage);
			Notes.Add(FString::Printf(TEXT("段 %d 圆环没推进针里 → 圆环放到针尖上方"), MusicStage));
			++Teleports;
			if (Ring && Pegs.Num() > 0)
			{
				Ring->SetActorLocation(FVector(Pegs[0].X, 0.0, Pegs[0].TipZ + 60.0), false, nullptr, ETeleportType::TeleportPhysics);
				Ring->SetVelocity2D(FVector2D::ZeroVector);
			}
			MusicStageTime = 5.f;
			break;
		}
		// 站在圆环左边一直往右推；推到下面的钢琴键右边缘附近就停（圆环自己滚下去）
		const AActor* K = FindLabeled(TEXT("钢琴键K"));
		const float StopX = K ? BoxOf(K).Max.X - 50.0 : 1e9;
		P->MoveInput(Loc.X < StopX ? 1.f : 0.f);
		break;
	}

	case EMusicStep::Seesaw:
	{
		if (bHasKey)
		{
			Next(TEXT("拿到钥匙"));
			break;
		}
		if (MusicStageTime > Timeout + 6.f)
		{
			UE_LOG(LogMusicTest, Warning, TEXT("[Music] 用传送补上：段 %d 没拿到钥匙 → 直接给钥匙"), MusicStage);
			Notes.Add(FString::Printf(TEXT("段 %d 没拿到钥匙 → 直接给钥匙"), MusicStage));
			++Teleports;
			OnKeyTaken();
			break;
		}
		// 跳上小刀那头（左端）后站在左边：往跷跷板左端走
		const FVector Pivot = Target->GetActorLocation();
		const float GoalX = Pivot.X - 170.f * FClayTuning::Get().ObjectScale;
		if (!bGround)
		{
			P->MoveInput(Loc.X < GoalX - 20.f ? 1.f : (Loc.X > GoalX + 20.f ? -1.f : 0.f));
			break;
		}
		const AActor* FloorActor = Move->CurrentFloor.HitResult.GetActor();
		if (FloorActor == Target)
		{
			P->MoveInput(Loc.X < GoalX - 15.f ? 1.f : (Loc.X > GoalX + 15.f ? -1.f : 0.f));
			break;
		}
		// 还在移动平台上：到它的右端起跳
		const UPrimitiveComponent* FloorComp = Move->CurrentFloor.HitResult.GetComponent();
		const FBox FB = FloorComp ? FloorComp->Bounds.GetBox() : FBox(Loc, Loc);
		if (Loc.X > FB.Max.X - 16.0)
		{
			const AMovingPlatform* M = Cast<AMovingPlatform>(FloorActor);
			if (!M || M->GetAlpha() > 0.97f || Pivot.X - 260.f * FClayTuning::Get().ObjectScale - Loc.X < 120.f)
			{
				P->JumpInput();
				P->MoveInput(1.f);
			}
			else
			{
				P->MoveInput(0.f);
			}
		}
		else
		{
			P->MoveInput(1.f);
		}
		break;
	}

	case EMusicStep::Door:
	{
		if (bComplete)
		{
			Next(TEXT("通关"));
			break;
		}
		if (MusicStageTime > Timeout)
		{
			Next(TEXT("超时：没开门"));
			break;
		}
		ALockedDoor* Door = nullptr;
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			Door = Door ? Door : Cast<ALockedDoor>(A.Get());
		}
		if (!Door)
		{
			Next(TEXT("没有门"));
			break;
		}
		if (Door->IsPlayerNear())
		{
			P->MoveInput(0.f);
			Shot(FString::Printf(TEXT("shot_m%d_door.png"), LevelIndex - 2));
			Interact();
			break;
		}
		P->MoveInput(Door->GetActorLocation().X > Loc.X ? 1.f : -1.f);
		break;
	}
	}

	if (ElapsedTime > 300.f && MusicStage < Route.Num())
	{
		UE_LOG(LogMusicTest, Error, TEXT("[Music] 总超时（段 %d）"), MusicStage);
		MusicStage = Route.Num();
		MusicStageTime = 0.f;
	}
}
