#include "Greybox/ClayPlayerController.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "Misc/Paths.h"

// ============================================================================
// AClayPreview
// ============================================================================

AClayPreview::AClayPreview()
{
	Probe = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Probe"));
	RootComponent = Probe;
	Probe->bUseComplexAsSimpleCollision = false;
	Probe->SetMobility(EComponentMobility::Movable);
	// 只用于查询：不挡任何东西，也不产生重叠事件
	Probe->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Probe->SetCollisionObjectType(ECC_WorldDynamic);
	Probe->SetCollisionResponseToAllChannels(ECR_Ignore);
	Probe->SetGenerateOverlapEvents(false);
	Probe->SetCanEverAffectNavigation(false);

	Ghost = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Ghost"));
	Ghost->SetupAttachment(Probe);
	Arrow = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Arrow"));
	Arrow->SetupAttachment(Probe);
	Arrow->SetUsingAbsoluteRotation(true);
	Arrow->SetUsingAbsoluteLocation(true);
}

void AClayPreview::SetShape(EClayShape NewShape)
{
	if (Shape == NewShape)
	{
		return;
	}
	Shape = NewShape;
	AClayPiece::BuildConvex(Probe, Shape, 0.f);
	Ghost->SetArt(GreyArt::ClayGhost(this, Shape));
	Ghost->SetLayer(ClayLayer::Preview);
	Arrow->SetArt(GreyArt::ArrowDown(this));
	Arrow->SetLayer(ClayLayer::Preview);
}

void AClayPreview::Show(bool bVisible)
{
	SetActorHiddenInGame(!bVisible);
}

AClayPiece::FPlacementTest AClayPreview::Evaluate(const FVector2D& Pos, float Angle, const TArray<const AActor*>& Ignore)
{
	const FQuat Rot = Clay2D::AngleToRot(Angle).Quaternion();
	const FVector Loc = Clay2D::To3D(Pos);
	SetActorLocationAndRotation(Loc + FVector(0.0, 60.0, 0.0), Rot);

	TArray<const AActor*> AllIgnore = Ignore;
	AllIgnore.Add(this);
	const AClayPiece::FPlacementTest Result = AClayPiece::TestPlacement(GetWorld(), Probe, Loc, Rot, AllIgnore);

	State = Result.bBlocked ? EState::Red : (Result.bTouch ? EState::Green : EState::Yellow);
	switch (State)
	{
	case EState::Green: Ghost->SetTint(FLinearColor(0.35f, 0.95f, 0.45f, 0.95f)); break;
	case EState::Yellow: Ghost->SetTint(FLinearColor(1.f, 0.85f, 0.2f, 0.95f)); break;
	default: Ghost->SetTint(FLinearColor(1.f, 0.3f, 0.3f, 0.85f)); break;
	}

	// 黄色：没有支撑，显示向下箭头
	TArray<FVector2D> Outline;
	GreyArt::ClayOutline(Shape, Outline);
	double Bottom = 0.0;
	for (const FVector2D& P : Outline)
	{
		Bottom = FMath::Min(Bottom, Clay2D::Rotate(P, Angle).Y);
	}
	Arrow->SetWorldLocation(FVector(Pos.X, 70.0, Pos.Y + Bottom - 8.0));
	Arrow->SetTint(FLinearColor(1.f, 0.85f, 0.2f, 0.95f));
	Arrow->SetVisibility(State == EState::Yellow);
	return Result;
}

// ============================================================================
// AClayPlayerController
// ============================================================================

AClayPlayerController::AClayPlayerController()
{
	bShowMouseCursor = true;
	bAutoManageActiveCameraTarget = false;
	DefaultMouseCursor = EMouseCursor::Crosshairs;
}

void AClayPlayerController::BeginPlay()
{
	Super::BeginPlay();
	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(Mode);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Preview = GetWorld()->SpawnActor<AClayPreview>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Preview)
	{
		Preview->SetShape(Selected);
		Preview->Show(false);
	}
}

bool AClayPlayerController::GetMouseWorld(FVector2D& Out) const
{
	FVector Loc, Dir;
	if (DeprojectMousePositionToWorld(Loc, Dir))
	{
		Out = FVector2D(Loc.X, Loc.Z);
		return true;
	}
	return false;
}

AClayPreview::EState AClayPlayerController::GetPreviewState() const
{
	return Preview ? Preview->GetState() : AClayPreview::EState::Yellow;
}

void AClayPlayerController::SelectShape(EClayShape Shape)
{
	Selected = Shape;
	if (Preview)
	{
		Preview->SetShape(Shape);
	}
}

void AClayPlayerController::UpdateHighlights(AClayPlayer* ClayPawn, AClayPiece* Hovered)
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!GM)
	{
		return;
	}
	for (const TWeakObjectPtr<AClayPiece>& Weak : GM->GetPieces())
	{
		AClayPiece* Piece = Weak.Get();
		if (!Piece || Piece->IsRecalling())
		{
			continue;
		}
		int32 Mode = 0;
		if (Piece == Hovered)
		{
			Mode = 1;
		}
		else if (RangeHintTimer > 0.f && ClayPawn->InRange(Piece->GetPos2D()))
		{
			Mode = 2;
		}
		Piece->SetHighlight(Mode);
	}
}

void AClayPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	AClayGameMode* GM = AClayGameMode::Get(this);
	AClayPlayer* ClayPawn = Cast<AClayPlayer>(GetPawn());
	if (!GM || !ClayPawn)
	{
		return;
	}
	const FClayTuning& T = FClayTuning::Get();

	// ---- 系统键 ----
	if (WasInputKeyJustPressed(EKeys::F5))
	{
		bPlacing = false;
		if (Preview) { Preview->Show(false); }
		GM->ResetLevel();
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F1))
	{
		GM->bShowLabels = !GM->bShowLabels;
	}
	if (WasInputKeyJustPressed(EKeys::F9))
	{
		if (UGreyboxArtSubsystem* Art = UGreyboxArtSubsystem::Get(this))
		{
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("GreyboxArt");
			const int32 Count = Art->ExportAll(Dir);
			GM->ShowMessage(FString::Printf(TEXT("已导出 %d 张素材到 Saved/GreyboxArt"), Count), 3.f);
		}
	}
	if (GM->bComplete)
	{
		ClayPawn->MoveInput(0.f);
		return;
	}

	// ---- 移动 ----
	const float Axis = ((IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right)) ? 1.f : 0.f)
		- ((IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left)) ? 1.f : 0.f);
	ClayPawn->MoveInput(Axis);
	if (WasInputKeyJustPressed(EKeys::SpaceBar) || WasInputKeyJustPressed(EKeys::W) || WasInputKeyJustPressed(EKeys::Up))
	{
		ClayPawn->JumpInput();
	}

	// ---- 形状 ----
	if (WasInputKeyJustPressed(EKeys::One)) { SelectShape(EClayShape::Block); }
	if (WasInputKeyJustPressed(EKeys::Two)) { SelectShape(EClayShape::Bar); }
	if (WasInputKeyJustPressed(EKeys::Three)) { SelectShape(EClayShape::Triangle); }
	if (WasInputKeyJustPressed(EKeys::E))
	{
		SelectShape((EClayShape)(((int32)Selected + 1) % (int32)EClayShape::Count));
	}
	if (WasInputKeyJustPressed(EKeys::R))
	{
		RangeHintTimer = 1.5f;
	}
	RangeHintTimer = FMath::Max(0.f, RangeHintTimer - DeltaTime);

	// ---- 鼠标 ----
	FVector2D Mouse;
	const bool bHasMouse = GetMouseWorld(Mouse);

	AClayPiece* Hovered = nullptr;
	if (!bPlacing && bHasMouse)
	{
		AClayPiece* Under = GM->FindPieceAt(Mouse);
		if (Under && !Under->IsRecalling() && ClayPawn->InRange(Under->GetPos2D()))
		{
			Hovered = Under;
		}
	}
	UpdateHighlights(ClayPawn, Hovered);

	if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && bHasMouse)
	{
		if (Hovered)
		{
			// 回收：支撑 / 重量立即消失
			Hovered->BeginRecall(ClayPawn);
			GM->RefreshStuckPieces();
		}
		else if (GM->FindPieceAt(Mouse))
		{
			GM->ShowMessage(TEXT("太远了，回收不到"), 1.2f);
		}
		else if (ClayPawn->CanSplit())
		{
			bPlacing = true;
			if (Preview)
			{
				Preview->SetShape(Selected);
				Preview->Show(true);
			}
		}
		else
		{
			GM->ShowMessage(TEXT("身体只剩一块，不能再分裂了"), 1.5f);
		}
	}

	if (bPlacing && Preview)
	{
		if (WasInputKeyJustPressed(EKeys::RightMouseButton))
		{
			bPlacing = false;
			Preview->Show(false);
		}
		else
		{
			if (Selected != EClayShape::Block)
			{
				if (WasInputKeyJustPressed(EKeys::MouseScrollUp)) { Angles[(int32)Selected] += T.RotateStep; }
				if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) { Angles[(int32)Selected] -= T.RotateStep; }
			}
			const float Angle = Angles[(int32)Selected];

			// 鼠标只能在分裂范围内，超出后停在边缘
			const FVector2D Center = ClayPawn->GetCenter2D();
			FVector2D Target = bHasMouse ? Mouse : Center;
			const FVector2D Delta = Target - Center;
			if (Delta.Size() > T.PlaceRange)
			{
				Target = Center + Delta.GetSafeNormal() * T.PlaceRange;
			}
			Target.X = FMath::Clamp(Target.X, 10.0, T.LevelWidth - 10.0);
			Target.Y = FMath::Clamp(Target.Y, 10.0, T.LevelHeight - 10.0);

			const AClayPiece::FPlacementTest Test = Preview->Evaluate(Target, Angle, {});

			if (WasInputKeyJustReleased(EKeys::LeftMouseButton) || !IsInputKeyDown(EKeys::LeftMouseButton))
			{
				bPlacing = false;
				Preview->Show(false);
				if (Test.bBlocked)
				{
					GM->ShowMessage(TEXT("这里放不下"), 1.2f);
				}
				else if (ClayPawn->CanSplit())
				{
					FActorSpawnParameters Params;
					Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Target), Clay2D::AngleToRot(Angle), Params);
					if (Piece)
					{
						Piece->Init(Selected, Angle, Test.bSticky, false);
						GM->RegisterPiece(Piece);
						ClayPawn->OnPiecePlaced(Piece);
					}
				}
			}
		}
	}

	ClayPawn->SetRangeVisible(bPlacing || RangeHintTimer > 0.f, bPlacing ? 0.9f : FMath::Min(1.f, RangeHintTimer * 2.f));
}
