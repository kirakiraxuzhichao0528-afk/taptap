#include "Greybox/ClayPlayerController.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/GreyboxActors.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Greybox/ClayAudio.h"

namespace
{
	/** Content/Art/ClayMorph.json（Tools/prepare_morph.py 生成）：每种形状的变形动画 */
	struct FMorphInfo
	{
		FString Key;
		int32 Frames = 0;
		FVector2D Cell = FVector2D::ZeroVector;   // 每格像素
		FVector2D FinalSize = FVector2D::ZeroVector; // 最后一帧的宽高（长条：X = 长度）
		FVector2D FinalCenter = FVector2D::ZeroVector; // 最后一帧形状中心（格子中心为原点、Y 向上）
		FVector2D FirstCenter = FVector2D::ZeroVector; // 第一帧形状中心
		float Angle = 0.f;                         // 长条主轴的角度
	};

	bool ReadMorph(const FJsonObject& S, FMorphInfo& Info)
	{
		const TSharedPtr<FJsonObject>* Final = nullptr;
		if (!S.TryGetObjectField(TEXT("final"), Final))
		{
			return false;
		}
		Info.Key = S.GetStringField(TEXT("key"));
		Info.Frames = (int32)S.GetNumberField(TEXT("frames"));
		const TArray<TSharedPtr<FJsonValue>>& Cell = S.GetArrayField(TEXT("cell"));
		Info.Cell = FVector2D(Cell[0]->AsNumber(), Cell[1]->AsNumber());
		double Len = 0.0;
		if ((*Final)->TryGetNumberField(TEXT("len"), Len))
		{
			Info.FinalSize = FVector2D(Len, 0.0);
		}
		else
		{
			Info.FinalSize = FVector2D((*Final)->GetNumberField(TEXT("w")), (*Final)->GetNumberField(TEXT("h")));
		}
		Info.FinalCenter = FVector2D((*Final)->GetNumberField(TEXT("cx")), (*Final)->GetNumberField(TEXT("cy")));
		const TSharedPtr<FJsonObject>* First = nullptr;
		if (S.TryGetObjectField(TEXT("first"), First))
		{
			Info.FirstCenter = FVector2D((*First)->GetNumberField(TEXT("cx")), (*First)->GetNumberField(TEXT("cy")));
		}
		Info.Angle = (float)S.GetNumberField(TEXT("angle"));
		return true;
	}

	struct FMorphLayout
	{
		float Fps = 24.f;
		TMap<EClayShape, FMorphInfo> Shapes;
		/** 形状之间的变形（方块变三角 / 长条），键 = 从 * 16 + 到 */
		TMap<int32, FMorphInfo> Transitions;

		static const FMorphLayout& Get()
		{
			static FMorphLayout Layout;
			static bool bLoaded = false;
			if (!bLoaded)
			{
				bLoaded = true;
				FString Text;
				TSharedPtr<FJsonObject> Root;
				const TSharedPtr<FJsonObject>* Shapes = nullptr;
				if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Art/ClayMorph.json")))
					&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid()
					&& Root->TryGetObjectField(TEXT("shapes"), Shapes))
				{
					Layout.Fps = (float)Root->GetNumberField(TEXT("fps"));
					const TPair<const TCHAR*, EClayShape> Names[] = { { TEXT("Block"), EClayShape::Block }, { TEXT("Bar"), EClayShape::Bar }, { TEXT("Triangle"), EClayShape::Triangle } };
					for (const TPair<const TCHAR*, EClayShape>& N : Names)
					{
						const TSharedPtr<FJsonObject>* S = nullptr;
						FMorphInfo Info;
						if ((*Shapes)->TryGetObjectField(N.Key, S) && ReadMorph(**S, Info))
						{
							Layout.Shapes.Add(N.Value, Info);
						}
					}
					// "transitions"：键 "Block>Triangle"
					const TSharedPtr<FJsonObject>* Trans = nullptr;
					if (Root->TryGetObjectField(TEXT("transitions"), Trans))
					{
						for (const TPair<const TCHAR*, EClayShape>& A : Names)
						{
							for (const TPair<const TCHAR*, EClayShape>& B : Names)
							{
								const TSharedPtr<FJsonObject>* S = nullptr;
								FMorphInfo Info;
								if ((*Trans)->TryGetObjectField(FString::Printf(TEXT("%s>%s"), A.Key, B.Key), S) && ReadMorph(**S, Info))
								{
									Layout.Transitions.Add((int32)A.Value * 16 + (int32)B.Value, Info);
								}
							}
						}
					}
				}
			}
			return Layout;
		}
	};

	/**
	 * 搭桥吸附（决策 T24）：长条预览靠近两块平台之间的缺口时，吸到左平台的右上角和右平台的左上角上，
	 * 长条上表面正好穿过这两个角（和平台面齐平，套圈能滚过去）。成功时改写 Pos / Angle，Pair 返回这两块平台
	 */
	bool SnapBarBridge(const UWorld* World, FVector2D& Pos, float& Angle, TArray<const AActor*>& Pair)
	{
		const FVector2D Size = GreyArt::ClaySize(EClayShape::Bar);
		const float Len = (float)Size.X, Thick = (float)Size.Y;
		const float MinRest = 5.f;      // 每头至少搭在平台上这么长（音乐关03 的长条桥按长条刚好够长设计，每头只剩 6）
		const float SnapRadius = 90.f;  // 预览中心离吸附位置这么近才吸
		const float MaxSlope = 40.f;

		struct FTop { FVector2D Left, Right; const AActor* Owner; };
		TArray<FTop> Tops;
		for (TActorIterator<ASolidBlock> It(World); It; ++It)
		{
			const UBoxComponent* B = It->Box;
			if (!B || !B->IsCollisionEnabled() || FMath::Abs(B->GetComponentRotation().Pitch) > 1.0)
			{
				continue;
			}
			const FBox Bounds = B->Bounds.GetBox();
			Tops.Add({ FVector2D(Bounds.Min.X, Bounds.Max.Z), FVector2D(Bounds.Max.X, Bounds.Max.Z), *It });
		}

		float BestDist = SnapRadius;
		bool bFound = false;
		for (const FTop& L : Tops)
		{
			for (const FTop& R : Tops)
			{
				if (L.Owner == R.Owner)
				{
					continue;
				}
				const FVector2D A = L.Right, Bc = R.Left;
				const FVector2D Span = Bc - A;
				if (Span.X < 20.0 || Span.Size() > Len - 2.f * MinRest)
				{
					continue;
				}
				const float Slope = FMath::RadiansToDegrees(FMath::Atan2((float)Span.Y, (float)Span.X));
				if (FMath::Abs(Slope) > MaxSlope)
				{
					continue;
				}
				const FVector2D Normal = Clay2D::Rotate(FVector2D(0.0, 1.0), Slope);
				const FVector2D Center = (A + Bc) * 0.5 - Normal * (Thick * 0.5f);
				const float Dist = (float)FVector2D::Distance(Center, Pos);
				if (Dist < BestDist)
				{
					BestDist = Dist;
					Pos = Center;
					Angle = Slope;
					Pair = { L.Owner, R.Owner };
					bFound = true;
				}
			}
		}
		return bFound;
	}
}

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
	Morph = CreateDefaultSubobject<UFlatSpriteComponent>(TEXT("Morph"));
	Morph->SetupAttachment(Probe);
	Morph->SetVisibility(false);
	PrimaryActorTick.bCanEverTick = true;
}

void AClayPreview::StartMorph(EClayShape From)
{
	// 从方块换到三角 / 长条：有「方块变X」就播它，否则播「球变X」
	const FMorphLayout& Layout = FMorphLayout::Get();
	const FMorphInfo* Info = From != EClayShape::Count ? Layout.Transitions.Find((int32)From * 16 + (int32)Shape) : nullptr;
	const bool bTransition = Info && GreyArt::HasManifestArt(this, Info->Key);
	if (!bTransition)
	{
		Info = Layout.Shapes.Find(Shape);
	}
	if (!Info || Info->Frames <= 0 || !GreyArt::HasManifestArt(this, Info->Key) || Info->FinalSize.X <= 0.0)
	{
		StopMorph();
		return;
	}
	// 整段动画按「最后一帧 = 碰撞体大小」缩放；方块、三角按宽度，长条按长度
	const FVector2D Clay = GreyArt::ClaySize(Shape);
	const double Scale = Clay.X / Info->FinalSize.X;
	// 图的朝向 → 碰撞体朝向：三角的图尖朝上（碰撞尖朝下），长条的图是斜的
	const float Rot = Shape == EClayShape::Triangle ? 180.f : (Shape == EClayShape::Bar ? -Info->Angle : 0.f);
	Morph->SetArt(GreyArt::FromManifest(this, Info->Key, [this] { return GreyArt::ClayGhost(this, Shape); }), Info->Cell * Scale);
	Morph->SetRelativeRotation(Clay2D::AngleToRot(Rot));
	// 最后一帧的形状中心对准碰撞体中心
	const FVector2D Offset = Clay2D::Rotate(Info->FinalCenter * Scale, Rot);
	Morph->SetRelativeLocation(FVector(-Offset.X, 2.0, -Offset.Y));
	// 方块变长条：图里一开始是正的方块，整段转着过去，最后长条才放平（不然一开始的方块就是歪的）
	bMorphTurn = bTransition && Shape == EClayShape::Bar;
	if (bMorphTurn)
	{
		MorphRotFrom = 0.f;
		MorphRotTo = Rot;
		MorphOffsetFrom = Info->FirstCenter * Scale;
		MorphOffsetTo = Offset;
		Morph->SetRelativeRotation(FRotator::ZeroRotator);
		Morph->SetRelativeLocation(FVector(-MorphOffsetFrom.X, 2.0, -MorphOffsetFrom.Y));
	}
	Morph->SetLayer(ClayLayer::Preview);
	Morph->SetUVRect(FVector2D(0.0, 0.0), FVector2D(1.0 / Info->Frames, 1.0));
	Morph->SetOpacity(0.92f);
	MorphFrames = Info->Frames;
	MorphFps = FMath::Max(FMorphLayout::Get().Fps, 1.f);
	MorphTime = 0.f;
	Ghost->SetVisibility(false);
}

void AClayPreview::StopMorph()
{
	MorphTime = -1.f;
	Morph->SetVisibility(false);
	Ghost->SetVisibility(true);
}

void AClayPreview::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (MorphTime < 0.f || IsHidden())
	{
		return;
	}
	MorphTime += DeltaSeconds;
	const int32 Frame = FMath::FloorToInt(MorphTime * MorphFps);
	if (Frame >= MorphFrames)
	{
		StopMorph();
		return;
	}
	Morph->SetUVRect(FVector2D((double)Frame / MorphFrames, 0.0), FVector2D((double)(Frame + 1) / MorphFrames, 1.0));
	if (bMorphTurn)
	{
		const float A = FMath::SmoothStep(0.f, 1.f, MorphFrames > 1 ? (float)Frame / (MorphFrames - 1) : 1.f);
		Morph->SetRelativeRotation(Clay2D::AngleToRot(FMath::Lerp(MorphRotFrom, MorphRotTo, A)));
		const FVector2D Off = FMath::Lerp(MorphOffsetFrom, MorphOffsetTo, (double)A);
		Morph->SetRelativeLocation(FVector(-Off.X, 2.0, -Off.Y));
	}
}

void AClayPreview::SetShape(EClayShape NewShape)
{
	if (Shape == NewShape)
	{
		return;
	}
	// 预览正显示着时换形状，才从旧形状变过去；刚出现时从小球变
	const EClayShape From = IsHidden() ? EClayShape::Count : Shape;
	Shape = NewShape;
	AClayPiece::BuildConvex(Probe, Shape, 0.f);
	Ghost->SetArt(GreyArt::ClayGhost(this, Shape));
	Ghost->SetRelativeRotation(FRotator::ZeroRotator);
	AppliedArtKey.Reset();
	Ghost->SetLayer(ClayLayer::Preview);
	Arrow->SetArt(GreyArt::ArrowDown(this));
	Arrow->SetLayer(ClayLayer::Preview);
	StartMorph(From);
}

void AClayPreview::Show(bool bVisible)
{
	if (bVisible && IsHidden())
	{
		StartMorph();
	}
	SetActorHiddenInGame(!bVisible);
}

AClayPiece::FPlacementTest AClayPreview::Evaluate(const FVector2D& Pos, float Angle, const TArray<const AActor*>& Ignore, bool bSnapped)
{
	const FQuat Rot = Clay2D::AngleToRot(Angle).Quaternion();
	const FVector Loc = Clay2D::To3D(Pos);
	SetActorLocationAndRotation(Loc + FVector(0.0, 60.0, 0.0), Rot);

	TArray<const AActor*> AllIgnore = Ignore;
	AllIgnore.Add(this);
	AClayPiece::FPlacementTest Result = AClayPiece::TestPlacement(GetWorld(), Probe, Loc, Rot, AllIgnore);
	if (bSnapped && !Result.bBlocked)
	{
		// 吸附的长条两头嵌在平台边上（碰撞时忽略了那两块平台），算作贴住并粘住
		Result.bTouch = true;
		Result.bSticky = true;
	}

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
		// 美术图：方块正放；长条是竖着画的，转 90° 后与碰撞体一致；三角尖朝上，转 180° 与碰撞体（尖朝下）一致。尺寸拉到碰撞体大小
		FVector2D Size = GreyArt::ClaySize(Shape);
		float Rot = 0.f;
		if (Shape == EClayShape::Bar) { Size = FVector2D(Size.Y, Size.X); Rot = 90.f; }
		if (Shape == EClayShape::Triangle) { Rot = 180.f; }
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

bool AClayPlayerController::DebugSnapBar(const UWorld* World, FVector2D& Pos, float& Angle)
{
	TArray<const AActor*> Pair;
	return SnapBarBridge(World, Pos, Angle, Pair);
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

// ---- 暂停目录（系统设置 / 重启游戏 / 关机）、确认框、系统设置（决策 U12、U13） ----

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
	if (bOpen != IsPaused())
	{
		ClayAudio::Play(this, bOpen ? TEXT("UI.PauseOpen") : TEXT("UI.PauseClose"));
	}
	PauseMenu.SetPage(bOpen ? EMenuPage::Menu : EMenuPage::Closed, 0);
	SetPause(bOpen);
}

FGreyboxPauseMenu::FHooks AClayPlayerController::MenuHooks()
{
	FGreyboxPauseMenu::FHooks H;
	H.SetOpen = [this](bool bOpen) { SetMenuOpen(bOpen); };
	H.Restart = [this]() { if (AClayGameMode* GM = AClayGameMode::Get(this)) { GM->ResetLevel(); } };
	H.Quit = [this]() { if (AClayGameMode* GM = AClayGameMode::Get(this)) { GM->ReturnToBedroom(); } };
	H.DisplayChanged = [this]() { if (AClayGameMode* GM = AClayGameMode::Get(this)) { GM->ApplyDisplaySettings(); } };
	return H;
}

bool AClayPlayerController::MouseIn(const FName& Name, FVector2D* OutMouse) const
{
	return PauseMenu.MouseIn(*this, Name, OutMouse);
}

bool AClayPlayerController::ClickedMenuButton() const
{
	return PauseMenu.ClickedMenuButton(*this);
}

void AClayPlayerController::TickComplete()
{
	// 通关：完成界面上点「确认」（或回车 / 空格）→ 返回卧室（决策 U16）
	ExitSplit();
	if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(GetPawn()))
	{
		ClayPawn->MoveInput(0.f);
	}
	const bool bOk = (WasInputKeyJustPressed(EKeys::LeftMouseButton) && MouseIn(TEXT("completeOk")))
		|| WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::SpaceBar);
	if (bOk)
	{
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->ReturnToBedroom();
		}
	}
}

// ---- 分裂 ----

void AClayPlayerController::EnterSplit(AClayPlayer* ClayPawn)
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!ClayPawn->CanSplit())
	{
		ClayAudio::Play(this, TEXT("Clay.CantSplit"));
		if (GM) { GM->ShowMessage(TEXT("已经是最小形态，不能再分裂了"), 1.5f); }
		return;
	}
	if (ClayPawn->IsTransforming())
	{
		return; // 转换动画期间不能连续分裂
	}
	Mode = EMode::Split;
	ClayAudio::Play(this, TEXT("Clay.EnterSplit"));
	if (Wheel)
	{
		Wheel->Show(true);
	}
	if (GM)
	{
		GM->NoteTutorialEvent(AClayGameMode::ETutorialEvent::EnterSplit);
		GM->NoteTutorialShape(GetSelectedShape());
	}
}

void AClayPlayerController::CancelSplit()
{
	ClayAudio::Play(this, TEXT("Clay.CancelSplit"));
	ExitSplit();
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

	// 引导弹窗期间只能做弹窗要求的操作（决策 T31）
	auto Allows = [GM](uint32 Bits) { return !GM || GM->Allows(Bits); };
	// 右键：沿轮盘切换 长条 → 方块 → 三角 → × → 长条
	if (WasInputKeyJustPressed(EKeys::RightMouseButton) && Allows(AClayGameMode::AllowShape))
	{
		WheelSlot = (WheelSlot + 1) % AClaySplitWheel::NumSlots;
		ClayAudio::Play(this, TEXT("Clay.SwitchShape"));
		if (GM) { GM->NoteTutorialShape(GetSelectedShape()); }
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
	const bool bScroll = WasInputKeyJustPressed(EKeys::MouseScrollUp) || WasInputKeyJustPressed(EKeys::MouseScrollDown);
	if (Shape == EClayShape::Bar || Shape == EClayShape::Triangle)
	{
		if (Allows(AClayGameMode::AllowRotate) && bScroll)
		{
			Angles[(int32)Shape] += WasInputKeyJustPressed(EKeys::MouseScrollUp) ? T.RotateStep : -T.RotateStep;
			if (GM) { GM->NoteTutorialEvent(AClayGameMode::ETutorialEvent::Rotate); }
		}
	}
	else if (bScroll && Shape == EClayShape::Block && GM)
	{
		// 方块转不了：告诉玩家换形状（引导「旋转」那句选着方块时会卡住）
		GM->ShowMessage(TEXT("方块转不了：右键换成长条或三角形"), 1.6f);
	}

	if (Mode == EMode::Split && WasInputKeyJustPressed(EKeys::LeftMouseButton) && Allows(AClayGameMode::AllowDrag))
	{
		if (Shape == EClayShape::Count)
		{
			CancelSplit(); // 选中 × 时点击 = 取消
			return;
		}
		Mode = EMode::Dragging;
		if (Preview)
		{
			Preview->SetShape(Shape);
			Preview->Show(true);
			ClayAudio::Play(this, TEXT("Clay.Preview"));
		}
		if (GM) { GM->NoteTutorialEvent(AClayGameMode::ETutorialEvent::StartDrag); }
	}

	if (Mode != EMode::Dragging || !Preview)
	{
		return;
	}
	const bool bReleased = WasInputKeyJustReleased(EKeys::LeftMouseButton) || !IsInputKeyDown(EKeys::LeftMouseButton);
	if (bReleased && !Allows(AClayGameMode::AllowPlace) && Shape != EClayShape::Count)
	{
		// 不让放的时候（引导「旋转」那句）松开鼠标：不放下，退回轮盘（虚影和放置提示一起收起），提示先转一转（决策 T31）
		if (GM)
		{
			GM->ShowMessage(Shape == EClayShape::Block ? TEXT("方块转不了：右键换成长条或三角形，再滚动滚轮") : TEXT("先滚动鼠标滚轮把它转一转，再放下"), 2.f);
		}
		Mode = EMode::Split;
		Preview->Show(false);
		return;
	}
	if (Shape == EClayShape::Count)
	{
		if (bReleased)
		{
			CancelSplit();
		}
		return;
	}

	// 预览只能在分裂范围内移动，超出后停在边缘
	float Angle = Angles[(int32)Shape];
	const FVector2D Center = ClayPawn->GetCenter2D();
	FVector2D Target = bHasMouse ? Mouse : Center;
	const FVector2D Delta = Target - Center;
	if (Delta.Size() > T.PlaceRange)
	{
		Target = Center + Delta.GetSafeNormal() * T.PlaceRange;
	}
	Target.X = FMath::Clamp(Target.X, 10.0, T.LevelLength - 10.0);
	Target.Y = FMath::Clamp(Target.Y, 10.0, T.LevelHeight - 10.0);
	// 长条靠近两块平台之间的缺口：吸到两边的边角上（决策 T24）
	TArray<const AActor*> SnapPair;
	const bool bSnapped = Shape == EClayShape::Bar && SnapBarBridge(GetWorld(), Target, Angle, SnapPair);
	const AClayPiece::FPlacementTest Test = Preview->Evaluate(Target, Angle, SnapPair, bSnapped);

	if (!bReleased)
	{
		return;
	}
	if (Test.bBlocked)
	{
		// 放不下：回到轮盘状态，可以重新拖
		ClayAudio::Play(this, TEXT("Clay.CantPlace"));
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
			ClayAudio::Play(this, Shape == EClayShape::Block ? TEXT("Clay.MakeBlock") : Shape == EClayShape::Bar ? TEXT("Clay.MakeBar") : TEXT("Clay.MakeTriangle"));
			if (GM)
			{
				GM->RegisterPiece(Piece);
				GM->NoteTutorialEvent(AClayGameMode::ETutorialEvent::Place);
				if (Shape == EClayShape::Block) { GM->NoteTutorialEvent(AClayGameMode::ETutorialEvent::PlaceBlock); }
			}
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

void AClayPlayerController::DebugSetMenuPage(EMenuPage Page, int32 Index)
{
	if (!IsMenuOpen())
	{
		SetMenuOpen(true);
	}
	PauseMenu.SetPage(Page, Index);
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

	if (IsMenuOpen())
	{
		PauseMenu.Tick(*this, MenuHooks());
		return;
	}
	if (GM->bComplete)
	{
		TickComplete();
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
	if (WasInputKeyJustPressed(EKeys::F2))
	{
		ExitSplit();
		GM->SwitchLevel();
		return;
	}
	if (WasInputKeyJustPressed(EKeys::F1))
	{
		GM->bShowLabels = !GM->bShowLabels;
	}
	// ---- 引导关：剧情 / 转场时不能操作角色；点鼠标翻剧情、翻旁白（决策 F6、F7） ----
	const bool bClick = WasInputKeyJustPressed(EKeys::LeftMouseButton) && !ClickedMenuButton();
	if (GM->IsInputBlocked())
	{
		ExitSplit();
		ClayPawn->MoveInput(0.f);
		if (bClick || WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::SpaceBar))
		{
			GM->OnUIClick();
		}
		return;
	}
	if (bClick && Mode == EMode::Normal)
	{
		GM->OnUIClick();
	}
	if (WasInputKeyJustPressed(EKeys::F9))
	{
		if (UGreyboxArtSubsystem* Art = UGreyboxArtSubsystem::Get(this))
		{
			const int32 Count = Art->ExportAll(FPaths::ProjectSavedDir() / TEXT("GreyboxArt"));
			GM->ShowMessage(FString::Printf(TEXT("已导出 %d 张素材到 Saved/GreyboxArt"), Count), 3.f);
		}
	}
	// ---- 移动 ----
	// 引导弹窗期间只能做弹窗要求的操作（决策 T31）
	const float Axis = !GM->Allows(AClayGameMode::AllowMove) ? 0.f : ((IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right)) ? 1.f : 0.f)
		- ((IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left)) ? 1.f : 0.f);
	ClayPawn->MoveInput(Axis);
	ClayPawn->SetGrabHeld(GM->Allows(AClayGameMode::AllowJump) && IsInputKeyDown(EKeys::SpaceBar));
	if (GM->Allows(AClayGameMode::AllowJump) && (WasInputKeyJustPressed(EKeys::SpaceBar) || WasInputKeyJustPressed(EKeys::W) || WasInputKeyJustPressed(EKeys::Up)))
	{
		ClayPawn->JumpInput();
	}
	if (WasInputKeyJustPressed(EKeys::R))
	{
		RangeHintTimer = 1.5f;
	}
	// 交互：E 和回车都行（提示图是「E Enter」，决策 T27）
	if (GM->Allows(AClayGameMode::AllowInteract) && (WasInputKeyJustPressed(EKeys::E) || WasInputKeyJustPressed(EKeys::Enter)))
	{
		GM->Interact();
	}
	RangeHintTimer = FMath::Max(0.f, RangeHintTimer - DeltaTime);

	// ---- Shift：进入 / 退出分裂 ----
	if (GM->Allows(AClayGameMode::AllowSplit) && (WasInputKeyJustPressed(EKeys::LeftShift) || WasInputKeyJustPressed(EKeys::RightShift)))
	{
		if (Mode == EMode::Normal)
		{
			EnterSplit(ClayPawn);
		}
		else
		{
			CancelSplit();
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
		if (WasInputKeyJustPressed(EKeys::LeftMouseButton) && GM->Allows(AClayGameMode::AllowRecall))
		{
			if (Hovered)
			{
				// 回收：支撑 / 重量立即消失
				Hovered->BeginRecall(ClayPawn);
				GM->RefreshStuckPieces();
				GM->NoteTutorialEvent(AClayGameMode::ETutorialEvent::Recall);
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
