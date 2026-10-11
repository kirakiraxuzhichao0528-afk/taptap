#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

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

	Sprite->SetArt(GreyArt::Player(this));
	Sprite->SetLayer(ClayLayer::Player);
	RangeSprite->SetArt(GreyArt::RangeRing(this, T.PlaceRange));
	RangeSprite->SetLayer(ClayLayer::Preview - 1);
	RangeSprite->SetRelativeLocation(FVector(0.0, -40.0, 0.0));
	SetRangeVisible(false);

	GetCharacterMovement()->PushForceFactor = T.PushForce;
	GetCharacterMovement()->InitialPushForceFactor = T.PushForce * 0.5f;
	ApplyBodySize(true);
}

int32 AClayPlayer::Splits() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AClayPiece>& P : Pieces)
	{
		Count += P.IsValid() ? 1 : 0;
	}
	return Count;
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
	SquashTime = 0.25f;
	ApplyBodySize(false);
}

void AClayPlayer::OnPieceReturned(AClayPiece* Piece)
{
	if (Piece && Piece->IsBonus())
	{
		// 额外粘土：身体上限永久 +1
		++BodyMax;
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->ShowMessage(TEXT("吸收了额外粘土！身体上限 +1"), 2.f);
		}
	}
	Pieces.RemoveAll([Piece](const TWeakObjectPtr<AClayPiece>& P) { return !P.IsValid() || P.Get() == Piece; });
	SquashTime = 0.25f;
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

void AClayPlayer::MoveInput(float Axis)
{
	if (!FMath::IsNearlyZero(Axis))
	{
		AddMovementInput(FVector(1.f, 0.f, 0.f), Axis);
		bFacingLeft = Axis < 0.f;
	}
}

void AClayPlayer::JumpInput()
{
	const FClayTuning& T = FClayTuning::Get();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const int32 S = Splits();
	if (S <= 1)
	{
		if (Move->IsMovingOnGround())
		{
			LaunchCharacter(FVector(0.f, 0.f, T.JumpBase + T.JumpPerSplit * S), false, true);
			SquashTime = 0.2f;
		}
		return;
	}
	if (KickCooldown > 0.f)
	{
		return;
	}
	// 漂浮状态：水中蹬水
	KickCooldown = T.KickCooldown;
	LaunchCharacter(FVector(0.f, 0.f, S == 2 ? T.SwimKick : T.FloatKick), false, true);
	SquashTime = 0.2f;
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

	if (S <= 1)
	{
		// 满身粘土：只能在底部走、跳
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
		// 微微上浮悬空：贴近下方支撑时被轻轻托起，提示玩家可以往上漂
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ClayHover), false, this);
		const FVector Start = Loc;
		const FVector End = Loc - FVector(0.0, 0.0, HalfH + T.SwimHover + 10.f);
		if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
		{
			const float Gap = Feet - Hit.ImpactPoint.Z;
			if (Gap < T.SwimHover)
			{
				V.Z = FMath::Max(V.Z, (T.SwimHover - Gap) * 4.f);
				if (Move->IsMovingOnGround() && V.Z > 1.f)
				{
					Move->SetMovementMode(MOVE_Falling);
				}
			}
		}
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

void AClayPlayer::Tick(float DeltaSeconds)
{
	UpdateVertical(DeltaSeconds);
	Super::Tick(DeltaSeconds);

	Time += DeltaSeconds;
	KickCooldown = FMath::Max(0.f, KickCooldown - DeltaSeconds);
	SquashTime = FMath::Max(0.f, SquashTime - DeltaSeconds);
	ApplyBodySize(false);

	// 表现：朝向 + 粘土的弹性形变
	const FClayTuning& T = FClayTuning::Get();
	const int32 Body = GetBody();
	const float Squash = SquashTime > 0.f ? FMath::Sin(SquashTime / 0.25f * PI) * 0.12f : 0.f;
	const float Float = Splits() >= 2 ? 0.03f * FMath::Sin(Time * 3.f) : 0.f;
	const float H = T.BodyHeight(Body) * (1.f - Squash + Float);
	const float W = T.BodyRadius(Body) * 2.f / 0.80f * (1.f + Squash - Float);
	Sprite->SetSize(FVector2D(W, H));
	Sprite->SetRelativeLocation(FVector(0.0, 0.0, (H - T.BodyHeight(Body)) * 0.5f));
	Sprite->SetFlipX(bFacingLeft);
}

FString AClayPlayer::GetZoneText() const
{
	const int32 S = Splits();
	if (bInFlow)
	{
		return TEXT("被水流托起");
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
