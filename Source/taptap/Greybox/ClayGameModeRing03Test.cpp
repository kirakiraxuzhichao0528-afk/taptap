// 套圈关03（关卡 7）的自动测试。
// -GreyboxLevel=7 -GreyboxShot=1：把角色放到关卡的几处截图（shot_r3_tour_*.png），看布局用；
// 再加 -GreyboxTest：按路线一段一段真的走、跳、挂滑轨、搭长条推圆环、顶按钮、坐浮动平台、钻玻璃管、开水流；
// 做不到（超时）就传送 / 直接补上，日志里写明是哪一段、为什么。粘土的放置不检查分裂范围（测试直接生成）。
// 设计见 Docs/系统设计/2D关卡-套圈关03.md。
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/Level7Actors.h"
#include "Greybox/MusicActors.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "GenericPlatform/GenericPlatformMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogRing03Test, Log, All);

namespace
{
	enum class ER3 : uint8
	{
		Hop,        // 跳到 Target
		Walk,       // 一直走到站在 Target 上
		JumpFor,    // 站在移动平台上，到奖励 Target 下面时跳起来拿
		Grab,       // 从脚下的平台跳去挂滑轨 Target
		Ride,       // 挂在滑轨上滑到头再松手，落到 Target
		Bridge,     // 长条搭桥：Target 的右上角 → Name 的左上角
		Push,       // 往 Param 方向推圆环，直到套中珊瑚 Name
		Bump,       // 站在移动平台 Target 上，到按钮下面时跳起来顶按钮，直到圆环套中珊瑚 Name
		WalkX,      // 走到 x = Param（不管脚下是什么）
		PumpClay,   // 往开关 Target 上放一块方块，站上去被水流吹到顶
		Exit,       // 往出口走，直到通关
		Shot,       // 截图 Name
	};

	struct FR3
	{
		ER3 Type;
		FString Target;
		float Param = 0.f;
		FString Name;
	};

	FR3 S3(ER3 Type, const TCHAR* Target = TEXT(""), float Param = 0.f, const TCHAR* Name = TEXT(""))
	{
		FR3 S{ Type, Target, Param, Name };
		return S;
	}

	TArray<FR3> BuildRoute3()
	{
		using E = ER3;
		return {
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_start.png")),
			S3(E::Hop, TEXT("平台（右边）")),
			S3(E::Hop, TEXT("移动平台（尖刺上面")),
			S3(E::JumpFor, TEXT("奖励1")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_spikes.png")),
			S3(E::Hop, TEXT("台阶1")), S3(E::Hop, TEXT("台阶2")), S3(E::Hop, TEXT("台阶3")),
			S3(E::Grab, TEXT("滑轨")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_rail.png")),
			S3(E::Ride, TEXT("圆环1 的平台")),
			S3(E::Bridge, TEXT("圆环1 的平台"), 0.f, TEXT("推圆环的平台A")),
			S3(E::Bridge, TEXT("推圆环的平台A"), 0.f, TEXT("推圆环的平台B")),
			S3(E::Bridge, TEXT("推圆环的平台B"), 0.f, TEXT("推圆环的平台C")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_bridges.png")),
			S3(E::Push, TEXT(""), 1.f, TEXT("珊瑚1")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_ring1.png")),
			S3(E::Hop, TEXT("小平台")),
			// 轻的身体从小平台跳起来可能直接顶到按钮：珊瑚2 已经套中就不用再上浮动平台
			S3(E::Hop, TEXT("左右浮动的平台（按钮下面"), 0.f, TEXT("珊瑚2")),
			S3(E::Bump, TEXT("左右浮动的平台（按钮下面"), 0.f, TEXT("珊瑚2")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_ring2.png")),
			// 圆环3：下到地面，坐上下浮动的平台上去，从右边往左推
			S3(E::WalkX, TEXT(""), 5200.f),
			S3(E::Hop, TEXT("上下浮动的平台1")),
			S3(E::Hop, TEXT("圆环3 的平台")),
			S3(E::Push, TEXT(""), -1.f, TEXT("珊瑚3")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_ring3.png")),
			S3(E::Hop, TEXT("上下浮动的平台1")),
			S3(E::Hop, TEXT("平台a")), S3(E::Hop, TEXT("平台b")), S3(E::Hop, TEXT("平台c")), S3(E::Hop, TEXT("平台d")), S3(E::Hop, TEXT("平台e")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_reward2.png")),
			S3(E::WalkX, TEXT(""), 10800.f),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_floor.png")),
			S3(E::Hop, TEXT("上下浮动的平台2")),
			S3(E::Hop, TEXT("平台f")),
			S3(E::Hop, TEXT("玻璃管口的平台")),
			S3(E::WalkX, TEXT(""), 14674.f),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_tube.png")),
			S3(E::PumpClay, TEXT("开关")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_flow.png")),
			S3(E::Walk, TEXT("玻璃管出口的平台")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_reward3.png")),
			S3(E::Hop, TEXT("平台g")), S3(E::Hop, TEXT("平台h")),
			S3(E::Hop, TEXT("左右浮动的平台（出口前")),
			S3(E::Hop, TEXT("上下浮动的平台3")),
			S3(E::Hop, TEXT("平台i")),
			S3(E::Shot, TEXT(""), 0.f, TEXT("shot_r3_exit.png")),
			S3(E::Exit),
		};
	}
}

void AClayGameMode::TickAutoTestRing03(float DeltaSeconds, float Prev)
{
	auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
	const FString ShotDir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");
	auto Shot = [&](const FString& Name) { FScreenshotRequest::RequestScreenshot(ShotDir / Name, true, false); };
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AClayPlayer* P = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr);
	if (!P)
	{
		return;
	}
	UCharacterMovementComponent* Move = P->GetCharacterMovement();
	const FClayTuning& T = FClayTuning::Get();

	if (!FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest")))
	{
		// 看布局：把角色放到关卡的几处，每处截一张
		static const float Spots[] = { 700.f, 2300.f, 3900.f, 5000.f, 6600.f, 8600.f, 10800.f, 12600.f, 14400.f, 16200.f, 17800.f };
		constexpr int32 N = UE_ARRAY_COUNT(Spots);
		for (int32 i = 0; i < N; ++i)
		{
			if (Crossed(AutoShotTime + i * 0.8f))
			{
				P->SetActorLocation(FVector(Spots[i], 0.0, T.LevelHeight - 120.f), false, nullptr, ETeleportType::TeleportPhysics);
				Move->Velocity = FVector::ZeroVector;
				Move->GravityScale = 0.f;
				UpdateCamera(0.f, true);
			}
			if (Crossed(AutoShotTime + i * 0.8f + 0.5f))
			{
				Shot(FString::Printf(TEXT("shot_r3_tour_%02d.png"), i));
			}
		}
		if (Crossed(AutoShotTime + N * 0.8f + 0.5f))
		{
			FinishAutoTest();
		}
		return;
	}
	if (ElapsedTime < AutoShotTime)
	{
		return;
	}

	static TArray<FR3> Route;
	static bool bRouteBuilt = false;
	static int32 Fixes = 0;
	static TArray<FString> Notes;
	static int32 StageTries = 0;
	static int32 StarsAtStart = 0;
	static TWeakObjectPtr<AClayPiece> StagePiece;
	if (!bRouteBuilt)
	{
		bRouteBuilt = true;
		Route = BuildRoute3();
		MusicStage = 0;
		MusicStageTime = 0.f;
	}
	const FVector Loc = P->GetActorLocation();
	const float HalfH = P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Feet = Loc.Z - HalfH;
	const bool bGround = Move->IsMovingOnGround();
	MusicStageTime += DeltaSeconds;

	if (FMath::FloorToInt(Prev * 4.f) != FMath::FloorToInt(ElapsedTime * 4.f))
	{
		UE_LOG(LogRing03Test, Display, TEXT("[Ring03] t=%.2f 段 %d 角色=(%.0f, %.0f) v=(%.0f, %.0f) 地面=%d 挂着=%d 本体=%d 圆环=%d/%d 奖励=%d/%d 星星=%d/%d"), ElapsedTime, MusicStage, Loc.X, Feet,
			Move->Velocity.X, Move->Velocity.Z, bGround ? 1 : 0, P->IsHanging() ? 1 : 0, P->GetBody(), RingsDone, RingsTotal, StarsGot, StarsTotal, CoinsGot, CoinsTotal);
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			if (const ARing* R = Cast<ARing>(A.Get()); R && R->IsFree() && !R->IsHeld() && FVector::Dist(R->GetActorLocation(), Loc) < 800.f)
			{
				UE_LOG(LogRing03Test, Display, TEXT("[Ring03]   %s 在 (%.0f, %.0f) v=(%.0f, %.0f)"), *R->Label, R->GetActorLocation().X, R->GetActorLocation().Z, R->GetVelocity2D().X, R->GetVelocity2D().Y);
			}
		}
	}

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
		UE_LOG(LogRing03Test, Display, TEXT("[Ring03] 段 %d 完成：%s（t=%.2f 角色=(%.0f, %.0f) 本体=%d）"), MusicStage, Note, ElapsedTime, Loc.X, Feet, P->GetBody());
		++MusicStage;
		MusicStageTime = 0.f;
		StageTries = 0;
		StarsAtStart = StarsGot;
		StagePiece = nullptr;
		P->MoveInput(0.f);
	};
	auto Fix = [&](const FString& What)
	{
		UE_LOG(LogRing03Test, Warning, TEXT("[Ring03] 补救：段 %d %s"), MusicStage, *What);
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
		if (AStaffRail* Rail = Cast<AStaffRail>(P->GetHangingOn()))
		{
			Rail->Release();
		}
		P->SetActorLocation(Clay2D::To3D(Pos), false, nullptr, ETeleportType::TeleportPhysics);
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity = FVector::ZeroVector;
	};
	auto PlacePiece = [&](EClayShape Shape, const FVector2D& Pos, float Angle, bool bStuck) -> AClayPiece*
	{
		if (!P->CanSplit())
		{
			UE_LOG(LogRing03Test, Warning, TEXT("[Ring03] 不能再分裂了，跳过 (%.0f, %.0f)"), Pos.X, Pos.Y);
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
		const FBox TB = BoxOf(Target);
		return Loc.X > TB.Min.X && Loc.X < TB.Max.X && Feet > TB.Max.Z - 5.f && Feet - TB.Max.Z < 40.f;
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
	auto NearestFreeRing = [&]() -> ARing*
	{
		ARing* Best = nullptr;
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			ARing* R = Cast<ARing>(A.Get());
			if (R && R->IsFree() && !R->IsHeld() && (!Best || FVector::Dist(R->GetActorLocation(), Loc) < FVector::Dist(Best->GetActorLocation(), Loc)))
			{
				Best = R;
			}
		}
		return Best;
	};

	if (!Route.IsValidIndex(MusicStage))
	{
		if (MusicStage == Route.Num() && MusicStageTime > 1.f)
		{
			int32 GoalsDone = 0, GoalsTotal = 0;
			GetGoalProgress(GoalsDone, GoalsTotal);
			int32 SpikeHits = 0;
			for (const TWeakObjectPtr<AActor>& A : LevelActors)
			{
				if (const ASpikes* Sp = Cast<ASpikes>(A.Get()))
				{
					SpikeHits += Sp->HitCount;
				}
			}
			UE_LOG(LogRing03Test, Display, TEXT("[Ring03] 结果：圆环=%d/%d 奖励=%d/%d 小星星=%d/%d 出口=%d 通关=%d 目标=%d/%d 碰尖刺=%d 补救=%d"), RingsDone, RingsTotal, StarsGot, StarsTotal, CoinsGot, CoinsTotal,
				bExitOpen ? 1 : 0, bComplete ? 1 : 0, GoalsDone, GoalsTotal, SpikeHits, Fixes);
			for (const FString& N : Notes)
			{
				UE_LOG(LogRing03Test, Display, TEXT("[Ring03]   补救：%s"), *N);
			}
			Shot(TEXT("shot_r3_end.png"));
			++MusicStage;
			MusicStageTime = 0.f;
		}
		else if (MusicStage > Route.Num() && MusicStageTime > 1.f)
		{
			FinishAutoTest();
		}
		return;
	}

	const FR3& S = Route[MusicStage];
	AGreyboxActor* Target = S.Target.IsEmpty() ? nullptr : FindLabeled(S.Target);
	// 奖励拿到以后就没有了，JumpFor 不要求找得到
	if (!S.Target.IsEmpty() && !Target && S.Type != ER3::JumpFor)
	{
		UE_LOG(LogRing03Test, Error, TEXT("[Ring03] 段 %d 找不到物件「%s」，跳过"), MusicStage, *S.Target);
		Next(TEXT("跳过"));
		return;
	}
	const float Timeout = 24.f;

	switch (S.Type)
	{
	case ER3::Shot:
		Shot(S.Name);
		Next(*S.Name);
		break;

	case ER3::Hop:
	case ER3::Walk:
	{
		if (!S.Name.IsEmpty())
		{
			const FPegInfo* Skip = PegOf(FindLabeled(S.Name));
			if (Skip && Skip->Occupant.IsValid())
			{
				Next(TEXT("这一步要套的圆环已经套中，跳过"));
				break;
			}
		}
		if (OnTarget(Target))
		{
			const FBox TB = BoxOf(Target);
			if (Cast<AMovingPlatform>(Target) || FMath::Abs(Loc.X - TB.GetCenter().X) < FMath::Max(TB.GetExtent().X - 45.0, 10.0) || MusicStageTime > 3.f)
			{
				Next(S.Type == ER3::Hop ? TEXT("跳到了") : TEXT("走到了"));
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
			const bool bAbove = Loc.X > TB.Min.X + 30.0 && Loc.X < TB.Max.X - 30.0 && Feet > TB.Max.Z - 5.0;
			P->MoveInput(bAbove ? 0.f : Dir);
			break;
		}
		if (S.Type == ER3::Walk)
		{
			P->MoveInput(Dir);
			break;
		}
		const UPrimitiveComponent* FloorComp = Move->CurrentFloor.HitResult.GetComponent();
		const FBox FB = FloorComp ? FloorComp->Bounds.GetBox() : FBox(Loc, Loc);
		const bool bAtEdge = Dir > 0.f ? Loc.X > FB.Max.X - 16.0 : Loc.X < FB.Min.X + 16.0;
		const float Gap = Dir > 0.f ? TB.Min.X - Loc.X : Loc.X - TB.Max.X;
		const float Rise = TB.Max.Z - Feet;
		const bool bMoving = Cast<AMovingPlatform>(Target) || Cast<AMovingPlatform>(Move->CurrentFloor.HitResult.GetActor());
		// 目标比脚下高很多（上下浮动的平台在上面）、在地上：等它降下来
		if (!bAtEdge && Gap > 0.f && !(bMoving && Gap < 140.f))
		{
			P->MoveInput(Dir);
			break;
		}
		const float Apex = FMath::Square(T.JumpBase + T.JumpPerSplit * P->Splits()) / (2.f * 980.f * T.HeavyGravityScale);
		// 上下浮动的平台：等它的顶面到差不多和脚一样高再跳；人在它正下方时先走出来
		const AMovingPlatform* TM = Cast<AMovingPlatform>(Target);
		const bool bVertical = TM && FMath::Abs(TM->GetFrom().X - TM->GetTo().X) < 1.0;
		if (bVertical && Gap < 0.f && TB.Min.Z > Loc.Z)
		{
			P->MoveInput(Loc.X < TB.GetCenter().X ? -1.f : 1.f);
			break;
		}
		const bool bGood = bVertical ? (Rise > -80.f && Rise < FMath::Min(Apex - 30.f, 110.f) && Gap < 140.f) : (Rise < Apex - 12.f && Gap < (bMoving ? 140.f : 175.f) && Rise > -350.f);
		if (bMoving && !bGood && MusicStageTime < 20.f)
		{
			P->MoveInput(0.f);
			break;
		}
		P->JumpInput();
		P->MoveInput(Dir);
		break;
	}

	case ER3::JumpFor:
	{
		if (StarsGot > StarsAtStart)
		{
			Next(TEXT("拿到奖励"));
			break;
		}
		if (MusicStageTime > Timeout + 10.f)
		{
			Fix(FString::Printf(TEXT("「%s」没拿到 → 直接算拿到"), *S.Target));
			OnStarCollected();
			break;
		}
		P->MoveInput(0.f);
		if (Target && bGround && FMath::Abs(Target->GetActorLocation().X - Loc.X) < 25.f)
		{
			P->JumpInput();
		}
		break;
	}

	case ER3::Grab:
	{
		AStaffRail* Rail = Cast<AStaffRail>(Target);
		if (P->IsHanging())
		{
			Next(TEXT("挂上滑轨"));
			break;
		}
		if (MusicStageTime > Timeout + 8.f)
		{
			const FVector2D Bob = Rail->GetBobPos();
			Fix(TEXT("没挂上滑轨 → 传送到把手旁"));
			P->SetActorLocation(Clay2D::To3D(Bob + FVector2D(0.0, -HalfH - 10.0)), false, nullptr, ETeleportType::TeleportPhysics);
			MusicStageTime = 0.f;
			break;
		}
		const FVector2D Bob = Rail->GetBobPos();
		const float Dir = Bob.X >= Loc.X ? 1.f : -1.f;
		if (!bGround)
		{
			P->MoveInput(Dir);
			break;
		}
		// 走到脚下平台朝把手那头的边上，把手摆过来时起跳
		const UPrimitiveComponent* FloorComp = Move->CurrentFloor.HitResult.GetComponent();
		const FBox FB = FloorComp ? FloorComp->Bounds.GetBox() : FBox(Loc, Loc);
		const bool bAtEdge = Dir > 0.f ? Loc.X > FB.Max.X - 20.0 : Loc.X < FB.Min.X + 20.0;
		if (!bAtEdge)
		{
			P->MoveInput(Dir);
			break;
		}
		P->MoveInput(0.f);
		const bool bComing = Rail->GetBobVelocity().X * Dir < 0.f;
		if (FMath::Abs(Bob.X - Loc.X) < 170.f && bComing)
		{
			P->JumpInput();
			P->MoveInput(Dir);
		}
		break;
	}

	case ER3::Ride:
	{
		if (AStaffRail* Rail = Cast<AStaffRail>(P->GetHangingOn()))
		{
			// 到头后摆到最右边（几乎不动）时松手，直着落下
			const FVector2D Bob = Rail->GetBobPos();
			if (Rail->IsAtEnd() && FMath::Abs(Rail->GetBobVelocity().X) < 40.f && Bob.X > Rail->GetEnd().X + 10.0)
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

	case ER3::Bridge:
	{
		const AActor* A = Target;
		const AActor* B = FindLabeled(S.Name);
		if (A && B)
		{
			const FBox BA = BoxOf(A), BB = BoxOf(B);
			const FVector2D From(BA.Max.X - 4.0, BA.Max.Z);
			const FVector2D To(BB.Min.X + 4.0, BB.Max.Z);
			const FVector2D D = (To - From).GetSafeNormal();
			const float Angle = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
			const float Thick = GreyArt::ClaySize(EClayShape::Bar).Y;
			const float Len = GreyArt::ClaySize(EClayShape::Bar).X;
			// 长条比缺口长：上表面的一头正好接在 A 的右上角（圆环滚得过去，没有台阶），另一头埋进 B 里
			const FVector2D Mid = From + D * (Len * 0.5f) - FVector2D(-D.Y, D.X) * (Thick * 0.5 - 1.0);
			UE_LOG(LogRing03Test, Display, TEXT("[Ring03] 长条搭桥：(%.0f, %.0f) → (%.0f, %.0f)，缺口 %.0f（长条 %.0f），角度 %.1f°"), From.X, From.Y, To.X, To.Y, (To - From).Size(), Len, Angle);
			PlacePiece(EClayShape::Bar, Mid, Angle, true);
		}
		Next(TEXT("放下长条"));
		break;
	}

	case ER3::Push:
	{
		const AActor* Coral = FindLabeled(S.Name);
		const FPegInfo* Peg = PegOf(Coral);
		if (Peg && Peg->Occupant.IsValid())
		{
			Next(TEXT("圆环套中"));
			break;
		}
		ARing* Ring = NearestFreeRing();
		if (!Ring || MusicStageTime > 40.f)
		{
			Fix(FString::Printf(TEXT("圆环没推进「%s」 → 圆环放到尖上方"), *S.Name));
			if (Peg)
			{
				SpawnRing(FVector2D(Peg->X, Peg->TipZ + 60.0), TEXT("补救的圆环"));
			}
			MusicStageTime = 30.f;
			break;
		}
		// 站在圆环后面往前推（圆环掉到地上会回原位，人就回去接着推）
		const float Dir = S.Param;
		const float Rx = Ring->GetActorLocation().X;
		const bool bBehind = Dir > 0.f ? Loc.X < Rx : Loc.X > Rx;
		if (!bBehind)
		{
			// 跑到圆环前面了：圆环还在滚就等它滚过去；停住了才绕回后面（跳过去）
			if (FMath::Abs(Ring->GetVelocity2D().X) > 30.f || !bGround)
			{
				P->MoveInput(0.f);
				break;
			}
			P->MoveInput(-Dir);
			if (FMath::Abs(Rx - Loc.X) < 60.f)
			{
				P->JumpInput();
			}
			break;
		}
		// 推到脚下平台的边上就停（圆环自己掉下去），人不跟着掉下去
		const UPrimitiveComponent* FloorComp = Move->CurrentFloor.HitResult.GetComponent();
		const FBox FB = FloorComp ? FloorComp->Bounds.GetBox() : FBox(Loc, Loc);
		const bool bAtEdge = bGround && (Dir > 0.f ? Loc.X > FB.Max.X - 30.0 : Loc.X < FB.Min.X + 30.0) && !Cast<AClayPiece>(Move->CurrentFloor.HitResult.GetActor());
		const bool bRingPast = Dir > 0.f ? Rx > FB.Max.X : Rx < FB.Min.X;
		P->MoveInput(bAtEdge && (bRingPast || FMath::Abs(Rx - Loc.X) > 60.f) ? 0.f : Dir);
		break;
	}

	case ER3::Bump:
	{
		const AActor* Coral = FindLabeled(S.Name);
		const FPegInfo* Peg = PegOf(Coral);
		if (Peg && Peg->Occupant.IsValid())
		{
			Next(TEXT("圆环2 套中"));
			break;
		}
		ACeilingButton* Button = nullptr;
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			Button = Button ? Button : Cast<ACeilingButton>(A.Get());
		}
		if (!Button || MusicStageTime > 50.f)
		{
			Fix(TEXT("没顶到按钮 / 圆环2 没套中 → 圆环放到尖上方"));
			if (Peg)
			{
				SpawnRing(FVector2D(Peg->X, Peg->TipZ + 60.0), TEXT("补救的圆环"));
			}
			MusicStageTime = 40.f;
			break;
		}
		if (!OnTarget(Target) && bGround)
		{
			// 跳起来以后平台走了、没落回去：回到上一段重新跳上浮动平台
			UE_LOG(LogRing03Test, Display, TEXT("[Ring03] 没落回浮动平台，重新跳上去"));
			--MusicStage;
			MusicStageTime = 0.f;
			break;
		}
		P->MoveInput(0.f);
		if (bGround && Button->IsRingHanging() && FMath::Abs(Button->GetActorLocation().X - Loc.X) < 45.f)
		{
			P->JumpInput();
		}
		break;
	}

	case ER3::WalkX:
	{
		if (FMath::Abs(Loc.X - S.Param) < 20.f)
		{
			Next(TEXT("走到了"));
			break;
		}
		if (MusicStageTime > Timeout + 20.f)
		{
			Fix(FString::Printf(TEXT("走到 x=%.0f 超时 → 传送"), S.Param));
			P->SetActorLocation(FVector(S.Param, 0.0, Loc.Z + 10.0), false, nullptr, ETeleportType::TeleportPhysics);
			break;
		}
		P->MoveInput(FMath::Sign(S.Param - Loc.X));
		// 被矮台阶挡住时跳一下
		if (bGround && Move->Velocity.Size2D() < 5.f && MusicStageTime > 0.5f)
		{
			P->JumpInput();
		}
		break;
	}

	case ER3::PumpClay:
	{
		// 走进竖管底（喷水口上），往旁边的开关上放一块方块，被水流吹到顶上那段管子
		AGreyboxActor* Nozzle = FindLabeled(TEXT("竖管底的喷水口"));
		const float PumpX = Nozzle ? Nozzle->GetActorLocation().X : Target->GetActorLocation().X;
		if (Feet > 600.f)
		{
			Next(TEXT("被水流吹上去了"));
			break;
		}
		if (MusicStageTime > Timeout + 10.f)
		{
			Fix(TEXT("没被水流吹上去 → 传送到顶上那段管子"));
			P->SetActorLocation(FVector(PumpX + 60.0, 0.0, 620.0 + HalfH), false, nullptr, ETeleportType::TeleportPhysics);
			break;
		}
		P->MoveInput(FMath::Abs(Loc.X - PumpX) > 6.f ? FMath::Sign(PumpX - Loc.X) : 0.f);
		if (!StagePiece.IsValid() && FMath::Abs(Loc.X - PumpX) < 12.f && bGround)
		{
			const FVector2D Size = GreyArt::ClaySize(EClayShape::Block);
			const FBox SB = BoxOf(Target);
			StagePiece = PlacePiece(EClayShape::Block, FVector2D(SB.GetCenter().X, SB.Max.Z + Size.Y * 0.5 + 1.0), 0.f, true);
			UE_LOG(LogRing03Test, Display, TEXT("[Ring03] 站在喷水口上，往旁边的开关上放一块方块"));
		}
		break;
	}

	case ER3::Exit:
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
		const AActor* Exit = ExitGate.Get();
		if (!Exit)
		{
			Next(TEXT("没有出口"));
			break;
		}
		const float Dx = Exit->GetActorLocation().X - Loc.X;
		P->MoveInput(FMath::Abs(Dx) > 8.f ? FMath::Sign(Dx) : 0.f);
		if (bGround && FMath::Abs(Dx) > 100.f && MusicStageTime > 0.5f && Move->Velocity.Size2D() < 5.f)
		{
			P->JumpInput();
		}
		const UPrimitiveComponent* FloorComp = Move->CurrentFloor.HitResult.GetComponent();
		if (bGround && FloorComp && (Dx > 0.f ? Loc.X > FloorComp->Bounds.GetBox().Max.X - 16.0 : Loc.X < FloorComp->Bounds.GetBox().Min.X + 16.0))
		{
			P->JumpInput();
		}
		break;
	}
	}

	if (ElapsedTime > 600.f && MusicStage < Route.Num())
	{
		UE_LOG(LogRing03Test, Error, TEXT("[Ring03] 总超时（段 %d）"), MusicStage);
		MusicStage = Route.Num();
		MusicStageTime = 0.f;
	}
}
