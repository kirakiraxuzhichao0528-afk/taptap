#include "Greybox/GreyboxActors.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/ClayUILayout.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"

const FName ClayTags::Solid(TEXT("Solid"));
const FName ClayTags::Sticky(TEXT("Sticky"));
const FName ClayTags::Support(TEXT("Support"));
const FName ClayTags::Soft(TEXT("Soft"));
const FName ClayTags::Player(TEXT("Player"));

// ============================================================================
// 碰撞工具
// ============================================================================

void ClayCollision::MakeSolid(UPrimitiveComponent* Comp, FName SupportTag)
{
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Comp->SetCollisionObjectType(ECC_WorldStatic);
	Comp->SetCollisionResponseToAllChannels(ECR_Block);
	Comp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCanEverAffectNavigation(false);
	Comp->ComponentTags.AddUnique(ClayTags::Solid);
	if (!SupportTag.IsNone())
	{
		Comp->ComponentTags.AddUnique(SupportTag);
	}
}

void ClayCollision::MakeTrigger(UPrimitiveComponent* Comp)
{
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Comp->SetCollisionObjectType(ECC_WorldDynamic);
	Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
	Comp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Comp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Overlap);
	Comp->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	Comp->SetCollisionResponseToChannel(RingChannel, ECR_Overlap);
	Comp->SetGenerateOverlapEvents(true);
	Comp->SetCanEverAffectNavigation(false);
}

void ClayCollision::LockToPlane(UPrimitiveComponent* Comp)
{
	FBodyInstance* BI = Comp->GetBodyInstance();
	if (BI)
	{
		BI->bLockTranslation = true;
		BI->bLockRotation = true;
		BI->SetDOFLock(EDOFMode::XZPlane);
	}
}

// ============================================================================
// AGreyboxActor
// ============================================================================

AGreyboxActor::AGreyboxActor()
{
	PrimaryActorTick.bCanEverTick = false;
}

USceneComponent* AGreyboxActor::CreateRoot()
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
	return Root;
}

void AGreyboxActor::Configure(const FJsonObject& Json)
{
	Json.TryGetStringField(TEXT("label"), Label);
}

double AGreyboxActor::Num(const FJsonObject& Json, const TCHAR* Key, double Default)
{
	double V;
	return Json.TryGetNumberField(Key, V) ? V : Default;
}

bool AGreyboxActor::Bool(const FJsonObject& Json, const TCHAR* Key, bool Default)
{
	bool V;
	return Json.TryGetBoolField(Key, V) ? V : Default;
}

UFlatSpriteComponent* AGreyboxActor::CreateSprite(FName Name, USceneComponent* Parent)
{
	UFlatSpriteComponent* S = CreateDefaultSubobject<UFlatSpriteComponent>(Name);
	S->SetupAttachment(Parent);
	return S;
}

UFlatSpriteComponent* AGreyboxActor::AddRuntimeSprite(USceneComponent* Parent)
{
	UFlatSpriteComponent* S = NewObject<UFlatSpriteComponent>(this);
	S->SetupAttachment(Parent);
	S->RegisterComponent();
	AddInstanceComponent(S);
	return S;
}

// ============================================================================
// ASolidBlock
// ============================================================================

ASolidBlock::ASolidBlock()
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	RootComponent = Box;
	ClayCollision::MakeSolid(Box, ClayTags::Sticky);
	Sprite = CreateSprite(TEXT("Sprite"), Box);
}

void ASolidBlock::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FVector2D Size(Num(Json, TEXT("w"), 200.0), Num(Json, TEXT("h"), 30.0));
	Setup(FVector2D(Num(Json, TEXT("x"), 0.0), Num(Json, TEXT("z"), 0.0)), Size * 0.5, true);
}

void ASolidBlock::Setup(const FVector2D& Center, const FVector2D& Extent, bool bPlatformArt)
{
	SetActorLocation(Clay2D::To3D(Center));
	Box->SetBoxExtent(FVector(Extent.X, 60.0, Extent.Y));
	if (bPlatformArt)
	{
		Sprite->SetArt(GreyArt::Platform(this, Extent.X * 2.f, Extent.Y * 2.f));
		Sprite->SetLayer(ClayLayer::Prop);
	}
	else
	{
		Sprite->SetVisibility(false);
	}
	LabelOffsetZ = -(Extent.Y + 18.f);
}

// ============================================================================
// ABackdrop
// ============================================================================

ABackdrop::ABackdrop()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Background = CreateSprite(TEXT("Background"), Root);
	GroundSprite = CreateSprite(TEXT("Ground"), Root);
	Frame = CreateSprite(TEXT("Frame"), Root);
	TopBar = CreateSprite(TEXT("TopBar"), Root);
}

void ABackdrop::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	Json.TryGetStringField(TEXT("background"), BackgroundKey);
	Json.TryGetStringField(TEXT("frame"), FrameKey);
}

void ABackdrop::BeginPlay()
{
	Super::BeginPlay();
	const FClayTuning& T = FClayTuning::Get();
	const FVector2D Center = T.ScreenCenter();

	// 背景：美术图是整张 1920x1080，对准画面中心；没有时用灰盒背景铺满可玩区
	if (GreyArt::HasManifestArt(this, BackgroundKey))
	{
		Background->SetArt(GreyArt::FromManifest(this, BackgroundKey, [this] { return GreyArt::Background(this); }));
		Background->SetRelativeLocation(FVector(Center.X, -400.0, Center.Y));
	}
	else
	{
		Background->SetArt(GreyArt::Background(this));
		Background->SetRelativeLocation(FVector(0.0, -400.0, 0.0));
	}
	Background->SetLayer(ClayLayer::Background);

	// 游戏机边框：盖在关卡最前面，中间镂空的部分就是可玩区
	Frame->SetArt(GreyArt::FromManifest(this, FrameKey, [this] { return GreyArt::ConsoleFrame(this); }));
	Frame->SetRelativeLocation(FVector(Center.X, 400.0, Center.Y));
	Frame->SetLayer(ClayLayer::Frame);

	// 顶部栏底板（UI 稿里属于「游戏机边框」图层组，在边框下面）；没有美术图时由 HUD 画灰盒底板
	const FBox2D BarRect = FClayUILayout::Get().TopBar;
	if (BarRect.bIsValid && GreyArt::HasManifestArt(this, TEXT("UI.TopBar")))
	{
		const FVector2D BarCenter = T.ScreenToLevel(BarRect.GetCenter().X, BarRect.GetCenter().Y);
		TopBar->SetArt(GreyArt::FromManifest(this, TEXT("UI.TopBar"), [this] { return GreyArt::ConsoleFrame(this); }), BarRect.GetSize());
		TopBar->SetRelativeLocation(FVector(BarCenter.X, 390.0, BarCenter.Y));
		TopBar->SetLayer(ClayLayer::Frame - 1);
	}
	else
	{
		TopBar->SetVisibility(false);
	}

	// 美术背景没有画海底地面，可玩区下边界就是地面（决策 L7）；只有灰盒背景时才画灰盒地面
	GroundSprite->SetArt(GreyArt::Ground(this));
	GroundSprite->SetLayer(ClayLayer::Ground);
	GroundSprite->SetRelativeLocation(FVector(0.0, -300.0, T.FloorZ));
	GroundSprite->SetVisibility(!GreyArt::HasManifestArt(this, BackgroundKey));

	FRandomStream Rng(42);
	const FGreyArt BubbleArt = GreyArt::Bubble(this);
	for (int32 i = 0; i < 16; ++i)
	{
		UFlatSpriteComponent* B = AddRuntimeSprite(RootComponent);
		const float Scale = Rng.FRandRange(0.5f, 1.3f);
		B->SetArt(BubbleArt, BubbleArt.Size * Scale);
		B->SetLayer(ClayLayer::BackProp);
		Bubbles.Add(B);
		BubbleState.Add(FVector4f(Rng.FRandRange(20.f, T.LevelWidth - 20.f), Rng.FRandRange(18.f, 40.f), Rng.FRandRange(0.f, 10.f), Rng.FRandRange(0.f, T.LevelHeight)));
	}
}

void ABackdrop::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FClayTuning& T = FClayTuning::Get();
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 i = 0; i < Bubbles.Num(); ++i)
	{
		FVector4f& S = BubbleState[i];
		S.W += S.Y * DeltaSeconds;
		if (S.W > T.LevelHeight - 10.f)
		{
			S.W = T.FloorZ;
		}
		const float X = S.X + 6.f * FMath::Sin(Now * 1.3f + S.Z);
		Bubbles[i]->SetRelativeLocation(FVector(X, -200.0, S.W));
	}
}

// ============================================================================
// APump
// ============================================================================

APump::APump()
{
	PrimaryActorTick.bCanEverTick = true;
	Base = CreateDefaultSubobject<UBoxComponent>(TEXT("Base"));
	RootComponent = Base;
	ClayCollision::MakeSolid(Base, ClayTags::Sticky);

	PadTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("PadTrigger"));
	PadTrigger->SetupAttachment(Base);
	ClayCollision::MakeTrigger(PadTrigger);

	BaseSprite = CreateSprite(TEXT("BaseSprite"), Base);
	PadSprite = CreateSprite(TEXT("PadSprite"), Base);
	Beam = CreateSprite(TEXT("Beam"), Base);
}

void APump::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	Width = Num(Json, TEXT("w"), 110.0);
	Height = Num(Json, TEXT("h"), 46.0);
	bBonusClay = Bool(Json, TEXT("bonusClay"), false);

	SetActorLocation(FVector(Num(Json, TEXT("x"), 500.0), 0.0, T.FloorZ + Height * 0.5f));
	Base->SetBoxExtent(FVector(Width * 0.5f, 60.0, Height * 0.5f));
	PadTrigger->SetBoxExtent(FVector(Width * 0.5f - 4.f, 50.0, 12.0));
	PadTrigger->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f + 10.f));

	BaseSprite->SetArt(GreyArt::PumpBase(this, Width, Height - 8.f));
	BaseSprite->SetRelativeLocation(FVector(0.0, 0.0, -Height * 0.5f));
	BaseSprite->SetLayer(ClayLayer::Prop);
	PadSprite->SetArt(GreyArt::PumpPad(this, Width - 16.f));
	PadSprite->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f - 10.f));
	PadSprite->SetLayer(ClayLayer::Prop - 1);

	const float ColumnH = FMath::Max(T.UpperLineZ - GetTopZ(), 10.f);
	const float ColumnW = FMath::Max(Width * 0.8f, 60.f);
	Beam->SetArt(GreyArt::FlowBeam(this), FVector2D(ColumnW + 30.f, ColumnH));
	Beam->SetRelativeLocation(FVector(0.0, -50.0, Height * 0.5f));
	Beam->SetLayer(ClayLayer::Flow);
	Beam->SetOpacity(0.f);

	const FGreyArt Chevron = GreyArt::FlowChevron(this);
	const int32 Count = FMath::Max(2, FMath::FloorToInt(ColumnH / 70.f));
	for (int32 i = 0; i < Count; ++i)
	{
		UFlatSpriteComponent* C = AddRuntimeSprite(Base);
		C->SetArt(Chevron);
		C->SetLayer(ClayLayer::Flow + 1);
		C->SetOpacity(0.f);
		Chevrons.Add(C);
	}
	LabelOffsetZ = -(Height * 0.5f + 16.f);
}

float APump::GetTopZ() const
{
	return GetActorLocation().Z + Height * 0.5f;
}

void APump::BeginPlay()
{
	Super::BeginPlay();
	if (bBonusClay)
	{
		// 「默认开启水泵」上压着的额外粘土
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Loc(GetActorLocation().X, 0.0, GetTopZ() + 30.5);
		if (AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Loc, FRotator::ZeroRotator, Params))
		{
			Piece->Init(EClayShape::Block, 0.f, true, true);
			if (AClayGameMode* GM = AClayGameMode::Get(this))
			{
				GM->RegisterPiece(Piece);
			}
		}
	}
}

void APump::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FClayTuning& T = FClayTuning::Get();
	Time += DeltaSeconds;

	Weights.Reset();
	TArray<AActor*> Overlaps;
	PadTrigger->GetOverlappingActors(Overlaps);
	for (AActor* A : Overlaps)
	{
		if (const AClayPiece* Piece = Cast<AClayPiece>(A))
		{
			if (!Piece->IsRecalling())
			{
				Weights.Add(A);
			}
		}
		else if (Cast<AClayPlayer>(A))
		{
			Weights.Add(A);
		}
	}
	bActive = Weights.Num() > 0;
	ActiveBlend = FMath::FInterpConstantTo(ActiveBlend, bActive ? 1.f : 0.f, DeltaSeconds, 3.f);

	PadSprite->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f - 10.f - (bActive ? 5.f : 0.f)));
	Beam->SetOpacity(ActiveBlend);

	const float ColumnH = FMath::Max(T.UpperLineZ - GetTopZ(), 10.f);
	for (int32 i = 0; i < Chevrons.Num(); ++i)
	{
		const float Z = FMath::Fmod(Time * T.FlowSpeed * 0.6f + i * ColumnH / Chevrons.Num(), ColumnH);
		const float Edge = FMath::Clamp(FMath::Min(Z, ColumnH - Z) / 50.f, 0.f, 1.f);
		Chevrons[i]->SetRelativeLocation(FVector(0.0, -40.0, Height * 0.5f + Z));
		Chevrons[i]->SetOpacity(ActiveBlend * Edge * 0.9f);
	}
}

bool APump::IsPressing(const AActor* Who) const
{
	for (const TWeakObjectPtr<AActor>& W : Weights)
	{
		if (W.Get() == Who)
		{
			return true;
		}
	}
	return false;
}

bool APump::SampleFlow(const FVector& Pos, const AActor* Who, FFlowSample& Out) const
{
	if (!bActive || IsPressing(Who))
	{
		return false;
	}
	const FClayTuning& T = FClayTuning::Get();
	const float HalfW = FMath::Max(Width * 0.8f, 60.f) * 0.5f;
	const float X = GetActorLocation().X;
	if (FMath::Abs(Pos.X - X) > HalfW || Pos.Z < GetTopZ() - 5.f || Pos.Z > T.UpperLineZ)
	{
		return false;
	}
	Out.bActive = true;
	Out.TargetVz = T.FlowSpeed * FMath::Clamp((T.UpperLineZ - Pos.Z) / T.FlowFade, 0.f, 1.f);
	Out.CenterX = X;
	return true;
}

// ============================================================================
// AWaterBaby
// ============================================================================

AWaterBaby::AWaterBaby()
{
	PrimaryActorTick.bCanEverTick = true;
	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	RootComponent = Sphere;
	ClayCollision::MakeSolid(Sphere, ClayTags::Soft);
	Sprite = CreateSprite(TEXT("Sprite"), Sphere);
	ContentSprite = CreateSprite(TEXT("Content"), Sphere);
}

void AWaterBaby::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	Radius = Num(Json, TEXT("r"), 60.0);
	Json.TryGetStringField(TEXT("content"), Content);
	RingLabel = TEXT("圆环");
	Json.TryGetStringField(TEXT("ringLabel"), RingLabel);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
	Sphere->SetSphereRadius(Radius);

	Sprite->SetArt(GreyArt::WaterBaby(this, Radius));
	Sprite->SetLayer(ClayLayer::Prop + 2);
	if (Content == TEXT("star"))
	{
		ContentSprite->SetArt(GreyArt::Star(this), FVector2D(42.0, 42.0));
	}
	else if (Content == TEXT("ring"))
	{
		ContentSprite->SetArt(GreyArt::Ring(this));
	}
	else
	{
		ContentSprite->SetVisibility(false);
	}
	ContentSprite->SetLayer(ClayLayer::Prop + 1);
	LabelOffsetZ = -(Radius + 16.f);
}

void AWaterBaby::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const FGreyArt Art = GreyArt::WaterBaby(this, Radius);
	if (!bPopped)
	{
		// 软软的呼吸
		const float S = 1.f + 0.025f * FMath::Sin(Time * 2.2f);
		Sprite->SetSize(FVector2D(Art.Size.X * S, Art.Size.Y / S));
		return;
	}

	PopTime += DeltaSeconds;
	const float A = FMath::Clamp(PopTime / 0.3f, 0.f, 1.f);
	Sprite->SetSize(Art.Size * (1.f + A * 0.6f));
	Sprite->SetOpacity(1.f - A);
	for (int32 i = 0; i < Droplets.Num(); ++i)
	{
		const float Ang = i * 2.f * PI / Droplets.Num();
		const float Dist = Radius * (0.8f + PopTime * 2.5f);
		Droplets[i]->SetRelativeLocation(FVector(FMath::Cos(Ang) * Dist, 20.0, FMath::Sin(Ang) * Dist - PopTime * 60.f));
		Droplets[i]->SetOpacity(1.f - FMath::Clamp(PopTime / 0.45f, 0.f, 1.f));
	}
	if (PopTime > 0.45f)
	{
		Destroy();
	}
}

void AWaterBaby::Pop()
{
	if (bPopped)
	{
		return;
	}
	bPopped = true;
	Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ContentSprite->SetVisibility(false);

	const FGreyArt Drop = GreyArt::Droplet(this);
	for (int32 i = 0; i < 10; ++i)
	{
		UFlatSpriteComponent* D = AddRuntimeSprite(Sphere);
		D->SetArt(Drop);
		D->SetLayer(ClayLayer::Fx);
		Droplets.Add(D);
	}

	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		const FVector2D Pos = Clay2D::To2D(GetActorLocation());
		if (Content == TEXT("star"))
		{
			GM->SpawnStar(Pos, TEXT("奖励"));
		}
		else if (Content == TEXT("ring"))
		{
			GM->SpawnRing(Pos, RingLabel);
		}
		GM->ShowMessage(TEXT("啵！水宝宝被扎破了"), 1.5f);
	}
	Label.Reset();
}

// ============================================================================
// ARewardStar
// ============================================================================

ARewardStar::ARewardStar()
{
	PrimaryActorTick.bCanEverTick = true;
	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	RootComponent = Trigger;
	Trigger->SetSphereRadius(24.f);
	ClayCollision::MakeTrigger(Trigger);
	Sprite = CreateSprite(TEXT("Sprite"), Trigger);
	LabelOffsetZ = -36.f;
}

void ARewardStar::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
}

void ARewardStar::BeginPlay()
{
	Super::BeginPlay();
	Sprite->SetArt(GreyArt::Star(this));
	Sprite->SetLayer(ClayLayer::Prop + 3);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ARewardStar::OnOverlap);
}

void ARewardStar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	Sprite->SetRelativeLocation(FVector(0.0, 0.0, 4.0 * FMath::Sin(Time * 2.5f)));
}

void ARewardStar::OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep)
{
	if (!bCollected && Cast<AClayPlayer>(Other))
	{
		bCollected = true;
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->OnStarCollected();
		}
		Destroy();
	}
}

// ============================================================================
// ARing
// ============================================================================

ARing::ARing()
{
	PrimaryActorTick.bCanEverTick = true;
	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("Sphere"));
	RootComponent = Sphere;
	Sphere->SetSphereRadius(FClayTuning::Get().RingOuter);
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Sphere->SetCollisionObjectType(ClayCollision::RingChannel);
	Sphere->SetCollisionResponseToAllChannels(ECR_Block);
	Sphere->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Sphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap); // 角色推圆环由代码控制，见 AClayPlayer::PushRings
	Sphere->SetGenerateOverlapEvents(true);
	Sphere->ComponentTags.Add(ClayTags::Solid);
	Sphere->BodyInstance.bLockTranslation = true;
	Sphere->BodyInstance.bLockRotation = true;
	Sphere->BodyInstance.DOFMode = EDOFMode::XZPlane;
	Sprite = CreateSprite(TEXT("Sprite"), Sphere);
	LabelOffsetZ = -(FClayTuning::Get().RingOuter + 14.f);
}

void ARing::BeginPlay()
{
	Super::BeginPlay();
	Sphere->SetSphereRadius(FClayTuning::Get().RingOuter);
	Sprite->SetArt(GreyArt::Ring(this));
	Sprite->SetLayer(ClayLayer::Ring);
}

void ARing::SetFree(const FVector2D& Velocity)
{
	const FClayTuning& T = FClayTuning::Get();
	State = EState::Free;
	Peg = INDEX_NONE;
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Sphere->SetSimulatePhysics(true);
	Sphere->SetEnableGravity(false);
	Sphere->SetLinearDamping(T.RingDamping);
	Sphere->SetAngularDamping(0.8f);
	Sphere->SetMassOverrideInKg(NAME_None, T.RingMassKg, true);
	ClayCollision::LockToPlane(Sphere);
	Sphere->SetPhysicsLinearVelocity(Clay2D::To3D(Velocity));
	ReleaseGrace = 0.5f;
}

void ARing::AttachToPeg(int32 PegIndex, bool bSnap)
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!GM || !GM->GetPegs().IsValidIndex(PegIndex))
	{
		return;
	}
	FPegInfo& Info = GM->GetPegs()[PegIndex];
	Info.Occupant = this;
	Peg = PegIndex;
	State = Info.bGoal ? EState::OnStick : EState::OnSpike;

	Sphere->SetSimulatePhysics(false);
	Sphere->SetCollisionEnabled(Info.bGoal ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	SetActorRotation(FRotator::ZeroRotator);
	if (bSnap)
	{
		SetActorLocation(FVector(Info.X, 0.0, Info.RestZ));
	}
	if (Info.bGoal)
	{
		GM->OnRingCaptured();
	}
}

FVector2D ARing::GetVelocity2D() const
{
	return Clay2D::To2D(Sphere->GetPhysicsLinearVelocity());
}

void ARing::SetVelocity2D(const FVector2D& Velocity)
{
	if (State == EState::Free)
	{
		Sphere->SetPhysicsLinearVelocity(Clay2D::To3D(Velocity));
	}
}

void ARing::Launch(const FVector2D& Velocity)
{
	if (State == EState::Free)
	{
		LaunchVelocity = Velocity;
		LaunchHold = 0.12f;
		Sphere->SetPhysicsLinearVelocity(Clay2D::To3D(Velocity));
	}
}

void ARing::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!GM)
	{
		return;
	}
	const FClayTuning& T = FClayTuning::Get();
	FVector Loc = GetActorLocation();

	if (State == EState::Free)
	{
		const FVector Vel = Sphere->GetPhysicsLinearVelocity();
		ReleaseGrace -= DeltaSeconds;
		if (LaunchHold > 0.f)
		{
			LaunchHold -= DeltaSeconds;
			Sphere->SetPhysicsLinearVelocity(Clay2D::To3D(LaunchVelocity));
			return;
		}
		const FFlowSample Flow = GM->SampleFlow(Loc, this);
		Sphere->AddForce(GM->FlowAccel(Flow, Loc, Vel, T.RingGravity), NAME_None, true);

		if (Vel.Z <= 10.f)
		{
			TArray<FPegInfo>& Pegs = GM->GetPegs();
			for (int32 i = 0; i < Pegs.Num(); ++i)
			{
				const FPegInfo& P = Pegs[i];
				if (P.Occupant.IsValid() || (!P.bGoal && ReleaseGrace > 0.f))
				{
					continue;
				}
				const float Dz = Loc.Z - P.TipZ;
				if (FMath::Abs(Loc.X - P.X) < T.PegCatch && Dz > -15.f && Dz < 30.f)
				{
					AttachToPeg(i, false);
					break;
				}
			}
		}
		return;
	}

	TArray<FPegInfo>& Pegs = GM->GetPegs();
	if (!Pegs.IsValidIndex(Peg))
	{
		SetFree();
		return;
	}
	FPegInfo& Info = Pegs[Peg];
	Loc.X = FMath::FInterpConstantTo(Loc.X, Info.X, DeltaSeconds, 200.f);

	if (State == EState::OnSpike)
	{
		const FFlowSample Flow = GM->SampleFlow(Loc, this);
		if (Flow.bActive && Flow.TargetVz > 1.f)
		{
			Loc.Z += FMath::Min(Flow.TargetVz, 160.f) * DeltaSeconds;
		}
		else
		{
			Loc.Z = FMath::FInterpConstantTo(Loc.Z, Info.RestZ, DeltaSeconds, 160.f);
		}
		SetActorLocation(Loc, false, nullptr, ETeleportType::None);
		if (Loc.Z - T.RingInner > Info.TipZ + 2.f)
		{
			// 被水流顶出尖刺
			Info.Occupant = nullptr;
			SetFree(FVector2D(0.0, FMath::Min(Flow.TargetVz, 160.f)));
		}
	}
	else
	{
		Loc.Z = FMath::FInterpConstantTo(Loc.Z, Info.RestZ, DeltaSeconds, 260.f);
		SetActorLocation(Loc);
	}
}

// ============================================================================
// AStick
// ============================================================================

AStick::AStick()
{
	USceneComponent* Root = CreateRoot();
	Sprite = CreateSprite(TEXT("Sprite"), Root);
	LabelOffsetZ = 30.f;
}

void AStick::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	TopZ = Num(Json, TEXT("top"), 420.0);
	BottomZ = Num(Json, TEXT("bottom"), FClayTuning::Get().FloorZ);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, BottomZ));
	Sprite->SetArt(GreyArt::Stick(this, TopZ - BottomZ));
	Sprite->SetLayer(ClayLayer::Stick);
	Sprite->SetRelativeLocation(FVector(0.0, -60.0, 0.0));
}

void AStick::BeginPlay()
{
	Super::BeginPlay();
	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		FPegInfo Peg;
		Peg.Owner = this;
		Peg.X = GetActorLocation().X;
		Peg.TipZ = TopZ;
		Peg.RestZ = BottomZ + FClayTuning::Get().RingOuter + 2.f;
		Peg.bGoal = true;
		GM->AddPeg(Peg);
	}
}

// ============================================================================
// AFish
// ============================================================================

AFish::AFish()
{
	USceneComponent* Root = CreateRoot();
	Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
	Body->SetupAttachment(Root);
	Body->InitCapsuleSize(30.f, 66.f);
	Body->SetRelativeRotation(FRotator(90.f, 0.f, 0.f)); // 胶囊轴转为水平
	ClayCollision::MakeSolid(Body, ClayTags::Sticky);
	Sprite = CreateSprite(TEXT("Sprite"), Root);
	LabelOffsetZ = -52.f;
}

void AFish::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	bHasRing = Bool(Json, TEXT("ring"), true);
	RingLabel = TEXT("圆环");
	Json.TryGetStringField(TEXT("ringLabel"), RingLabel);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
	Sprite->SetArt(GreyArt::Fish(this));
	Sprite->SetLayer(ClayLayer::Prop);
}

void AFish::BeginPlay()
{
	Super::BeginPlay();
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!GM)
	{
		return;
	}
	const FClayTuning& T = FClayTuning::Get();
	const FVector Loc = GetActorLocation();
	FPegInfo Peg;
	Peg.Owner = this;
	Peg.X = Loc.X;
	Peg.TipZ = Loc.Z + GreyArt::FishSpikeTip;
	Peg.RestZ = Loc.Z + GreyArt::FishSpikeBase + T.RingInner;
	Peg.bGoal = false;
	const int32 Index = GM->AddPeg(Peg);
	if (bHasRing)
	{
		if (ARing* Ring = GM->SpawnRing(FVector2D(Peg.X, Peg.RestZ), RingLabel))
		{
			Ring->AttachToPeg(Index, true);
		}
	}
}

// ============================================================================
// AJellyfish
// ============================================================================

AJellyfish::AJellyfish()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Dome = CreateDefaultSubobject<USphereComponent>(TEXT("Dome"));
	Dome->SetupAttachment(Root);
	Dome->SetSphereRadius(36.f);
	Dome->SetRelativeLocation(FVector(0.0, 0.0, 2.0));
	ClayCollision::MakeSolid(Dome, ClayTags::Sticky);
	Sprite = CreateSprite(TEXT("Sprite"), Root);
	LabelOffsetZ = -95.f;
}

void AJellyfish::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
	Sprite->SetArt(GreyArt::Jelly(this));
	Sprite->SetLayer(ClayLayer::Prop);
}

void AJellyfish::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	// 只是视觉上的伸缩，碰撞保持不动，方便卡粘土
	const FGreyArt Art = GreyArt::Jelly(this);
	const float S = 1.f + 0.04f * FMath::Sin(Time * 1.8f);
	Sprite->SetSize(FVector2D(Art.Size.X / S, Art.Size.Y * S));
}

// ============================================================================
// ASeesaw
// ============================================================================

ASeesaw::ASeesaw()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();

	Arm = CreateDefaultSubobject<USceneComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Root);

	Plank = CreateDefaultSubobject<UBoxComponent>(TEXT("Plank"));
	Plank->SetupAttachment(Arm);
	ClayCollision::MakeSolid(Plank, ClayTags::Support);
	Plank->SetCollisionObjectType(ECC_WorldDynamic);

	LipOuter = CreateDefaultSubobject<UBoxComponent>(TEXT("LipOuter"));
	LipOuter->SetupAttachment(Arm);
	ClayCollision::MakeSolid(LipOuter, ClayTags::Support);
	LipOuter->SetCollisionObjectType(ECC_WorldDynamic);

	LipInner = CreateDefaultSubobject<UBoxComponent>(TEXT("LipInner"));
	LipInner->SetupAttachment(Arm);
	ClayCollision::MakeSolid(LipInner, ClayTags::Support);
	LipInner->SetCollisionObjectType(ECC_WorldDynamic);

	WeightZone = CreateDefaultSubobject<UBoxComponent>(TEXT("WeightZone"));
	WeightZone->SetupAttachment(Arm);
	ClayCollision::MakeTrigger(WeightZone);

	PivotBox = CreateDefaultSubobject<UBoxComponent>(TEXT("PivotBox"));
	PivotBox->SetupAttachment(Root);
	ClayCollision::MakeSolid(PivotBox, ClayTags::Sticky);

	PlankSprite = CreateSprite(TEXT("PlankSprite"), Arm);
	PivotSprite = CreateSprite(TEXT("PivotSprite"), Root);
}

void ASeesaw::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	Half = Num(Json, TEXT("half"), 125.0);
	MaxAngle = Num(Json, TEXT("maxAngle"), 14.0);
	bHasRing = Bool(Json, TEXT("ring"), true);
	RingLabel = TEXT("圆环");
	Json.TryGetStringField(TEXT("ringLabel"), RingLabel);
	const TArray<TSharedPtr<FJsonValue>>* Launch;
	if (Json.TryGetArrayField(TEXT("launch"), Launch) && Launch->Num() == 2)
	{
		LaunchVelocity = FVector2D((*Launch)[0]->AsNumber(), (*Launch)[1]->AsNumber());
	}
	const float PivotZ = Num(Json, TEXT("pivotZ"), 140.0);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 1390.0), 0.0, PivotZ));

	Plank->SetBoxExtent(FVector(Half, 60.0, 9.0));
	Plank->SetRelativeLocation(FVector(0.0, 0.0, 9.0));
	LipOuter->SetBoxExtent(FVector(4.0, 60.0, 12.0));
	LipOuter->SetRelativeLocation(FVector(Half - 4.0, 0.0, 9.0 + 18.0));
	LipInner->SetBoxExtent(FVector(4.0, 60.0, 9.0));
	LipInner->SetRelativeLocation(FVector(Half - 96.0, 0.0, 9.0 + 15.0));
	WeightZone->SetBoxExtent(FVector(Half, 50.0, 45.0));
	WeightZone->SetRelativeLocation(FVector(0.0, 0.0, 18.0 + 45.0));

	const float PivotH = PivotZ - T.FloorZ;
	PivotBox->SetBoxExtent(FVector(14.0, 60.0, FMath::Max(PivotH * 0.5f - 6.f, 4.f)));
	PivotBox->SetRelativeLocation(FVector(0.0, 0.0, -PivotH * 0.5f - 4.f));

	PlankSprite->SetArt(GreyArt::SeesawPlank(this, Half));
	PlankSprite->SetRelativeLocation(FVector(0.0, 0.0, 9.0));
	PlankSprite->SetLayer(ClayLayer::Prop + 1);
	PivotSprite->SetArt(GreyArt::SeesawPivot(this, PivotH + 6.f));
	PivotSprite->SetRelativeLocation(FVector(0.0, -30.0, -PivotH));
	PivotSprite->SetLayer(ClayLayer::Prop);
	LabelOffsetZ = -PivotH - 16.f;
}

void ASeesaw::BeginPlay()
{
	Super::BeginPlay();
	Angle = TargetAngle = -MaxAngle;
	Arm->SetRelativeRotation(Clay2D::AngleToRot(Angle), false, nullptr, ETeleportType::TeleportPhysics);

	if (bHasRing)
	{
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			const FVector CupLocal(Half - 50.0, 0.0, 18.0 + FClayTuning::Get().RingOuter + 2.0);
			const FVector World = Arm->GetComponentTransform().TransformPosition(CupLocal);
			GM->SpawnRing(Clay2D::To2D(World), RingLabel);
		}
	}
}

FVector2D ASeesaw::PlankDir() const
{
	return Clay2D::Rotate(FVector2D(1.0, 0.0), Angle);
}

float ASeesaw::LeverOf(const FVector& Pos) const
{
	return FVector2D::DotProduct(Clay2D::To2D(Pos) - Clay2D::To2D(GetActorLocation()), PlankDir());
}

void ASeesaw::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FClayTuning& T = FClayTuning::Get();

	float Torque = 0.f;
	TArray<AActor*> Overlaps;
	WeightZone->GetOverlappingActors(Overlaps);
	for (AActor* A : Overlaps)
	{
		// 只统计压在板上的物体；还在下落的不算（否则会在砸中前就提前倾斜）
		float Mass = 0.f;
		const bool bResting = FMath::Abs(A->GetVelocity().Z) < 80.f;
		if (const AClayPiece* Piece = Cast<AClayPiece>(A))
		{
			Mass = (!Piece->IsRecalling() && (Piece->IsStuck() || bResting)) ? 1.f : 0.f;
		}
		else if (const ARing* Ring = Cast<ARing>(A))
		{
			Mass = (Ring->IsFree() && bResting) ? 0.6f : 0.f;
		}
		else if (const AClayPlayer* Player = Cast<AClayPlayer>(A))
		{
			Mass = bResting ? 0.4f * Player->GetBody() : 0.f;
		}
		Torque += Mass * LeverOf(A->GetActorLocation()) / Half;
	}

	if (FlipTimer > 0.f)
	{
		FlipTimer -= DeltaSeconds;
	}
	else if (Torque > 0.05f)
	{
		TargetAngle = -MaxAngle;
	}
	else if (Torque < -0.05f)
	{
		TargetAngle = MaxAngle;
	}

	const float Speed = FMath::RadiansToDegrees(FlipTimer > 0.f ? T.SeesawFlipSpeed : T.SeesawTiltSpeed);
	const float NewAngle = FMath::FInterpConstantTo(Angle, TargetAngle, DeltaSeconds, Speed);
	if (!FMath::IsNearlyEqual(NewAngle, Angle))
	{
		Angle = NewAngle;
		// 非 Teleport 的移动会让运动学刚体带速度推动上面的物体
		Arm->SetRelativeRotation(Clay2D::AngleToRot(Angle), false, nullptr, ETeleportType::None);
	}
}

void ASeesaw::OnImpact(AClayPiece* Piece, const FVector& Velocity, const FVector& Point)
{
	const FClayTuning& T = FClayTuning::Get();
	const float Lever = LeverOf(Point);
	const float Side = FMath::Sign(Lever);
	if (Side == 0.f || -Velocity.Z < T.SeesawImpactSpeed || Side * Angle <= 0.f)
	{
		return; // 速度不够，或砸的是已经落下的一端
	}

	TargetAngle = -Side * MaxAngle;
	FlipTimer = 0.5f;

	// 另一端槽里的圆环被弹出去
	UE_LOG(LogTemp, Display, TEXT("[Seesaw] 被砸翻 side=%.0f speed=%.0f"), Side, -Velocity.Z);
	const float Other = -Side;
	TArray<AActor*> Overlaps;
	WeightZone->GetOverlappingActors(Overlaps, ARing::StaticClass());
	for (AActor* A : Overlaps)
	{
		ARing* Ring = Cast<ARing>(A);
		if (Ring && Ring->IsFree() && LeverOf(Ring->GetActorLocation()) * Other > Half - 80.f)
		{
			Ring->Launch(FVector2D(LaunchVelocity.X * Other, LaunchVelocity.Y));
		}
	}
	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		GM->ShowMessage(TEXT("跷跷板被砸翻了！"), 1.2f);
	}
}

// ============================================================================
// AExitGate
// ============================================================================

AExitGate::AExitGate()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Mover = CreateDefaultSubobject<USceneComponent>(TEXT("Mover"));
	Mover->SetupAttachment(Root);

	PlatformBox = CreateDefaultSubobject<UBoxComponent>(TEXT("PlatformBox"));
	PlatformBox->SetupAttachment(Mover);
	PlatformBox->SetBoxExtent(FVector(110.0, 60.0, 12.0));
	PlatformBox->SetRelativeLocation(FVector(0.0, 0.0, -12.0));
	ClayCollision::MakeSolid(PlatformBox, ClayTags::Sticky);

	DoorTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("DoorTrigger"));
	DoorTrigger->SetupAttachment(Mover);
	DoorTrigger->SetBoxExtent(FVector(40.0, 60.0, 75.0));
	DoorTrigger->SetRelativeLocation(FVector(0.0, 0.0, 80.0));
	ClayCollision::MakeTrigger(DoorTrigger);

	PlatformSprite = CreateSprite(TEXT("PlatformSprite"), Mover);
	DoorSprite = CreateSprite(TEXT("DoorSprite"), Mover);
	LabelOffsetZ = -40.f;
}

void AExitGate::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	Rise = Num(Json, TEXT("rise"), 140.0);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 800.0), 0.0, Num(Json, TEXT("z"), 690.0)));
	PlatformSprite->SetArt(GreyArt::Platform(this, 220.f, 24.f));
	PlatformSprite->SetRelativeLocation(FVector(0.0, 0.0, -12.0));
	PlatformSprite->SetLayer(ClayLayer::Prop);
	DoorSprite->SetArt(GreyArt::ExitDoor(this));
	DoorSprite->SetRelativeLocation(FVector(0.0, -20.0, 0.0));
	DoorSprite->SetLayer(ClayLayer::BackProp + 1);
}

void AExitGate::BeginPlay()
{
	Super::BeginPlay();
	DoorTrigger->OnComponentBeginOverlap.AddDynamic(this, &AExitGate::OnOverlap);
	ApplyRise(0.f);
}

void AExitGate::ApplyRise(float Alpha)
{
	const float Smooth = FMath::SmoothStep(0.f, 1.f, Alpha);
	Mover->SetRelativeLocation(FVector(0.0, 0.0, -Rise * (1.f - Smooth)));
	// 未升起前用虚影提示位置
	const float Opacity = bOpen ? FMath::Lerp(0.25f, 1.f, Smooth) : 0.25f;
	PlatformSprite->SetOpacity(bOpen ? Opacity : 0.f);
	DoorSprite->SetOpacity(Opacity);
	const bool bSolid = bOpen && Alpha >= 1.f;
	PlatformBox->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	DoorTrigger->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void AExitGate::Open()
{
	if (!bOpen)
	{
		bOpen = true;
		OpenTime = 0.f;
	}
}

void AExitGate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bOpen || OpenTime < 0.f)
	{
		return;
	}
	OpenTime += DeltaSeconds;
	const float Alpha = FMath::Clamp(OpenTime / 2.5f, 0.f, 1.f);
	ApplyRise(Alpha);
	if (Alpha >= 1.f)
	{
		OpenTime = -1.f;
		// 升起时角色可能已经在门口
		TArray<AActor*> Overlaps;
		DoorTrigger->GetOverlappingActors(Overlaps, AClayPlayer::StaticClass());
		if (Overlaps.Num() > 0)
		{
			if (AClayGameMode* GM = AClayGameMode::Get(this))
			{
				GM->OnExitReached();
			}
		}
	}
}

void AExitGate::OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep)
{
	if (bOpen && Cast<AClayPlayer>(Other))
	{
		if (AClayGameMode* GM = AClayGameMode::Get(this))
		{
			GM->OnExitReached();
		}
	}
}
