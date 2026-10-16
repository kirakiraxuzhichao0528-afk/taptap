// 套圈关02（关卡 6）的自动测试（-GreyboxLevel=6 -GreyboxShot=1 -GreyboxTest）。
// 按路线一段一段真的走、跳、游、踩按钮送圈、戳水宝宝、砸跷跷板、钻管道；做不到（超时）就传送 / 直接补上，日志里写明是哪一段、为什么。
// 粘土的放置不检查分裂范围（测试直接生成），其余都走正常的物理和规则。设计见 Docs/系统设计/2D关卡-套圈关02.md。
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/Level6Actors.h"
#include "Greybox/MusicActors.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "GenericPlatform/GenericPlatformMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogRing02Test, Log, All);

namespace
{
	enum class ERStep : uint8
	{
		Hop,       // 跳到 Target（同音乐关）
		Walk,      // 一直走到站在 Target 上
		Bridge,    // 长条搭坡：中间平台的左上角 → 按钮平台的右上角
		Recall,    // 回收范围内的粘土
		Feed,      // 站在送圈按钮上，圆环到 Target（珊瑚）正上方时跳起来松开，直到套中
		Pop,       // 往 Target（水宝宝）头上放一块三角，破了以后走过去拿奖励
		WalkOff,   // 往 Param 方向（+1 / -1）一直走，直到进水
		DropHere,  // 在角色身后的水底放一块方块（分裂 1 块）
		SwimTo,    // 在水里游到 Pos
		Smash,     // 往跷跷板 Target 翘起的一端上方放一块方块，等圆环套中第三根珊瑚
		Pipe,      // 游到水下管道 Target 的管口上（等管道下面的移动平台 Name 过来）
		Exit,      // 往出口走 / 沉下去，直到通关
		Shot,      // 截图 Name
	};

	struct FRStep
	{
		ERStep Type;
		FString Target;
		float Param = 0.f;
		FVector2D Pos = FVector2D::ZeroVector;
		FString Name;
	};

	FRStep RS(ERStep Type, const TCHAR* Target = TEXT(""), float Param = 0.f)
	{
		FRStep S{ Type, Target };
		S.Param = Param;
		return S;
	}
	FRStep SwimStep(float X, float Z)
	{
		FRStep S{ ERStep::SwimTo };
		S.Pos = FVector2D(X, Z);
		return S;
	}
	FRStep ShotStep(const TCHAR* Name)
	{
		FRStep S{ ERStep::Shot };
		S.Name = Name;
		return S;
	}

	TArray<FRStep> BuildRoute()
	{
		using E = ERStep;
		FRStep PipeStep = RS(E::Pipe, TEXT("水下管道"));
		PipeStep.Name = TEXT("移动平台（管道下面）");
		return {
			ShotStep(TEXT("shot_r2_start.png")),
			RS(E::Hop, TEXT("放青色泡泡的平台")),
			RS(E::Pop, TEXT("奖励水宝宝A")),
			RS(E::Recall),
			RS(E::Hop, TEXT("中间平台")),
			RS(E::Bridge),
			ShotStep(TEXT("shot_r2_bridge.png")),
			RS(E::Walk, TEXT("按钮平台")),
			RS(E::Recall),
			RS(E::Feed, TEXT("珊瑚1")),
			ShotStep(TEXT("shot_r2_feed1.png")),
			RS(E::Feed, TEXT("珊瑚2")),
			ShotStep(TEXT("shot_r2_feed2.png")),
			RS(E::WalkOff, TEXT(""), 1.f),
			ShotStep(TEXT("shot_r2_water.png")),
			RS(E::DropHere),
			SwimStep(3000.f, 120.f),
			ShotStep(TEXT("shot_r2_coins.png")),
			SwimStep(3700.f, 40.f),
			SwimStep(4300.f, 40.f),
			ShotStep(TEXT("shot_r2_fish.png")),
			SwimStep(4600.f, 40.f),
			RS(E::Smash, TEXT("跷跷板")),
			ShotStep(TEXT("shot_r2_seesaw.png")),
			SwimStep(4300.f, 40.f),
			SwimStep(3600.f, 40.f),
			PipeStep,
			ShotStep(TEXT("shot_r2_pipe.png")),
			RS(E::Hop, TEXT("平台")),
			RS(E::Hop, TEXT("上面那组移动平台")),
			ShotStep(TEXT("shot_r2_movers.png")),
			RS(E::Hop, TEXT("平台1")), RS(E::Hop, TEXT("平台2")), RS(E::Hop, TEXT("平台3")), RS(E::Hop, TEXT("平台4")),
			RS(E::Pop, TEXT("奖励水宝宝B")),
			RS(E::Recall),
			RS(E::Hop, TEXT("平台5")), RS(E::Hop, TEXT("平台6")), RS(E::Hop, TEXT("平台7")),
			RS(E::Pop, TEXT("奖励水宝宝C")),
			RS(E::Recall),
			ShotStep(TEXT("shot_r2_exit.png")),
			RS(E::Exit),
		};
	}
}

void AClayGameMode::TickAutoTestRing02(float DeltaSeconds, float Prev)
{
	auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
	const FString ShotDir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");
	auto Shot = [&](const FString& Name) { FScreenshotRequest::RequestScreenshot(ShotDir / Name, true, false); };
	if (!FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest")))
	{
		if (Crossed(AutoShotTime))
		{
			Shot(TEXT("shot_r2_start.png"));
		}
		if (Crossed(AutoShotTime + 1.5f))
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AClayPlayer* P = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr);
	if (!P || ElapsedTime < AutoShotTime)
	{
		return;
	}
	static TArray<FRStep> Route;
	static bool bRouteBuilt = false;
	static int32 Fixes = 0;
	static TArray<FString> Notes;
	static int32 StageTries = 0;
	static int32 StarsAtStart = 0;
	static TWeakObjectPtr<AClayPiece> StagePiece;
	if (!bRouteBuilt)
	{
		bRouteBuilt = true;
		Route = BuildRoute();
		MusicStage = 0;
		MusicStageTime = 0.f;
		Fixes = 0;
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
		UE_LOG(LogRing02Test, Display, TEXT("[Ring02] t=%.2f 段 %d 角色=(%.0f, %.0f) v=(%.0f, %.0f) 地面=%d 水里=%d 游=%d 本体=%d 圆环=%d/%d 奖励=%d/%d 星星=%d/%d"), ElapsedTime, MusicStage, Loc.X, Feet,
			Move->Velocity.X, Move->Velocity.Z, bGround ? 1 : 0, P->IsInWater() ? 1 : 0, P->IsSwimming() ? 1 : 0, P->GetBody(), RingsDone, RingsTotal, StarsGot, StarsTotal, CoinsGot, CoinsTotal);
	}

	// ---- 小工具 ----
	auto FindLabeled = [this](const FString& Prefix) -> AGreyboxActor*
	{
		TArray<AGreyboxActor*> All;
		GetLabeledActors(All);
		for (AGreyboxActor* A : All)
		{
			if (A->Label.StartsWith(Prefix))
			{
				return A;
			}
		}
		return nullptr;
	};
	auto BoxOf = [](const AActor* A) -> FBox
	{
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
		UE_LOG(LogRing02Test, Display, TEXT("[Ring02] 段 %d 完成：%s（t=%.2f 角色=(%.0f, %.0f) 本体=%d）"), MusicStage, Note, ElapsedTime, Loc.X, Feet, P->GetBody());
		++MusicStage;
		MusicStageTime = 0.f;
		StageTries = 0;
		StarsAtStart = StarsGot;
		StagePiece = nullptr;
		P->MoveInput(0.f);
	};
	auto Fix = [&](const FString& What)
	{
		UE_LOG(LogRing02Test, Warning, TEXT("[Ring02] 补救：段 %d %s"), MusicStage, *What);
		Notes.Add(FString::Printf(TEXT("段 %d %s"), MusicStage, *What));
		++Fixes;
	};
	auto TeleportOnto = [&](const AActor* Target, const TCHAR* Why)
	{
		const FBox B = BoxOf(Target);
		const FVector2D Pos(B.GetCenter().X, B.Max.Z + HalfH + 4.0);
		Fix(FString::Printf(TEXT("「%s」%s → 传送到 (%.0f, %.0f)"), *Route[MusicStage].Target, Why, Pos.X, Pos.Y - HalfH));
		MusicStageTime = 0.f;
		if (++StageTries > 2)
		{
			Next(TEXT("跳过"));
			return;
		}
		P->SetActorLocation(Clay2D::To3D(Pos), false, nullptr, ETeleportType::TeleportPhysics);
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity = FVector::ZeroVector;
		P->LeaveWater();
	};
	auto PlacePiece = [&](EClayShape Shape, const FVector2D& Pos, float Angle, bool bStuck) -> AClayPiece*
	{
		if (!P->CanSplit())
		{
			UE_LOG(LogRing02Test, Warning, TEXT("[Ring02] 不能再分裂了，跳过 (%.0f, %.0f)"), Pos.X, Pos.Y);
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
		if (Piece)
		{
			Piece->Init(Shape, Angle, bStuck, false);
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
		if (Move->CurrentFloor.HitResult.GetActor() == Target)
		{
			return true;
		}
		// 站在目标顶上的小物件上（按钮平台上的送圈按钮）也算
		const FBox TB = BoxOf(Target);
		return Loc.X > TB.Min.X && Loc.X < TB.Max.X && Feet > TB.Max.Z - 5.f && Feet - TB.Max.Z < 40.f;
	};
	/** 在水里游向 Goal：往那边走，低于目标时蹬水 */
	auto SwimToward = [&](const FVector2D& Goal)
	{
		P->MoveInput(FMath::Abs(Goal.X - Loc.X) > 12.f ? FMath::Sign(Goal.X - Loc.X) : 0.f);
		if (Loc.Z < Goal.Y - 10.f && Move->Velocity.Z < 40.f)
		{
			P->JumpInput();
		}
	};
	auto PegOf = [this](const AActor* PegOwner) -> const FPegInfo*
	{
		for (const FPegInfo& Peg : Pegs)
		{
			if (Peg.Owner.Get() == PegOwner)
			{
				return &Peg;
			}
		}
		return nullptr;
	};

	if (!Route.IsValidIndex(MusicStage))
	{
		if (MusicStage == Route.Num() && MusicStageTime > 1.f)
		{
			int32 GoalsDone = 0, GoalsTotal = 0;
			GetGoalProgress(GoalsDone, GoalsTotal);
			UE_LOG(LogRing02Test, Display, TEXT("[Ring02] 结果：圆环=%d/%d 奖励=%d/%d 小星星=%d/%d 出口=%d 通关=%d 目标=%d/%d 补救=%d"), RingsDone, RingsTotal, StarsGot, StarsTotal, CoinsGot, CoinsTotal,
				bExitOpen ? 1 : 0, bComplete ? 1 : 0, GoalsDone, GoalsTotal, Fixes);
			for (const FString& N : Notes)
			{
				UE_LOG(LogRing02Test, Display, TEXT("[Ring02]   补救：%s"), *N);
			}
			Shot(TEXT("shot_r2_end.png"));
			++MusicStage;
			MusicStageTime = 0.f;
		}
		else if (MusicStage > Route.Num() && MusicStageTime > 1.f)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}

	const FRStep& S = Route[MusicStage];
	AGreyboxActor* Target = S.Target.IsEmpty() ? nullptr : FindLabeled(S.Target);
	// 水宝宝破了以后就没有了，Pop 不要求找得到
	if (!S.Target.IsEmpty() && !Target && S.Type != ERStep::Pop)
	{
		UE_LOG(LogRing02Test, Error, TEXT("[Ring02] 段 %d 找不到物件「%s」，跳过"), MusicStage, *S.Target);
		Next(TEXT("跳过"));
		return;
	}
	const float Timeout = 24.f;

	switch (S.Type)
	{
	case ERStep::Shot:
		Shot(S.Name);
		Next(*S.Name);
		break;

	case ERStep::Hop:
	case ERStep::Walk:
	{
		if (OnTarget(Target))
		{
			const FBox TB = BoxOf(Target);
			// 站稳到平台中间附近再算完成（移动平台上不追；被水宝宝挡着走不到中间时，站上去 3 秒也算）
			if (Cast<AMovingPlatform>(Target) || FMath::Abs(Loc.X - TB.GetCenter().X) < FMath::Max(TB.GetExtent().X - 45.0, 10.0) || MusicStageTime > 3.f)
			{
				Next(S.Type == ERStep::Hop ? TEXT("跳到了") : TEXT("走到了"));
				break;
			}
			P->MoveInput(FMath::Sign(TB.GetCenter().X - Loc.X));
			break;
		}
		if (MusicStageTime > Timeout || (P->IsInWater() && Feet < T.WaterLineZ))
		{
			TeleportOnto(Target, P->IsInWater() ? TEXT("掉进水里") : TEXT("超时"));
			break;
		}
		const FBox TB = BoxOf(Target);
		const float Dir = TB.GetCenter().X >= Loc.X ? 1.f : -1.f;
		if (!bGround)
		{
			const bool bAbove = Loc.X > TB.Min.X + 30.0 && Loc.X < TB.Max.X - 30.0 && Feet > TB.Max.Z - 5.0;
			P->MoveInput(bAbove ? 0.f : Dir);
			break;
		}
		if (S.Type == ERStep::Walk)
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
		const float Apex = FMath::Square(T.JumpBase + T.JumpPerSplit * P->Splits()) / (2.f * 980.f * T.HeavyGravityScale);
		const bool bMoving = Cast<AMovingPlatform>(Target) || Cast<AMovingPlatform>(Move->CurrentFloor.HitResult.GetActor());
		// 头顶离可玩区顶不远，跳不了太远：等移动平台靠得更近再跳
		const bool bGood = Rise < Apex - 12.f && Gap < (bMoving ? 140.f : 175.f) && Rise > -350.f;
		if (bMoving && !bGood && MusicStageTime < 20.f)
		{
			P->MoveInput(0.f);
			break;
		}
		P->JumpInput();
		P->MoveInput(Dir);
		break;
	}

	case ERStep::Bridge:
	{
		const AActor* A = FindLabeled(TEXT("中间平台"));
		const AActor* B = FindLabeled(TEXT("按钮平台"));
		if (A && B)
		{
			const FBox BA = BoxOf(A), BB = BoxOf(B);
			const FVector2D From(BB.Max.X - 10.0, BB.Max.Z);
			const FVector2D To(BA.Min.X + 10.0, BA.Max.Z);
			const FVector2D D = (To - From).GetSafeNormal();
			const float Angle = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
			const float Thick = GreyArt::ClaySize(EClayShape::Bar).Y;
			const FVector2D Pos = (From + To) * 0.5 + FVector2D(-D.Y, D.X) * (Thick * 0.5 + 1.0);
			UE_LOG(LogRing02Test, Display, TEXT("[Ring02] 长条搭坡：(%.0f, %.0f) → (%.0f, %.0f)，长 %.0f（长条 %.0f），角度 %.1f°"), From.X, From.Y, To.X, To.Y, (To - From).Size(), GreyArt::ClaySize(EClayShape::Bar).X, Angle);
			PlacePiece(EClayShape::Bar, Pos, Angle, true);
		}
		Next(TEXT("放下长条"));
		break;
	}

	case ERStep::Recall:
		UE_LOG(LogRing02Test, Display, TEXT("[Ring02] 回收了 %d 块"), RecallInRange());
		Next(TEXT("回收"));
		break;

	case ERStep::Feed:
	{
		const FPegInfo* Peg = PegOf(Target);
		ARingFeeder* Feeder = nullptr;
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			Feeder = Feeder ? Feeder : Cast<ARingFeeder>(A.Get());
		}
		if (!Peg || !Feeder)
		{
			Next(TEXT("没有珊瑚 / 送圈按钮"));
			break;
		}
		if (Peg->Occupant.IsValid())
		{
			Next(TEXT("套中"));
			break;
		}
		if (MusicStageTime > 45.f)
		{
			// 补救：直接放一个圆环到珊瑚尖上方
			Fix(FString::Printf(TEXT("「%s」45 秒没套中 → 圆环放到尖上方"), *S.Target));
			SpawnRing(FVector2D(Peg->X, Peg->TipZ + 40.0), TEXT("补救的圆环"));
			MusicStageTime = 30.f;
			break;
		}
		// 站到按钮上（按钮在按钮平台上，角色站在中间就压住）
		const float ButtonX = Feeder->GetActorLocation().X;
		if (!Feeder->IsPressed())
		{
			P->MoveInput(bGround && FMath::Abs(Loc.X - ButtonX) > 10.f ? FMath::Sign(ButtonX - Loc.X) : 0.f);
			break;
		}
		P->MoveInput(0.f);
		float RingX = 0.f;
		if (bGround && Feeder->GetHeldRingX(RingX))
		{
			// 圆环往外伸时提前一点（跳起来离开按钮要 1～2 帧）
			const float Lead = 4.f;
			if (FMath::Abs(RingX + Lead - Peg->X) < 5.f)
			{
				UE_LOG(LogRing02Test, Display, TEXT("[Ring02] 圆环到 x=%.0f（珊瑚 %.0f），跳起来松开按钮"), RingX, Peg->X);
				P->JumpInput();
			}
		}
		break;
	}

	case ERStep::Pop:
	{
		AWaterBaby* Baby = Cast<AWaterBaby>(Target);
		if (StarsGot > StarsAtStart)
		{
			Next(TEXT("拿到奖励"));
			break;
		}
		if (MusicStageTime > Timeout + 6.f)
		{
			Fix(FString::Printf(TEXT("「%s」没拿到奖励 → 直接算拿到"), *S.Target));
			OnStarCollected();
			break;
		}
		if (Baby && !Baby->IsPopped())
		{
			if (!StagePiece.IsValid() && MusicStageTime > 0.3f)
			{
				const FVector B = Baby->GetActorLocation();
				StagePiece = PlacePiece(EClayShape::Triangle, FVector2D(B.X, B.Z + Baby->GetRadius() + 70.0), 0.f, false);
				UE_LOG(LogRing02Test, Display, TEXT("[Ring02] 往「%s」头上放一块三角"), *Baby->Label);
			}
			P->MoveInput(0.f);
			break;
		}
		// 破了：走向最近的奖励星星
		const AActor* Star = nullptr;
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			if (const ARewardStar* Rs = Cast<ARewardStar>(A.Get()))
			{
				if (!Star || FVector::Dist(Rs->GetActorLocation(), Loc) < FVector::Dist(Star->GetActorLocation(), Loc))
				{
					Star = Rs;
				}
			}
		}
		if (Star)
		{
			const float Dx = Star->GetActorLocation().X - Loc.X;
			P->MoveInput(FMath::Abs(Dx) > 6.f ? FMath::Sign(Dx) : 0.f);
			if (bGround && Star->GetActorLocation().Z > Loc.Z + HalfH && FMath::Abs(Dx) < 60.f)
			{
				P->JumpInput();
			}
		}
		break;
	}

	case ERStep::WalkOff:
		if (P->IsInWater())
		{
			Next(TEXT("进水"));
			break;
		}
		P->MoveInput(S.Param);
		break;

	case ERStep::DropHere:
	{
		if (!bGround && MusicStageTime < 6.f)
		{
			P->MoveInput(0.f);
			break; // 先沉到水底
		}
		const FVector2D Size = GreyArt::ClaySize(EClayShape::Block);
		PlacePiece(EClayShape::Block, FVector2D(Loc.X - 120.0, T.FloorZ + Size.Y * 0.5 + 1.0), 0.f, true);
		Next(TEXT("水底放一块（分裂 1 块，能游了）"));
		break;
	}

	case ERStep::SwimTo:
	{
		if (FMath::Abs(Loc.X - S.Pos.X) < 30.f && FMath::Abs(Loc.Z - HalfH - S.Pos.Y) < 60.f)
		{
			Next(TEXT("游到了"));
			break;
		}
		if (MusicStageTime > 25.f)
		{
			Fix(FString::Printf(TEXT("游到 (%.0f, %.0f) 超时 → 传送"), S.Pos.X, S.Pos.Y));
			P->SetActorLocation(FVector(S.Pos.X, 0.0, S.Pos.Y + HalfH + 2.0), false, nullptr, ETeleportType::TeleportPhysics);
			Move->Velocity = FVector::ZeroVector;
			break;
		}
		SwimToward(FVector2D(S.Pos.X, S.Pos.Y + HalfH));
		break;
	}

	case ERStep::Smash:
	{
		const ASeesaw* Seesaw = Cast<ASeesaw>(Target);
		const AActor* Coral = FindLabeled(TEXT("珊瑚3"));
		const FPegInfo* Peg = PegOf(Coral);
		if (Peg && Peg->Occupant.IsValid())
		{
			Next(TEXT("跷跷板把圆环弹到了第三根珊瑚上"));
			break;
		}
		if (MusicStageTime > 30.f && Peg)
		{
			Fix(TEXT("跷跷板的圆环没套中 → 圆环放到尖上方"));
			SpawnRing(FVector2D(Peg->X, Peg->TipZ + 40.0), TEXT("补救的圆环"));
			MusicStageTime = 20.f;
			break;
		}
		P->MoveInput(0.f);
		// 每 8 秒砸一次（圆环没套中会回到槽里，再砸）
		if (Seesaw && (!StagePiece.IsValid() || FMath::Fmod(MusicStageTime, 8.f) < DeltaSeconds) && MusicStageTime > 0.5f && StageTries < 3)
		{
			const FVector Pivot = Seesaw->GetActorLocation();
			const float Half = Seesaw->GetHalf();
			if (AClayPiece* Old = StagePiece.Get())
			{
				// 测试：上一块拿走（玩家会回收）
				P->OnPieceReturned(Old);
				UnregisterPiece(Old);
				Old->Destroy();
			}
			StagePiece = PlacePiece(EClayShape::Block, FVector2D(Pivot.X - Half * 0.82f, Pivot.Z + 260.0), 0.f, false);
			++StageTries;
			UE_LOG(LogRing02Test, Display, TEXT("[Ring02] 往跷跷板翘起的左端上方放一块方块（第 %d 次）"), StageTries);
		}
		break;
	}

	case ERStep::Pipe:
	{
		APipe* Pipe = Cast<APipe>(Target);
		if (!P->IsInWater() && Pipe && Pipe->TravelCount > 0)
		{
			Next(TEXT("钻过管道"));
			break;
		}
		if (MusicStageTime > 40.f)
		{
			TeleportOnto(FindLabeled(S.Name), TEXT("没钻过管道"));
			break;
		}
		if (P->Splits() < Pipe->GetMinSplits())
		{
			const FVector2D Size = GreyArt::ClaySize(EClayShape::Block);
			PlacePiece(EClayShape::Block, FVector2D(Loc.X - 110.0, T.FloorZ + Size.Y * 0.5 + 1.0), 0.f, true);
			break;
		}
		// 等管道下面的移动平台走到管口下方附近再上管口（掉下去时正好落在平台上）
		const AMovingPlatform* M = Cast<AMovingPlatform>(FindLabeled(S.Name));
		const APipe* Exit = Cast<APipe>(FindActorById(Pipe->GetTargetId()));
		bool bReady = true;
		if (M && Exit)
		{
			const float Mx = M->GetActorLocation().X;
			const float Ex = Exit->GetActorLocation().X;
			bReady = FMath::Abs(Mx - Ex) < M->GetSize().X * 0.5f - 60.f;
		}
		const FVector2D Mouth(Pipe->GetActorLocation().X, Pipe->GetMouthZ());
		if (!bReady)
		{
			// 在管道左边等着
			SwimToward(FVector2D(Mouth.X - Pipe->GetWidth() - 40.f, Mouth.Y + HalfH + 40.f));
			break;
		}
		SwimToward(FVector2D(Mouth.X, Mouth.Y + HalfH + 10.f));
		break;
	}

	case ERStep::Exit:
	{
		if (bComplete)
		{
			Next(TEXT("通关"));
			break;
		}
		if (MusicStageTime > 30.f)
		{
			Next(TEXT("超时：没进门"));
			break;
		}
		// 出口在水底：先从最后的平台往右走下去（进水），再往门那边走
		const AActor* Exit = ExitGate.Get();
		if (!P->IsInWater())
		{
			P->MoveInput(1.f);
			break;
		}
		P->MoveInput(Exit && FMath::Abs(Exit->GetActorLocation().X - Loc.X) > 8.f ? FMath::Sign(Exit->GetActorLocation().X - Loc.X) : 0.f);
		break;
	}
	}

	if (ElapsedTime > 420.f && MusicStage < Route.Num())
	{
		UE_LOG(LogRing02Test, Error, TEXT("[Ring02] 总超时（段 %d）"), MusicStage);
		MusicStage = Route.Num();
		MusicStageTime = 0.f;
	}
}
