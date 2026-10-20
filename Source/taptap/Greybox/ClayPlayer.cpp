#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayAnim.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/Level0Actors.h"
#include "Greybox/MusicActors.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Greybox/ClayAudio.h"
#include "Greybox/ClayVfx.h"
#include "NiagaraComponent.h"

AClayPlayer::AClayPlayer(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCapsuleComponent* Capsule = GetCapsuleComponent();
	Capsule->InitCapsuleSize(40.f, 65.f);
	Capsule->ComponentTags.Add(ClayTags::Solid);
	Capsule->ComponentTags.Add(ClayTags::Player);
	Capsule->SetGenerateOverlapEvents(true);
	Capsule->SetCollisionResponseToChannel(ClayCollision::RingChannel, ECR_Overlap);

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bConstrainToPlane = true;
	Move->SetPlaneConstraintNormal(FVector(0.f, 1.f, 0.f));
	Move->bSnapToPlaneAtStart = true;
	Move->bOrientRotationToMovement = false;
	Move->AirControl = 1.f;
	Move->AirControlBoostMultiplier = 1.f;
	Move->MaxAcceleration = 2400.f;
	Move->BrakingDecelerationWalking = 2400.f;
	Move->BrakingDecelerationFalling = 1400.f;
	Move->GroundFriction = 8.f;
	Move->MaxStepHeight = 20.f;
	Move->SetWalkableFloorAngle(50.f);
	Move->bEnablePhysicsInteraction = true;
	// 圆环和角色之间只重叠不碰撞，推动由 PushRings 控制。引擎在「开始重叠」时会给物理物体一个
	// 约等于「角色速度 × 物体质量」的冲量（CapsuleTouched），重叠期间还有排斥力，两者都会把圆环弹飞，这里关掉
	Move->TouchForceFactor = 0.f;
	Move->MinTouchForce = 0.f;
	Move->RepulsionForce = 0.f;
	Move->bPushForceScaledToMass = false;
	Move->bScalePushForceToVelocity = true;
	Move->bApplyGravityWhileJumping = true;
	Move->JumpZVelocity = 520.f;

	if (GetMesh())
	{
		GetMesh()->SetVisibility(false);
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	Sprite = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Sprite"));
	Sprite->SetupAttachment(Capsule);
	RangeSprite = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Range"));
	RangeSprite->SetupAttachment(Capsule);
	RangeSprite->SetUsingAbsoluteRotation(true);
}

void AClayPlayer::BeginPlay()
{
	Super::BeginPlay();
	const FClayTuning& T = FClayTuning::Get();
	BodyMax = T.BodyMax;

	const FClayAnimSet& Anim = FClayAnimSet::Get();
	const FClayAnimClip* Idle5 = Anim.Find(5, TEXT("Idle"));
	bAnimArt = Anim.bValid && Idle5 && GreyArt::HasManifestArt(this, Idle5->Key);
	if (!bAnimArt)
	{
		Sprite->SetArt(GreyArt::Player(this));
	}
	Sprite->SetLayer(ClayLayer::Player);
	RangeSprite->SetArt(GreyArt::RangeRing(this, T.PlaceRange));
	RangeSprite->SetLayer(ClayLayer::Preview - 1);
	RangeSprite->SetRelativeLocation(FVector(0.0, -40.0, 0.0));
	SetRangeVisible(false);

	GetCharacterMovement()->PushForceFactor = T.PushForce;
	GetCharacterMovement()->InitialPushForceFactor = T.PushForce * 0.5f;
	ApplyBodySize(true);
}

bool AClayPlayer::OwnsPiece(const AClayPiece* Piece) const
{
	for (const TWeakObjectPtr<AClayPiece>& P : Pieces)
	{
		if (P.Get() == Piece)
		{
			return true;
		}
	}
	return false;
}

void AClayPlayer::OnPiecePlaced(AClayPiece* Piece)
{
	Pieces.Add(Piece);
	if (TempLeft > 0)
	{
		// 先消耗临时粘土：主角的状态、体型、浮力都不变
		--TempLeft;
		TransformTimer = FClayTuning::Get().SplitLockTime;
		return;
	}
	++CoreSplits;
	SquashTime = 0.25f;
	const float Duration = StartTransition(GetBody(), false);
	TransformTimer = Duration > 0.f ? Duration : FClayTuning::Get().SplitLockTime;
	ApplyBodySize(false);
}

void AClayPlayer::OnPieceReturned(AClayPiece* Piece)
{
	// 粘土飞回身上（决策 A3）；本体收满 5 块时换成「身体恢复完整」
	ClayAudio::Play(this, CoreSplits == 1 && !(Piece && Piece->IsBonus()) ? TEXT("Clay.BodyWhole") : TEXT("Clay.Recall"));
	if (Piece && Piece->IsBonus())
	{
		// 额外粘土 = 一块临时粘土：除了可分裂的数量，不影响主角的任何属性
		bHasTemp = true;
		TempLeft = 1;
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->ShowMessage(TEXT("吸收了临时粘土！分裂时会先用掉它"), 2.f);
		}
		return;
	}
	Pieces.RemoveAll([Piece](const TWeakObjectPtr<AClayPiece>& P) { return !P.IsValid() || P.Get() == Piece; });
	if (CoreSplits <= 0)
	{
		// 本体是满的：这块补回临时粘土
		TempLeft = FMath::Min(TempLeft + 1, GetTempMax());
		TransformTimer = FClayTuning::Get().SplitLockTime;
		return;
	}
	--CoreSplits;
	SquashTime = 0.25f;
	// 回收到状态 N：倒放 N-to-(N-1)，也就是 S<N-1>.Split
	const float Duration = StartTransition(GetBody() - 1, true);
	TransformTimer = Duration > 0.f ? Duration : FClayTuning::Get().SplitLockTime;
	ApplyBodySize(false);
}

FVector2D AClayPlayer::GetCenter2D() const
{
	return Clay2D::To2D(GetActorLocation());
}

bool AClayPlayer::InRange(const FVector2D& Point) const
{
	return FVector2D::Distance(Point, GetCenter2D()) <= FClayTuning::Get().PlaceRange;
}

void AClayPlayer::SetRangeVisible(bool bVisible, float Opacity)
{
	RangeSprite->SetOpacity(bVisible ? Opacity : 0.f);
}

void AClayPlayer::ApplyBodySize(bool bInitial)
{
	const int32 Body = GetBody();
	if (Body == AppliedBody)
	{
		return;
	}
	const FClayTuning& T = FClayTuning::Get();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float OldHalf = Capsule->GetScaledCapsuleHalfHeight();
	const float NewHalf = T.BodyHeight(Body) * 0.5f;
	const float NewRadius = T.BodyRadius(Body);
	Capsule->SetCapsuleSize(NewRadius, NewHalf, true);
	if (!bInitial && GetCharacterMovement()->IsMovingOnGround())
	{
		// 保持脚底贴地
		AddActorWorldOffset(FVector(0.0, 0.0, NewHalf - OldHalf));
	}
	Sprite->SetSize(FVector2D(NewRadius * 2.f / 0.80f, T.BodyHeight(Body)));
	GetCharacterMovement()->MaxWalkSpeed = T.WalkSpeedBase - T.WalkSpeedPerBody * Body;
	AppliedBody = Body;
}

void AClayPlayer::LaunchByProp(const FVector2D& Velocity)
{
	LaunchCharacter(Clay2D::To3D(Velocity), true, true);
	PropLaunchSpeed = FMath::Abs((float)Velocity.X);
	GetCharacterMovement()->MaxWalkSpeed = FMath::Max(GetCharacterMovement()->MaxWalkSpeed, PropLaunchSpeed);
	GetCharacterMovement()->BrakingDecelerationFalling = 0.f;
}

bool AClayPlayer::IsStuckOnQuilt() const
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move->IsMovingOnGround())
	{
		return false;
	}
	const AFurniture* F = Cast<AFurniture>(Move->CurrentFloor.HitResult.GetActor());
	return F && F->GetStickyBody() > 0 && GetBody() >= F->GetStickyBody();
}

void AClayPlayer::MoveInput(float Axis)
{
	if (IsHanging())
	{
		return;
	}
	if (IsStuckOnQuilt())
	{
		if (!FMath::IsNearlyZero(Axis))
		{
			StuckTryTime = GetWorld()->GetTimeSeconds();
		}
		return;
	}
	// 很滑的斜面上走不上去：往上坡方向的输入不算（决策 R5）
	if (SlideDownhillX != 0.f && Axis * SlideDownhillX < 0.f)
	{
		Axis = 0.f;
	}
	if (!FMath::IsNearlyZero(Axis))
	{
		AddMovementInput(FVector(1.f, 0.f, 0.f), Axis);
		bFacingLeft = Axis < 0.f;
	}
}

bool AClayPlayer::IsInWater() const
{
	const FClayTuning& T = FClayTuning::Get();
	return T.bUnderwater || (T.HasWaterLine() && bInWater);
}

bool AClayPlayer::IsSwimming() const
{
	const FClayTuning& T = FClayTuning::Get();
	if (T.bUnderwater)
	{
		return Splits() >= 2;
	}
	return T.HasWaterLine() && bInWater && Splits() >= T.SwimMinSplits;
}

void AClayPlayer::JumpInput()
{
	if (Cast<AStaffRail>(HangingOn.Get()))
	{
		return; // 挂着时空格是「抓住」：松开空格才放手（决策 T38）
	}
	if (IsStuckOnQuilt())
	{
		StuckTryTime = GetWorld()->GetTimeSeconds();
		return;
	}
	const FClayTuning& T = FClayTuning::Get();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const int32 S = Splits();
	if (!IsSwimming())
	{
		// 在地面起跳；分裂越多越轻、跳得越高。不在水里时所有状态都这样跳（决策 R3）
		if (Move->IsMovingOnGround())
		{
			LaunchCharacter(FVector(0.f, 0.f, T.JumpBase + T.JumpPerSplit * S), false, true);
			SquashTime = 0.2f;
			SetAnimMode(EAnimMode::JumpTakeoff);
			ClayAudio::Play(this, TEXT("Player.Jump"));
			// 跳起来时的软泥拖尾（决策 V4）：落地时在 TickSfx 里停
			if (!JumpTail.IsValid())
			{
				JumpTail = ClayVfx::SpawnAttached(ClayVfx::EEffect::ClayTail, GetRootComponent());
			}
			else
			{
				JumpTail->Activate(true);
			}
		}
		return;
	}
	if (KickCooldown > 0.f)
	{
		return;
	}
	// 漂浮状态：水中蹬水
	KickCooldown = T.KickCooldown;
	LaunchCharacter(FVector(0.f, 0.f, (S == 2 || !T.bUnderwater) ? T.SwimKick : T.FloatKick), false, true);
	SquashTime = 0.2f;
	SetAnimMode(EAnimMode::JumpTakeoff);
}

void AClayPlayer::UpdateVertical(float DeltaSeconds)
{
	const FClayTuning& T = FClayTuning::Get();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Loc = GetActorLocation();
	const float HalfH = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Head = Loc.Z + HalfH;
	const float Feet = Loc.Z - HalfH;
	const int32 S = Splits();
	FVector& V = Move->Velocity;

	const AClayGameMode* GM = AClayGameMode::Get(this);
	const FFlowSample Flow = GM ? GM->SampleFlow(Loc, this) : FFlowSample();
	bInFlow = Flow.bActive;

	if (Flow.bActive)
	{
		// 水流托着角色往上走，最多到分界线
		Move->GravityScale = 0.f;
		V.Z = FMath::FInterpTo(V.Z, Flow.TargetVz, DeltaSeconds, T.FlowGain);
		if (Move->IsMovingOnGround() && Flow.TargetVz > 20.f)
		{
			Move->SetMovementMode(MOVE_Falling);
		}
		return;
	}

	if (T.HasWaterLine() && !T.bUnderwater)
	{
		// 有水位线的关卡（决策 K2）：中心掉到水位线以下就算进水；出水只能走管道（LeaveWater）
		if (!bInWater && Loc.Z < T.WaterLineZ)
		{
			bInWater = true;
			ClayAudio::Play(this, TEXT("Player.Splash"));
			UE_LOG(LogTemp, Display, TEXT("[Water] 进水（x=%.0f，分裂 %d 块）"), Loc.X, S);
		}
		else if (bInWater && Feet > T.WaterLineZ + 4.f)
		{
			bInWater = false; // 被传送到了水面以上
		}
		if (!bInWater)
		{
			Move->GravityScale = T.HeavyGravityScale;
			return;
		}
		if (S >= T.SwimMinSplits)
		{
			// 分裂够了：缓慢下沉，可连续蹬水
			Move->GravityScale = T.SwimGravity / 980.f;
			if (!Move->IsMovingOnGround())
			{
				V.Z = FMath::Max(V.Z, -T.SwimMaxFall);
			}
		}
		else
		{
			// 完整形态：沉底，只能在底部走、跳
			Move->GravityScale = T.HeavyGravityScale;
		}
		// 水面挡住头顶，出不了水
		if (Head > T.WaterLineZ)
		{
			V.Z = FMath::Min(V.Z, -(Head - T.WaterLineZ) * T.ZoneSoftness);
		}
		return;
	}
	if (S <= 1 || !T.bUnderwater)
	{
		// 满身粘土：只能在底部走、跳；不在水里时所有状态都是正常重力
		Move->GravityScale = T.HeavyGravityScale;
	}
	else if (S == 2)
	{
		// 下 2/3：缓慢下沉，可连续蹬水，顶部被分界线软挡
		Move->GravityScale = T.SwimGravity / 980.f;
		if (!Move->IsMovingOnGround())
		{
			V.Z = FMath::Max(V.Z, -T.SwimMaxFall);
		}
		// 「微微上浮悬空」只做视觉（见 UpdateVisualHover）：碰撞体留在地面，否则会钻不进低矮平台
		if (Head > T.UpperLineZ)
		{
			V.Z = FMath::Min(V.Z, -(Head - T.UpperLineZ) * T.ZoneSoftness);
		}
	}
	else
	{
		// 上 1/3：正浮力，悬浮在目标高度附近，不会沉到分界线以下
		Move->GravityScale = 0.f;
		const float Accel = (T.FloatTargetZ - Loc.Z) * T.FloatSpring - V.Z * T.FloatDamping;
		V.Z = FMath::Clamp(V.Z + Accel * DeltaSeconds, -T.FloatMaxSpeed, T.FloatMaxSpeed);
		if (Feet < T.UpperLineZ && Loc.Z > T.UpperLineZ - 20.f)
		{
			V.Z = FMath::Max(V.Z, (T.UpperLineZ - Feet) * T.ZoneSoftness);
		}
		if (Move->IsMovingOnGround() && V.Z > 1.f)
		{
			Move->SetMovementMode(MOVE_Falling);
		}
	}
}

void AClayPlayer::LimitSlideSpeed(float DeltaSeconds)
{
	// 贴着很滑的斜面（向下扫一小段）：按住方向键时滑得比斜面本身快，滑出去的落点会变；限制水平速度
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ClaySlide), false, this);
	const FVector Loc = GetActorLocation();
	if (GetWorld()->SweepSingleByChannel(Hit, Loc, Loc - FVector(0.0, 0.0, 8.0), FQuat::Identity, ECC_Pawn, GetCapsuleComponent()->GetCollisionShape(), Params)
		&& Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(ClayTags::Slippery))
	{
		SlideTimer = 0.4f;
		// 斜面的法线指向上坡的反方向：法线朝左 = 往左是下坡
		SlideDownhillX = FMath::Abs(Hit.ImpactNormal.X) > 0.05 ? FMath::Sign((float)Hit.ImpactNormal.X) : 0.f;
		// 架在很滑的斜面的边角上：算「在空中」但被托住、速度是 0，会一直卡着（音乐关02 斜放的海报）。
		// 卡住一小会儿就往下坡（边角时往角色偏的那边）推一下，让它滑下去
		UCharacterMovementComponent* Move = GetCharacterMovement();
		if (Move->IsFalling() && Move->Velocity.SizeSquared() < 25.0 * 25.0)
		{
			SlideStuckTime += DeltaSeconds;
			if (SlideStuckTime > 0.2f)
			{
				const float Side = SlideDownhillX != 0.f ? SlideDownhillX : (Loc.X >= Hit.ImpactPoint.X ? 1.f : -1.f);
				Move->Velocity = FVector(Side * 120.0, 0.0, -60.0);
				SlideStuckTime = 0.f;
				UE_LOG(LogTemp, Display, TEXT("[Player] 卡在滑面边角上，往 %s 推一下 (%.0f, %.0f)"), Side > 0.f ? TEXT("右") : TEXT("左"), Loc.X, Loc.Z);
			}
		}
		else
		{
			SlideStuckTime = 0.f;
		}
	}
	else
	{
		SlideDownhillX = 0.f;
		SlideStuckTime = 0.f;
	}
	if (SlideTimer > 0.f)
	{
		SlideTimer -= DeltaSeconds;
		FVector& V = GetCharacterMovement()->Velocity;
		const float Max = FClayTuning::Get().SlideMaxSpeed;
		V.X = FMath::Clamp(V.X, -Max, Max);
	}
}

void AClayPlayer::Tick(float DeltaSeconds)
{
	UpdateVertical(DeltaSeconds);
	LimitSlideSpeed(DeltaSeconds);
	Super::Tick(DeltaSeconds);

	Time += DeltaSeconds;
	KickCooldown = FMath::Max(0.f, KickCooldown - DeltaSeconds);
	TransformTimer = FMath::Max(0.f, TransformTimer - DeltaSeconds);
	SquashTime = FMath::Max(0.f, SquashTime - DeltaSeconds);
	ApplyBodySize(false);
	if (PropLaunchSpeed > 0.f)
	{
		UCharacterMovementComponent* Move = GetCharacterMovement();
		if (Move->IsMovingOnGround())
		{
			PropLaunchSpeed = 0.f;
			Move->BrakingDecelerationFalling = 1400.f;
		}
		else
		{
			Move->MaxWalkSpeed = FMath::Max(Move->MaxWalkSpeed, PropLaunchSpeed);
			Move->BrakingDecelerationFalling = 0.f;
		}
	}
	PushRings();
	UpdateVisualHover(DeltaSeconds);
	TickSfx();

	if (bAnimArt)
	{
		TickAnimation(DeltaSeconds);
	}
	else
	{
		TickGreyboxVisual();
	}
}

void AClayPlayer::TickSfx()
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bGrounded = Move->IsMovingOnGround();
	// 从空中落下来（下落够快，不是走下小台阶）：「落地」
	if (bGrounded && !bSfxWasGrounded && SfxLastVZ < -250.f && !IsHidden())
	{
		ClayAudio::Play(this, TEXT("Player.Land"), FMath::Clamp(-SfxLastVZ / 900.f, 0.5f, 1.f), 1.f, 0.15f);
	}
	bSfxWasGrounded = bGrounded;
	SfxLastVZ = Move->Velocity.Z;
	if (bGrounded && JumpTail.IsValid() && JumpTail->IsActive())
	{
		JumpTail->Deactivate(); // 已经发出去的粒子自然消失
	}
	// 在地面上走：脚步声循环，停下 / 离地 / 挂着 / 钻进管道就淡出
	const bool bWalking = bGrounded && FMath::Abs(Move->Velocity.X) > 60.f && !IsHanging() && !IsHidden() && !IsSwimming();
	ClayAudio::SetLoop(this, FootstepLoop, TEXT("Player.Footsteps"), bWalking);
}

void AClayPlayer::UpdateVisualHover(float DeltaSeconds)
{
	// 分裂 2 块时画面微微上浮并轻轻起伏，提示玩家可以往上漂；头顶空间不够时自动降低，不穿进平台
	const FClayTuning& T = FClayTuning::Get();
	float Target = 0.f;
	if (T.bUnderwater && Splits() == 2 && GetCharacterMovement()->IsMovingOnGround())
	{
		const float HalfH = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		float Room = T.SwimHover;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ClayHoverRoom), false, this);
		const FVector Top = GetActorLocation() + FVector(0.0, 0.0, HalfH);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Top, Top + FVector(0.0, 0.0, T.SwimHover + 4.f), ECC_Visibility, Params))
		{
			Room = FMath::Max(0.f, (float)(Hit.ImpactPoint.Z - Top.Z) - 4.f);
		}
		Target = FMath::Min(T.SwimHover, Room) * (0.75f + 0.25f * FMath::Sin(Time * 3.f));
	}
	VisualHover = FMath::FInterpTo(VisualHover, Target, DeltaSeconds, 6.f);
}

void AClayPlayer::TickGreyboxVisual()
{
	// 灰盒小人：朝向 + 粘土的弹性形变
	const FClayTuning& T = FClayTuning::Get();
	const int32 Body = GetBody();
	const float Squash = SquashTime > 0.f ? FMath::Sin(SquashTime / 0.25f * PI) * 0.12f : 0.f;
	const float Float = IsSwimming() ? 0.03f * FMath::Sin(Time * 3.f) : 0.f;
	const float H = T.BodyHeight(Body) * (1.f - Squash + Float);
	const float W = T.BodyRadius(Body) * 2.f / 0.80f * (1.f + Squash - Float);
	Sprite->SetSize(FVector2D(W, H));
	Sprite->SetRelativeLocation(FVector(0.0, 0.0, (H - T.BodyHeight(Body)) * 0.5f + VisualHover));
	Sprite->SetFlipX(bFacingLeft);
}

float AClayPlayer::StartTransition(int32 State, bool bReverse)
{
	const FClayAnimSet& Anim = FClayAnimSet::Get();
	const FClayAnimClip* Clip = bAnimArt ? Anim.Find(State, TEXT("Split")) : nullptr;
	if (!Clip)
	{
		return 0.f; // 状态 6 ↔ 5 没有转换动画，直接切换
	}
	TransitionState = State;
	bTransitionReverse = bReverse;
	SetAnimMode(EAnimMode::Transition);
	return Clip->Frames / Anim.GetFps(TEXT("Split"), 15.f);
}

void AClayPlayer::SetAnimMode(EAnimMode Mode)
{
	if (AnimMode == EAnimMode::Transition && Mode != EAnimMode::Transition && TransformTimer > 0.f)
	{
		return; // 转换动画播完前不被打断
	}
	AnimMode = Mode;
	AnimTime = 0.f;
}

void AClayPlayer::ShowFrame(const FClayAnimClip& Clip, int32 Frame, bool bFlip)
{
	const FClayAnimSet& Anim = FClayAnimSet::Get();
	if (Clip.Key != AppliedClipKey)
	{
		UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
		FGreyArt Art = Sub ? Sub->FindArt(Clip.Key) : FGreyArt();
		if (!Art.Texture)
		{
			return;
		}
		Art.Pivot = FVector2D(0.5, 0.0); // 画布底边对齐脚底
		Sprite->SetArt(Art, Anim.FrameSize * Anim.Scale);
		AppliedClipKey = Clip.Key;
	}
	Frame = FMath::Clamp(Frame, 0, Clip.Frames - 1);
	Sprite->SetUVRect(FVector2D((double)Frame / Clip.Frames, 0.0), FVector2D((double)(Frame + 1) / Clip.Frames, 1.0));
	Sprite->SetFlipX(bFlip);
	const float HalfH = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Sprite->SetRelativeLocation(FVector(0.0, 0.0, -HalfH - Anim.FeetOffset * Anim.Scale + VisualHover));
}

void AClayPlayer::TickAnimation(float DeltaSeconds)
{
	const FClayAnimSet& Anim = FClayAnimSet::Get();
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bOnGround = Move->IsMovingOnGround();
	const bool bFloating = IsSwimming(); // 水中漂浮：不动 idle、移动 move（决策 P17）
	const float Vx = Move->Velocity.X;
	const float Vz = Move->Velocity.Z;
	const int32 State = FMath::Clamp(GetBody(), 1, 5);
	AnimTime += DeltaSeconds;

	// ---- 转换动画（分裂 / 回收）优先 ----
	if (AnimMode == EAnimMode::Transition)
	{
		const FClayAnimClip* Clip = Anim.Find(TransitionState, TEXT("Split"));
		const float Fps = Anim.GetFps(TEXT("Split"), 15.f);
		if (Clip && AnimTime * Fps < Clip->Frames)
		{
			const int32 Idx = FMath::FloorToInt(AnimTime * Fps);
			ShowFrame(*Clip, bTransitionReverse ? Clip->Frames - 1 - Idx : Idx, false);
			return;
		}
		AnimMode = bOnGround || bFloating ? EAnimMode::Idle : EAnimMode::JumpAir;
		AnimTime = 0.f;
	}

	// ---- 状态切换 ----
	switch (AnimMode)
	{
	case EAnimMode::Idle:
	case EAnimMode::Move:
		if (!bOnGround && !bFloating)
		{
			SetAnimMode(EAnimMode::JumpAir); // 走下平台边缘等
		}
		else
		{
			const EAnimMode Want = FMath::Abs(Vx) > 20.f ? EAnimMode::Move : EAnimMode::Idle;
			if (Want != AnimMode)
			{
				SetAnimMode(Want);
			}
		}
		break;
	case EAnimMode::JumpAir:
		if (bFloating && Vz <= Anim.RiseSpeed)
		{
			SetAnimMode(EAnimMode::Idle); // 蹬水上升结束，回到漂浮的 idle
		}
		else if (bOnGround)
		{
			SetAnimMode(bFloating ? EAnimMode::Idle : EAnimMode::JumpLand);
		}
		break;
	default:
		break;
	}

	// ---- 选帧 ----
	const FClayAnimClip* Jump = Anim.Find(State, TEXT("Jump"));
	switch (AnimMode)
	{
	case EAnimMode::Idle:
	case EAnimMode::Move:
	{
		const bool bMove = AnimMode == EAnimMode::Move;
		if (const FClayAnimClip* Clip = Anim.Find(State, bMove ? TEXT("Move") : TEXT("Idle")))
		{
			const float Fps = Anim.GetFps(bMove ? TEXT("Move") : TEXT("Idle"), 12.f);
			ShowFrame(*Clip, FMath::FloorToInt(AnimTime * Fps) % Clip->Frames, bMove && bFacingLeft);
		}
		break;
	}
	case EAnimMode::JumpTakeoff:
		if (Jump)
		{
			const int32 A = FClayAnimSet::MapJumpFrame(Anim.JumpTakeoff.X, Jump->Frames);
			const int32 B = FClayAnimSet::MapJumpFrame(Anim.JumpTakeoff.Y, Jump->Frames);
			const int32 Idx = A + FMath::FloorToInt(AnimTime * Anim.GetFps(TEXT("JumpTakeoff"), 20.f));
			if (Idx > B)
			{
				SetAnimMode(EAnimMode::JumpAir);
			}
			else
			{
				ShowFrame(*Jump, Idx, false);
				break;
			}
		}
		[[fallthrough]];
	case EAnimMode::JumpAir:
		if (Jump)
		{
			int32 T = Anim.JumpApex;
			if (Vz > Anim.RiseSpeed)
			{
				T = Anim.JumpRise;
			}
			else if (Vz < -Anim.RiseSpeed)
			{
				T = Vz < -Anim.RiseSpeed * 4.f ? Anim.JumpFall.Y : Anim.JumpFall.X;
			}
			ShowFrame(*Jump, FClayAnimSet::MapJumpFrame(T, Jump->Frames), false);
		}
		break;
	case EAnimMode::JumpLand:
		if (Jump)
		{
			const int32 A = FClayAnimSet::MapJumpFrame(Anim.JumpLand.X, Jump->Frames);
			const int32 B = FClayAnimSet::MapJumpFrame(Anim.JumpLand.Y, Jump->Frames);
			const int32 Idx = A + FMath::FloorToInt(AnimTime * Anim.GetFps(TEXT("JumpLand"), 18.f));
			if (Idx > B || FMath::Abs(Vx) > 20.f)
			{
				SetAnimMode(FMath::Abs(Vx) > 20.f ? EAnimMode::Move : EAnimMode::Idle); // 落地后马上走动就不等恢复帧
			}
			else
			{
				ShowFrame(*Jump, Idx, false);
			}
		}
		break;
	default:
		break;
	}
}

void AClayPlayer::PushRings()
{
	const FClayTuning& T = FClayTuning::Get();
	const FVector Vel = GetCharacterMovement()->Velocity;
	const FVector Loc = GetActorLocation();
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();

	TArray<AActor*> Overlaps;
	GetCapsuleComponent()->GetOverlappingActors(Overlaps, ARing::StaticClass());
	for (AActor* A : Overlaps)
	{
		ARing* Ring = Cast<ARing>(A);
		if (!Ring || !Ring->IsFree())
		{
			continue;
		}
		const FVector D = Ring->GetActorLocation() - Loc;
		FVector2D RingVel = Ring->GetVelocity2D();

		// 水平：角色朝圆环移动时，圆环跟着角色的速度走（有上限）
		const float Dir = FMath::Sign(D.X);
		if (Dir != 0.f && Vel.X * Dir > 0.f)
		{
			const float Target = FMath::Clamp(Vel.X * T.RingPushRatio, -T.RingPushMax, T.RingPushMax);
			if (RingVel.X * Dir < Target * Dir)
			{
				RingVel.X = Target;
			}
		}
		// 轻微分离：重叠太深时把圆环往外挪，避免卡在角色身体里
		const float MinGap = Radius + T.RingOuter * 0.6f;
		if (FMath::Abs(D.X) < MinGap && Dir != 0.f && FMath::Abs(RingVel.X) < 60.f)
		{
			RingVel.X = Dir * 60.f;
		}
		// 竖直：从下往上顶时，只给一点向上的速度
		if (D.Z > 0.f && Vel.Z > 0.f)
		{
			RingVel.Y = FMath::Max(RingVel.Y, FMath::Min(Vel.Z * 0.5f, T.RingLiftMax));
		}
		Ring->SetVelocity2D(RingVel);
	}
}

FString AClayPlayer::GetZoneText() const
{
	const int32 S = Splits();
	if (bInFlow)
	{
		return TEXT("被水流托起");
	}
	if (FClayTuning::Get().HasWaterLine() && !FClayTuning::Get().bUnderwater)
	{
		if (!bInWater)
		{
			return FString();
		}
		return IsSwimming() ? TEXT("在水里游：空格蹬水（出不了水面，走管道上去）") : TEXT("身体沉重：沉在水底（分裂粘土就能游起来）");
	}
	if (!FClayTuning::Get().bUnderwater)
	{
		return FString();
	}
	if (S <= 1)
	{
		return TEXT("身体沉重：只能在底部行走/跳跃");
	}
	if (S == 2)
	{
		return TEXT("微微上浮：可在下方2/3活动（空格蹬水）");
	}
	return TEXT("身体很轻：浮到上方1/3");
}
