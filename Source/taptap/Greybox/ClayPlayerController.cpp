#include "Greybox/ClayPlayerController.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "ProceduralMeshComponent.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"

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
	Ghost->SetRelativeRotation(FRotator::ZeroRotator);
	AppliedArtKey.Reset();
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
	if (!ApplyArt())
	{
		switch (State)
		{
		case EState::Green: Ghost->SetTint(FLinearColor(0.35f, 0.95f, 0.45f, 0.95f)); break;
		case EState::Yellow: Ghost->SetTint(FLinearColor(1.f, 0.85f, 0.2f, 0.95f)); break;
		default: Ghost->SetTint(FLinearColor(1.f, 0.3f, 0.3f, 0.85f)); break;
		}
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
	if (!GreyArt::HasManifestArt(this, TEXT("UI.Preview.Arrow")))
	{
		Arrow->SetTint(FLinearColor(1.f, 0.85f, 0.2f, 0.95f));
	}
	Arrow->SetVisibility(State == EState::Yellow);
	return Result;
}

bool AClayPreview::ApplyArt()
{
	const TCHAR* ShapeName = Shape == EClayShape::Bar ? TEXT("Bar") : (Shape == EClayShape::Triangle ? TEXT("Triangle") : TEXT("Block"));
	const FString Key = FString::Printf(TEXT("UI.Preview.%s.%s"), State == EState::Green ? TEXT("Green") : TEXT("Yellow"), ShapeName);
	if (!GreyArt::HasManifestArt(this, Key))
	{
		return false;
	}
	if (Key != AppliedArtKey)
	{
		// 美术图：方块正放；长条是竖着画的，转 90° 后拉到碰撞体尺寸；三角尖朝上，转 180° 与碰撞体（尖朝下）一致
		FVector2D Size(60.0, 60.0);
		float Rot = 0.f;
		if (Shape == EClayShape::Bar) { Size = FVector2D(24.0, 180.0); Rot = 90.f; }
		if (Shape == EClayShape::Triangle) { Size = FVector2D(80.0, 80.0); Rot = 180.f; }
		Ghost->SetArt(GreyArt::FromManifest(this, Key, [this] { return GreyArt::ClayGhost(this, Shape); }), Size);
		Ghost->SetRelativeRotation(Clay2D::AngleToRot(Rot));
		AppliedArtKey = Key;
		if (GreyArt::HasManifestArt(this, TEXT("UI.Preview.Arrow")))
		{
			Arrow->SetArt(GreyArt::FromManifest(this, TEXT("UI.Preview.Arrow"), [this] { return GreyArt::ArrowDown(this); }), FVector2D(40.0, 44.0));
		}
	}
	Ghost->SetTint(State == EState::Red ? FLinearColor(1.f, 0.42f, 0.42f, 0.9f) : FLinearColor(1.f, 1.f, 1.f, 0.92f));
	return true;
}

// ============================================================================
// AClaySplitWheel
// ============================================================================

namespace
{
	// 4 格从左上到右下排成一段弧：长条 / 方块 / 三角 / ×
	const float SlotAngles[AClaySplitWheel::NumSlots] = { 145.f, 105.f, 65.f, 25.f };
	constexpr float WheelIconRadius = 98.f;
}

AClaySplitWheel::AClaySplitWheel()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

EClayShape AClaySplitWheel::SlotShape(int32 Slot)
{
	switch (Slot)
	{
	case 0: return EClayShape::Bar;
	case 1: return EClayShape::Block;
	case 2: return EClayShape::Triangle;
	default: return EClayShape::Count;
	}
}

int32 AClaySplitWheel::ShapeSlot(EClayShape Shape)
{
	switch (Shape)
	{
	case EClayShape::Bar: return 0;
	case EClayShape::Block: return 1;
	case EClayShape::Triangle: return 2;
	default: return CancelSlot;
	}
}

void AClaySplitWheel::BeginPlay()
{
	Super::BeginPlay();

	// 美术图模式：UILayout.json 里有每格相对弧圆心的位置，且切图已导入
	const FClayUILayout& L = FClayUILayout::Get();
	static const TCHAR* SlotNames[NumSlots] = { TEXT("Bar"), TEXT("Block"), TEXT("Triangle"), TEXT("Cancel") };
	bArtMode = L.Wheel.Num() == NumSlots && GreyArt::HasManifestArt(this, TEXT("UI.Wheel.Normal.Bar"));
	if (bArtMode)
	{
		const float Scale = FClayTuning::Get().WheelScale;
		for (int32 i = 0; i < NumSlots; ++i)
		{
			for (int32 State = 0; State < 2; ++State)
			{
				const FVector4f R = State == 0 ? L.Wheel[i].Normal : L.Wheel[i].Selected; // dx, dy, w, h（y 向下）
				const FString Key = FString::Printf(TEXT("UI.Wheel.%s.%s"), State == 0 ? TEXT("Normal") : TEXT("Selected"), SlotNames[i]);
				UFlatSpriteComponent* S = NewObject<UFlatSpriteComponent>(this);
				S->SetupAttachment(RootComponent);
				S->RegisterComponent();
				AddInstanceComponent(S);
				S->SetArt(GreyArt::FromManifest(this, Key, [this] { return GreyArt::WheelCell(this); }), FVector2D(R.Z, R.W) * Scale);
				S->SetRelativeLocation(FVector((R.X + R.Z * 0.5f) * Scale, 5.0 + State, -(R.Y + R.W * 0.5f) * Scale));
				S->SetLayer(ClayLayer::Fx + 2 + State);
				(State == 0 ? ArtNormal : ArtSelected).Add(S);
			}
		}
		Show(false);
		return;
	}

	const FGreyArt CellArt = GreyArt::WheelCell(this);
	for (int32 i = 0; i < NumSlots; ++i)
	{
		UFlatSpriteComponent* Cell = NewObject<UFlatSpriteComponent>(this);
		Cell->SetupAttachment(RootComponent);
		Cell->RegisterComponent();
		AddInstanceComponent(Cell);
		Cell->SetArt(CellArt);
		Cell->SetRelativeRotation(Clay2D::AngleToRot(SlotAngles[i] - 90.f));
		Cell->SetLayer(ClayLayer::Fx + 2);
		Cells.Add(Cell);

		UFlatSpriteComponent* Icon = NewObject<UFlatSpriteComponent>(this);
		Icon->SetupAttachment(RootComponent);
		Icon->RegisterComponent();
		AddInstanceComponent(Icon);
		const FVector2D Pos = Clay2D::Rotate(FVector2D(WheelIconRadius, 0.0), SlotAngles[i]);
		Icon->SetRelativeLocation(FVector(Pos.X, 5.0, Pos.Y));
		switch (SlotShape(i))
		{
		case EClayShape::Bar:
			Icon->SetArt(GreyArt::Clay(this, EClayShape::Bar), FVector2D(46.0, 8.0));
			Icon->SetRelativeRotation(Clay2D::AngleToRot(55.f));
			break;
		case EClayShape::Block:
			Icon->SetArt(GreyArt::Clay(this, EClayShape::Block), FVector2D(28.0, 28.0));
			break;
		case EClayShape::Triangle:
			Icon->SetArt(GreyArt::Clay(this, EClayShape::Triangle), FVector2D(30.0, 30.0));
			Icon->SetRelativeRotation(Clay2D::AngleToRot(180.f)); // 尖朝上，便于辨认
			break;
		default:
			Icon->SetArt(GreyArt::IconCancel(this), FVector2D(26.0, 26.0));
			break;
		}
		Icon->SetLayer(ClayLayer::Fx + 3);
		Icons.Add(Icon);
	}
	Show(false);
}

void AClaySplitWheel::Show(bool bInVisible)
{
	bVisible = bInVisible;
	if (!bVisible)
	{
		Appear = 0.f;
	}
	SetActorHiddenInGame(!bVisible);
}

void AClaySplitWheel::UpdateWheel(const FVector2D& Center, int32 Selected, float DeltaSeconds)
{
	if (!bVisible)
	{
		return;
	}
	Appear = FMath::Min(1.f, Appear + DeltaSeconds * 8.f);
	const float Ease = 1.f - FMath::Square(1.f - Appear);
	SetActorLocation(FVector(Center.X, 90.0, Center.Y));
	SetActorScale3D(FVector(0.6f + 0.4f * Ease));
	if (bArtMode)
	{
		for (int32 i = 0; i < ArtNormal.Num(); ++i)
		{
			const bool bSel = i == Selected;
			ArtNormal[i]->SetOpacity(bSel ? 0.f : Ease);
			ArtSelected[i]->SetOpacity(bSel ? Ease : 0.f);
		}
		return;
	}
	for (int32 i = 0; i < Cells.Num(); ++i)
	{
		const bool bSel = i == Selected;
		Cells[i]->SetTint(bSel ? FLinearColor(0.55f, 0.82f, 0.35f, Ease) : FLinearColor(1.f, 1.f, 1.f, 0.8f * Ease));
		Icons[i]->SetOpacity(Ease);
	}
}

// ============================================================================
// AClayPlayerController
// ============================================================================

AClayPlayerController::AClayPlayerController()
{
	bShowMouseCursor = true;
	bAutoManageActiveCameraTarget = false;
	bShouldPerformFullTickWhenPaused = true; // 暂停时菜单仍要响应输入
	DefaultMouseCursor = EMouseCursor::Crosshairs;
}

void AClayPlayerController::BeginPlay()
{
	Super::BeginPlay();
	FInputModeGameAndUI InputMode;
	InputMode.SetHideCursorDuringCapture(false);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Preview = GetWorld()->SpawnActor<AClayPreview>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Preview)
	{
		Preview->SetShape(GetSelectedShape());
		Preview->Show(false);
	}
	Wheel = GetWorld()->SpawnActor<AClaySplitWheel>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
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

const TCHAR* AClayPlayerController::MenuItemName(int32 Index)
{
	static const TCHAR* Names[NumMenuItems] = { TEXT("继续"), TEXT("重新开始"), TEXT("返回卧室"), TEXT("设置"), TEXT("退出") };
	return Names[FMath::Clamp(Index, 0, NumMenuItems - 1)];
}

// ---- 暂停菜单 ----

void AClayPlayerController::SetMenuOpen(bool bOpen)
{
	if (bOpen && Mode != EMode::Normal)
	{
		ExitSplit();
	}
	if (bOpen)
	{
		RangeHintTimer = 0.f;
		if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(GetPawn()))
		{
			ClayPawn->SetRangeVisible(false);
		}
	}
	bMenuOpen = bOpen;
	MenuIndex = 0;
	MenuNote.Reset();
	SetPause(bOpen);
}

void AClayPlayerController::ActivateMenuItem(int32 Index)
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	switch (Index)
	{
	case 0:
		SetMenuOpen(false);
		break;
	case 1:
		SetMenuOpen(false);
		if (GM)
		{
			GM->ResetLevel();
		}
		break;
	case 2:
		MenuNote = TEXT("3D 卧室还在制作中");
		MenuNoteUntil = FPlatformTime::Seconds() + 2.0;
		break;
	case 3:
		MenuNote = TEXT("设置界面还在制作中");
		MenuNoteUntil = FPlatformTime::Seconds() + 2.0;
		break;
	default:
		UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
		break;
	}
}

bool AClayPlayerController::ClickedMenuButton() const
{
	float MouseX = 0.f, MouseY = 0.f;
	return WasInputKeyJustPressed(EKeys::LeftMouseButton) && MenuButtonRect.bIsValid
		&& GetMousePosition(MouseX, MouseY) && MenuButtonRect.IsInside(FVector2D(MouseX, MouseY));
}

void AClayPlayerController::TickMenu(float DeltaTime)
{
	if (WasInputKeyJustPressed(EKeys::Escape) || ClickedMenuButton())
	{
		SetMenuOpen(false);
		return;
	}
	if (WasInputKeyJustPressed(EKeys::Up) || WasInputKeyJustPressed(EKeys::W))
	{
		MenuIndex = (MenuIndex + NumMenuItems - 1) % NumMenuItems;
	}
	if (WasInputKeyJustPressed(EKeys::Down) || WasInputKeyJustPressed(EKeys::S))
	{
		MenuIndex = (MenuIndex + 1) % NumMenuItems;
	}
	float MouseX, MouseY;
	if (GetMousePosition(MouseX, MouseY))
	{
		for (int32 i = 0; i < MenuRects.Num(); ++i)
		{
			if (MenuRects[i].IsInside(FVector2D(MouseX, MouseY)))
			{
				MenuIndex = i;
				if (WasInputKeyJustPressed(EKeys::LeftMouseButton))
				{
					ActivateMenuItem(i);
					return;
				}
			}
		}
	}
	if (WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::SpaceBar))
	{
		ActivateMenuItem(MenuIndex);
		return;
	}
	if (!MenuNote.IsEmpty() && FPlatformTime::Seconds() > MenuNoteUntil)
	{
		MenuNote.Reset();
	}
}

// ---- 分裂 ----

void AClayPlayerController::EnterSplit(AClayPlayer* ClayPawn)
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!ClayPawn->CanSplit())
	{
		if (GM) { GM->ShowMessage(TEXT("已经是最小形态，不能再分裂了"), 1.5f); }
		return;
	}
	if (ClayPawn->IsTransforming())
	{
		return; // 转换动画期间不能连续分裂
	}
	Mode = EMode::Split;
	if (Wheel)
	{
		Wheel->Show(true);
	}
}

void AClayPlayerController::ExitSplit()
{
	Mode = EMode::Normal;
	if (Wheel) { Wheel->Show(false); }
	if (Preview) { Preview->Show(false); }
}

void AClayPlayerController::TickSplit(AClayPlayer* ClayPawn, bool bHasMouse, const FVector2D& Mouse)
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	const FClayTuning& T = FClayTuning::Get();

	// 右键：沿轮盘切换 长条 → 方块 → 三角 → × → 长条
	if (WasInputKeyJustPressed(EKeys::RightMouseButton))
	{
		WheelSlot = (WheelSlot + 1) % AClaySplitWheel::NumSlots;
		if (Mode == EMode::Dragging && Preview)
		{
			const bool bCancel = WheelSlot == AClaySplitWheel::CancelSlot;
			Preview->Show(!bCancel);
			if (!bCancel)
			{
				Preview->SetShape(GetSelectedShape());
			}
		}
	}

	const EClayShape Shape = GetSelectedShape();
	if (Shape == EClayShape::Bar || Shape == EClayShape::Triangle)
	{
		if (WasInputKeyJustPressed(EKeys::MouseScrollUp)) { Angles[(int32)Shape] += T.RotateStep; }
		if (WasInputKeyJustPressed(EKeys::MouseScrollDown)) { Angles[(int32)Shape] -= T.RotateStep; }
	}

	if (Mode == EMode::Split && WasInputKeyJustPressed(EKeys::LeftMouseButton))
	{
		if (Shape == EClayShape::Count)
		{
			ExitSplit(); // 选中 × 时点击 = 取消
			return;
		}
		Mode = EMode::Dragging;
		if (Preview)
		{
			Preview->SetShape(Shape);
			Preview->Show(true);
		}
	}

	if (Mode != EMode::Dragging || !Preview)
	{
		return;
	}
	const bool bReleased = WasInputKeyJustReleased(EKeys::LeftMouseButton) || !IsInputKeyDown(EKeys::LeftMouseButton);
	if (Shape == EClayShape::Count)
	{
		if (bReleased)
		{
			ExitSplit();
		}
		return;
	}

	// 预览只能在分裂范围内移动，超出后停在边缘
	const float Angle = Angles[(int32)Shape];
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

	if (!bReleased)
	{
		return;
	}
	if (Test.bBlocked)
	{
		// 放不下：回到轮盘状态，可以重新拖
		if (GM) { GM->ShowMessage(TEXT("这里放不下"), 1.2f); }
		Mode = EMode::Split;
		Preview->Show(false);
		return;
	}
	if (ClayPawn->CanSplit() && !ClayPawn->IsTransforming())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Target), Clay2D::AngleToRot(Angle), Params))
		{
			Piece->Init(Shape, Angle, Test.bSticky, false);
			if (GM) { GM->RegisterPiece(Piece); }
			ClayPawn->OnPiecePlaced(Piece);
		}
	}
	ExitSplit(); // 放置后自动退出分裂状态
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
		int32 Highlight = 0;
		if (Piece == Hovered)
		{
			Highlight = 1;
		}
		else if (RangeHintTimer > 0.f && ClayPawn->InRange(Piece->GetPos2D()))
		{
			Highlight = 2;
		}
		Piece->SetHighlight(Highlight);
	}
}

void AClayPlayerController::DebugEnterSplit(int32 Slot)
{
	if (Slot < 0)
	{
		ExitSplit();
		return;
	}
	if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(GetPawn()))
	{
		WheelSlot = FMath::Clamp(Slot, 0, AClaySplitWheel::NumSlots - 1);
		EnterSplit(ClayPawn);
	}
}

void AClayPlayerController::DebugSetMenu(bool bOpen)
{
	SetMenuOpen(bOpen);
}

void AClayPlayerController::DebugShowPreview(const FVector2D& Pos, EClayShape Shape)
{
	if (Preview)
	{
		Preview->SetShape(Shape);
		Preview->Show(true);
		Preview->Evaluate(Pos, 0.f, {});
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

	if (bMenuOpen)
	{
		TickMenu(DeltaTime);
		return;
	}

	// ---- 系统键 / 顶部栏「菜单」按钮 ----
	if (WasInputKeyJustPressed(EKeys::Escape) || ClickedMenuButton())
	{
		SetMenuOpen(true);
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F5))
	{
		ExitSplit();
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
			const int32 Count = Art->ExportAll(FPaths::ProjectSavedDir() / TEXT("GreyboxArt"));
			GM->ShowMessage(FString::Printf(TEXT("已导出 %d 张素材到 Saved/GreyboxArt"), Count), 3.f);
		}
	}
	if (GM->bComplete)
	{
		ExitSplit();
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
	if (WasInputKeyJustPressed(EKeys::R))
	{
		RangeHintTimer = 1.5f;
	}
	RangeHintTimer = FMath::Max(0.f, RangeHintTimer - DeltaTime);

	// ---- Shift：进入 / 退出分裂 ----
	if (WasInputKeyJustPressed(EKeys::LeftShift) || WasInputKeyJustPressed(EKeys::RightShift))
	{
		if (Mode == EMode::Normal)
		{
			EnterSplit(ClayPawn);
		}
		else
		{
			ExitSplit();
		}
	}

	FVector2D Mouse;
	const bool bHasMouse = GetMouseWorld(Mouse);

	// ---- 普通状态：点击粘土回收 ----
	AClayPiece* Hovered = nullptr;
	if (Mode == EMode::Normal && bHasMouse)
	{
		AClayPiece* Under = GM->FindPieceAt(Mouse);
		if (Under && !Under->IsRecalling() && ClayPawn->InRange(Under->GetPos2D()))
		{
			Hovered = Under;
		}
		if (WasInputKeyJustPressed(EKeys::LeftMouseButton))
		{
			if (Hovered)
			{
				// 回收：支撑 / 重量立即消失
				Hovered->BeginRecall(ClayPawn);
				GM->RefreshStuckPieces();
			}
			else if (Under)
			{
				GM->ShowMessage(TEXT("太远了，回收不到"), 1.2f);
			}
		}
	}
	UpdateHighlights(ClayPawn, Hovered);

	if (Mode != EMode::Normal)
	{
		TickSplit(ClayPawn, bHasMouse, Mouse);
	}
	if (Wheel)
	{
		Wheel->UpdateWheel(ClayPawn->GetCenter2D(), WheelSlot, DeltaTime);
	}
	ClayPawn->SetRangeVisible(Mode != EMode::Normal || RangeHintTimer > 0.f, Mode != EMode::Normal ? 0.9f : FMath::Min(1.f, RangeHintTimer * 2.f));
}
