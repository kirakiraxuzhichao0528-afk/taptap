#include "Greybox/ClayPiece.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "Greybox/ClayAudio.h"

AClayPiece::AClayPiece()
{
	PrimaryActorTick.bCanEverTick = true;

	Body = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->bUseComplexAsSimpleCollision = false;
	Body->bUseAsyncCooking = false;
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Body->SetGenerateOverlapEvents(true);
	Body->SetNotifyRigidBodyCollision(true);
	Body->SetCanEverAffectNavigation(false);
	Body->ComponentTags.Add(ClayTags::Solid);
	Body->BodyInstance.bLockTranslation = true;
	Body->BodyInstance.bLockRotation = true;
	Body->BodyInstance.DOFMode = EDOFMode::XZPlane;

	Glow = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Body);
	Sprite = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Sprite"));
	Sprite->SetupAttachment(Body);
}

void AClayPiece::BuildConvex(UProceduralMeshComponent* Mesh, EClayShape InShape, float Inflate)
{
	TArray<FVector2D> Outline;
	GreyArt::ClayOutline(InShape, Outline, Inflate);
	TArray<FVector> Points;
	for (const FVector2D& P : Outline)
	{
		Points.Add(FVector(P.X, -30.0, P.Y));
		Points.Add(FVector(P.X, 30.0, P.Y));
	}
	Mesh->ClearCollisionConvexMeshes();
	Mesh->AddCollisionConvexMesh(Points);
}

void AClayPiece::Init(EClayShape InShape, float InAngle, bool bInStuck, bool bInBonus)
{
	Shape = InShape;
	bBonus = bInBonus;
	SetActorRotation(Clay2D::AngleToRot(InAngle));
	BuildConvex(Body, Shape, 0.f);

	float ArtRotation = 0.f;
	const FGreyArt Art = GreyArt::ClayArt(this, Shape, ArtRotation);
	// 图拉到碰撞体大小（关卡会缩放粘土，原图比碰撞大会和旁边的粘土叠在一起）；长条的图是竖着画的
	FVector2D ArtSize = GreyArt::ClaySize(Shape);
	if (FMath::IsNearlyEqual(FMath::Abs(ArtRotation), 90.f))
	{
		ArtSize = FVector2D(ArtSize.Y, ArtSize.X);
	}
	Sprite->SetArt(Art, ArtSize);
	Sprite->SetRelativeRotation(Clay2D::AngleToRot(ArtRotation));
	Sprite->SetLayer(ClayLayer::Clay);
	Glow->SetArt(GreyArt::ClayGlow(this, Shape));
	Glow->SetLayer(ClayLayer::Clay - 1);
	Glow->SetOpacity(0.f);

	Body->OnComponentHit.AddUniqueDynamic(this, &AClayPiece::OnBodyHit);

	bStuck = !bInStuck; // 强制刷新
	SetStuck(bInStuck);
	// 碰撞体是生成后才建的，需要手动刷新一次重叠（否则静止的粘土压不住水泵）
	UpdateOverlaps(true);
}

void AClayPiece::SetStuck(bool bNewStuck)
{
	if (bStuck == bNewStuck)
	{
		return;
	}
	bStuck = bNewStuck;
	if (bStuck)
	{
		Body->SetSimulatePhysics(false);
		return;
	}

	const FClayTuning& T = FClayTuning::Get();
	Body->SetSimulatePhysics(true);
	Body->SetEnableGravity(false);
	Body->SetLinearDamping(T.ClayDamping);
	Body->SetAngularDamping(1.5f);
	Body->SetMassOverrideInKg(NAME_None, T.ClayMassKg, true);
	ClayCollision::LockToPlane(Body);
	Body->WakeAllRigidBodies();
}

void AClayPiece::BeginRecall(AClayPlayer* Target)
{
	if (bRecalling)
	{
		return;
	}
	bRecalling = true;
	RecallTarget = Target;
	RecallStart = GetActorLocation();
	RecallAlpha = 0.f;
	Body->SetSimulatePhysics(false);
	SetActorEnableCollision(false);
	SetHighlight(1);
}

void AClayPiece::SetHighlight(int32 Mode)
{
	Highlight = Mode;
	if (Mode == 0)
	{
		Glow->SetOpacity(0.f);
	}
}

float AClayPiece::GetAngle() const
{
	const FVector Fwd = GetActorForwardVector();
	return FMath::RadiansToDegrees(FMath::Atan2(Fwd.Z, Fwd.X));
}

FVector2D AClayPiece::GetPos2D() const
{
	return Clay2D::To2D(GetActorLocation());
}

void AClayPiece::GetWorldOutline(TArray<FVector2D>& Out, float Inflate) const
{
	TArray<FVector2D> Local;
	GreyArt::ClayOutline(Shape, Local, Inflate);
	const FVector2D Pos = GetPos2D();
	const float Angle = GetAngle();
	Out.Reset();
	for (const FVector2D& P : Local)
	{
		Out.Add(Pos + Clay2D::Rotate(P, Angle));
	}
}

bool AClayPiece::ContainsPoint(const FVector2D& P) const
{
	TArray<FVector2D> Outline;
	GetWorldOutline(Outline, 6.f);
	return Clay2D::PointInPolygon(P, Outline);
}

FVector2D AClayPiece::GetTipWorld() const
{
	return GetPos2D() + Clay2D::Rotate(GreyArt::TriangleTip(), GetAngle());
}

void AClayPiece::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const FClayTuning& T = FClayTuning::Get();

	if (bRecalling)
	{
		AClayPlayer* Player = RecallTarget.Get();
		if (!Player)
		{
			Destroy();
			return;
		}
		RecallAlpha += DeltaSeconds / FMath::Max(T.RecallTime, 0.05f);
		const float A = FMath::Clamp(RecallAlpha, 0.f, 1.f);
		FVector Pos = FMath::Lerp(RecallStart, Player->GetActorLocation(), A * A);
		Pos.Y = 30.0;
		SetActorLocation(Pos);
		SetActorScale3D(FVector(1.f - 0.7f * A));
		Glow->SetOpacity(1.f - A);
		if (RecallAlpha >= 1.f)
		{
			Player->OnPieceReturned(this);
			if (AClayGameMode* GM = AClayGameMode::Get(this))
			{
				GM->UnregisterPiece(this);
			}
			Destroy();
		}
		return;
	}

	if (Highlight > 0)
	{
		Glow->SetOpacity((Highlight == 1 ? 0.75f : 0.5f) + 0.25f * FMath::Sin(Time * 9.f));
	}

	if (!bStuck)
	{
		AClayGameMode* GM = AClayGameMode::Get(this);
		const FVector Loc = GetActorLocation();
		const FVector Vel = Body->GetPhysicsLinearVelocity();
		if (GM)
		{
			const FFlowSample Flow = GM->SampleFlow(Loc, this);
			// 有水位线的关卡（决策 K2）：水面以上掉得快，进水后变慢
			const bool bAir = T.HasWaterLine() && !T.IsWaterAt(Loc.Z);
			if (T.HasWaterLine())
			{
				Body->SetLinearDamping(bAir ? T.AirClayDamping : T.ClayDamping);
			}
			Body->AddForce(GM->FlowAccel(Flow, Loc, Vel, bAir ? T.AirClayGravity : T.ClayGravity), NAME_None, true);
		}
		LastVelocity = Vel;

		// 掉出关卡保护
		if (Loc.Z < -200.f)
		{
			SetActorLocation(FVector(FMath::Clamp(Loc.X, 50.f, T.LevelLength - 50.f), 0.0, T.FloorZ + 80.f), false, nullptr, ETeleportType::TeleportPhysics);
			Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
		}
	}
}

void AClayPiece::OnBodyHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (bRecalling || bStuck || !Other)
	{
		return;
	}
	const FClayTuning& T = FClayTuning::Get();
	// 掉下来碰到朝上的面（地面、平台）：「粘土落地」，下落越快越响
	if (LastVelocity.Z < -180.f && Hit.ImpactNormal.Z > 0.5f)
	{
		ClayAudio::Play(this, TEXT("Clay.Land"), FMath::Clamp((float)-LastVelocity.Z / 700.f, 0.4f, 1.f), 1.f, 0.12f);
	}

	// 刺破：三角尖端接触 + 一定速度
	if (Shape == EClayShape::Triangle)
	{
		if (AWaterBaby* Baby = Cast<AWaterBaby>(Other))
		{
			const float TipDist = (GetTipWorld() - Clay2D::To2D(Baby->GetActorLocation())).Size();
			if (TipDist <= Baby->GetRadius() + 10.f && LastVelocity.Size() >= T.PierceSpeed)
			{
				Baby->Pop();
			}
		}
	}

	if (ASeesaw* Seesaw = Cast<ASeesaw>(Other))
	{
		Seesaw->OnImpact(this, LastVelocity, Hit.ImpactPoint);
	}
}

AClayPiece::FPlacementTest AClayPiece::TestPlacement(const UWorld* World, const UPrimitiveComponent* Probe, const FVector& Pos, const FQuat& Rot, const TArray<const AActor*>& Ignore)
{
	FPlacementTest Result;
	if (!World || !Probe)
	{
		return Result;
	}

	FComponentQueryParams Params(SCENE_QUERY_STAT(ClayPlacement));
	for (const AActor* A : Ignore)
	{
		Params.AddIgnoredActor(A);
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ClayCollision::RingChannel);

	auto IsSolid = [](const FOverlapResult& O) -> bool
	{
		const UPrimitiveComponent* C = O.GetComponent();
		if (!C || !C->ComponentHasTag(ClayTags::Solid) || !C->IsCollisionEnabled())
		{
			return false;
		}
		const AClayPiece* Piece = Cast<AClayPiece>(C->GetOwner());
		return !(Piece && Piece->IsRecalling());
	};

	TArray<FOverlapResult> Overlaps;
	World->ComponentOverlapMulti(Overlaps, Probe, Pos, Rot, Params, Objects);
	for (const FOverlapResult& O : Overlaps)
	{
		if (IsSolid(O))
		{
			Result.bBlocked = true;
			break;
		}
	}

	// 用四个方向的小偏移近似「外扩一圈」来判断是否接触到支点
	const float Offset = 5.f;
	const FVector Offsets[] = { FVector(Offset, 0, 0), FVector(-Offset, 0, 0), FVector(0, 0, Offset), FVector(0, 0, -Offset) };
	for (const FVector& D : Offsets)
	{
		Overlaps.Reset();
		World->ComponentOverlapMulti(Overlaps, Probe, Pos + D, Rot, Params, Objects);
		for (const FOverlapResult& O : Overlaps)
		{
			if (!IsSolid(O))
			{
				continue;
			}
			const UPrimitiveComponent* C = O.GetComponent();
			if (const AClayPiece* Piece = Cast<AClayPiece>(C->GetOwner()))
			{
				Result.bTouch = true;
				Result.bSticky |= Piece->IsStuck();
			}
			else if (C->ComponentHasTag(ClayTags::Sticky))
			{
				Result.bTouch = true;
				Result.bSticky = true;
			}
			else if (C->ComponentHasTag(ClayTags::Support))
			{
				Result.bTouch = true;
			}
		}
	}
	return Result;
}
