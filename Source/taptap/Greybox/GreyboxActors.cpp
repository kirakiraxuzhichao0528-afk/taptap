#include "Greybox/GreyboxActors.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/ClayLevelArt.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "Greybox/ClayAudio.h"
#include "Greybox/ClayVfx.h"

const FName ClayTags::Solid(TEXT("Solid"));
const FName ClayTags::Sticky(TEXT("Sticky"));
const FName ClayTags::Support(TEXT("Support"));
const FName ClayTags::Soft(TEXT("Soft"));
const FName ClayTags::Slippery(TEXT("Slippery"));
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
	Json.TryGetStringField(TEXT("id"), ActorId);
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
	Json.TryGetStringField(TEXT("art"), ArtKey);
	ArtRotate = Num(Json, TEXT("artRotate"), 0.0);
	// 默认用美术图的尺寸（量出的尺寸名 = key 去掉 "L1." / "L2." 前缀），"scale" 整体缩放
	FString ArtName;
	ArtKey.Split(TEXT("."), nullptr, &ArtName);
	FVector2D ArtSize = FClayLevelArt::Size(*ArtName, FVector2D(200.0, 30.0)) * Num(Json, TEXT("scale"), 1.0);
	const bool bSideways = FMath::IsNearlyEqual(FMath::Abs(ArtRotate), 90.f);
	if (bSideways)
	{
		ArtSize = FVector2D(ArtSize.Y, ArtSize.X); // 图转 90° 后，碰撞盒的长宽对调
	}
	const FVector2D Size(Num(Json, TEXT("w"), ArtSize.X), Num(Json, TEXT("h"), ArtSize.Y));
	Setup(FVector2D(Num(Json, TEXT("x"), 0.0), Num(Json, TEXT("z"), 0.0)), Size * 0.5, true);
	SetActorRotation(Clay2D::AngleToRot(Num(Json, TEXT("angle"), 0.0)));
	if (Bool(Json, TEXT("slippery"), false))
	{
		// 角色站不住：角色移动组件把它当成太陡的坡，会顺着滑下去
		Box->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
		Box->ComponentTags.AddUnique(ClayTags::Slippery);
	}
}

void ASolidBlock::Setup(const FVector2D& Center, const FVector2D& Extent, bool bPlatformArt)
{
	SetActorLocation(Clay2D::To3D(Center));
	Box->SetBoxExtent(FVector(Extent.X, 60.0, Extent.Y));
	if (bPlatformArt)
	{
		const bool bSideways = FMath::IsNearlyEqual(FMath::Abs(ArtRotate), 90.f) && GreyArt::HasManifestArt(this, ArtKey);
		FVector2D ArtSize = bSideways ? FVector2D(Extent.Y * 2.0, Extent.X * 2.0) : Extent * 2.0;
		float ArtZ = 0.f;
		// 烟管鱼这种「站的面以上还有鳍」的平台图：等比画，站的面对齐碰撞顶（决策 L23）
		if (!bSideways && GreyArt::HasManifestArt(this, ArtKey))
		{
			GreyArt::PlatformArtLayout(ArtKey, Extent * 2.0, ArtSize, ArtZ);
		}
		Sprite->SetArt(GreyArt::FromManifest(this, ArtKey, [&] { return GreyArt::Platform(this, Extent.X * 2.f, Extent.Y * 2.f); }), ArtSize);
		Sprite->SetRelativeLocation(FVector(0.0, Sprite->GetRelativeLocation().Y, ArtZ));
		Sprite->SetRelativeRotation(Clay2D::AngleToRot(bSideways ? ArtRotate : 0.f));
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
	Json.TryGetStringField(TEXT("backdrop"), BackdropPath);
	Json.TryGetStringField(TEXT("frameDecor"), FrameDecorPath);
	const TSharedPtr<FJsonObject>* Atmosphere = nullptr;
	if (Json.TryGetObjectField(TEXT("atmosphere"), Atmosphere))
	{
		(*Atmosphere)->TryGetStringField(TEXT("art"), AtmosphereKey);
		(*Atmosphere)->TryGetStringField(TEXT("blend"), AtmosphereBlend);
		(*Atmosphere)->TryGetStringField(TEXT("layer"), AtmosphereLayer);
		AtmosphereOpacity = Num(**Atmosphere, TEXT("opacity"), 1.0);
	}
}

void ABackdrop::BuildAtmosphere()
{
	if (AtmosphereKey.IsEmpty() || !GreyArt::HasManifestArt(this, AtmosphereKey))
	{
		return;
	}
	// 整屏的氛围图层：和美术稿一样从画面顶边往下贴，横向和背景一样每张图宽铺一份铺满关卡；
	// 默认盖在背景和分层背景上、物件和角色下面；"top" 盖住家具和角色（效果图那样整个画面一起染色，只在灯光 / 光锥下面）；
	// "wallpaper" 和背景同一层、紧贴在背景前面，分层背景（窗户、地板……）都盖在它上面
	const bool bTop = AtmosphereLayer == TEXT("top"), bWallpaper = AtmosphereLayer == TEXT("wallpaper");
	const FClayTuning& T = FClayTuning::Get();
	const FGreyArt Art = GreyArt::FromManifest(this, AtmosphereKey, [this] { return GreyArt::Background(this); });
	const EClayBlend Blend = AtmosphereBlend == TEXT("overlay") ? EClayBlend::Overlay
		: AtmosphereBlend == TEXT("normal") ? EClayBlend::Normal : EClayBlend::Multiply;
	const float TileW = FMath::Max((float)Art.Size.X, 1.f);
	const FVector2D First = T.ScreenToLevel(Art.Size.X * 0.5f, Art.Size.Y * 0.5f);
	for (float X = First.X; X - TileW * 0.5f < T.LevelLength + T.LevelWidth; X += TileW)
	{
		UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
		S->SetBlend(Blend);
		S->SetArt(Art);
		S->SetOpacity(AtmosphereOpacity);
		S->SetRelativeLocation(FVector(X, bWallpaper ? -399.0 : -380.0, First.Y));
		S->SetLayer(bTop ? ClayLayer::FrontProp + 1 : bWallpaper ? ClayLayer::Background : ClayLayer::BackProp - 1);
	}
}

void ABackdrop::BuildLayers(const FString& RelPath)
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / RelPath)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[Backdrop] 读不到分层背景 %s"), *RelPath);
		return;
	}
	const FClayTuning& T = FClayTuning::Get();
	const bool bScroll = T.LevelLength > T.LevelWidth + 1.f;
	const float TileW = T.LevelWidth;
	auto Vec3 = [](const FJsonObject& O, const TCHAR* Key, FVector3f Default)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.TryGetArrayField(Key, A) && A->Num() == 3)
		{
			return FVector3f((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		}
		return Default;
	};
	FRandomStream Rng(1018);
	bKeepBackground = Bool(*Root, TEXT("keepBackground"), false);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Root->TryGetArrayField(TEXT("layers"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid())
			{
				continue;
			}
			FString Key, AltKey, TileKey;
			O->TryGetStringField(TEXT("art"), Key);
			O->TryGetStringField(TEXT("alt"), AltKey);
			O->TryGetStringField(TEXT("tileArt"), TileKey);
			if (!GreyArt::HasManifestArt(this, Key))
			{
				continue;
			}
			FSeaLayer L;
			L.Depth = Num(*O, TEXT("depth"), 1.0);
			// 卷轴关卡里跟着关卡走的沙地换成能无缝平铺的那张，从 tileX 开始一直铺到关卡尽头
			const bool bTileArt = bScroll && !TileKey.IsEmpty() && GreyArt::HasManifestArt(this, TileKey);
			L.Main = GreyArt::FromManifest(this, bTileArt ? TileKey : Key, [this] { return GreyArt::Background(this); });
			L.Alt = AltKey.IsEmpty() ? L.Main : GreyArt::FromManifest(this, AltKey, [&] { return L.Main; });
			L.Size = L.Main.Size * Num(*O, TEXT("scale"), 1.0);
			const float X = Num(*O, bTileArt ? TEXT("tileX") : TEXT("x"), 0.0), Y = Num(*O, TEXT("y"), 0.0);
			L.Center = FVector2D(X + L.Size.X * 0.5f, Y + L.Size.Y * 0.5f);
			L.Sway = Num(*O, TEXT("sway"), 0.0);
			L.Period = FMath::Max(0.5, Num(*O, TEXT("period"), 6.0));
			L.Phase = Num(*O, TEXT("phase"), Rng.FRandRange(0.f, 6.f));
			L.Drift = Num(*O, TEXT("drift"), 0.0);
			L.Wrap = Num(*O, TEXT("wrap"), 0.0);
			L.Bob = Num(*O, TEXT("bob"), 0.0);
			L.Opacity = Num(*O, TEXT("opacity"), 1.0);
			L.Angle = Num(*O, TEXT("angle"), 0.0);
			L.Pulse = Vec3(*O, TEXT("pulse"), FVector3f(1.f, 1.f, 1.f));
			L.Blink = Vec3(*O, TEXT("blink"), FVector3f(0.f, 0.f, 0.f));
			const int32 Order = (int32)Num(*O, TEXT("order"), 0.0);
			// mirror：重复的那几份隔一份左右翻转（两头接不上的图，比如波浪五线谱，翻过来正好接上）
			const bool bMirror = Bool(*O, TEXT("mirror"), false);
			// 拷贝：卷轴关卡里 depth < 1 的层每 TileW（沙地每张图宽；every 指定时每 every 像素，比如两扇窗户隔屏交替）重复；漂移的层多一份接在 wrap 后面
			const float Period = bTileArt ? L.Size.X - 2.f : FMath::Max(1.f, (float)Num(*O, TEXT("every"), TileW));
			const int32 Copies = (bScroll && L.Depth < 0.99f) ? FMath::CeilToInt((T.LevelLength + T.LevelWidth) * (1.f - L.Depth) / Period) + 2 : 1;
			for (int32 k = 0; k < Copies; ++k)
			{
				for (int32 w = 0; w < (L.Wrap > 0.f ? 2 : 1); ++w)
				{
					FSeaLayer Copy = L;
					Copy.Center.X += k * Period + w * L.Wrap;
					Copy.NextBlink = Rng.FRandRange(L.Blink.X, FMath::Max(L.Blink.X, L.Blink.Y));
					Copy.Phase += k * 1.3f;
					UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
					S->SetArt(Copy.Main, Copy.Size);
					S->SetFlipX(bMirror && (k % 2) == 1);
					S->SetOpacity(Copy.Opacity);
					S->SetLayer(ClayLayer::Background - 8 + Order, Order * 2.f);
					Copy.SpriteIndex = LayerSprites.Add(S);
					Layers.Add(Copy);
				}
			}
		}
	}
	const TSharedPtr<FJsonObject>* Foam = nullptr;
	FString FoamKey;
	if (Root->TryGetObjectField(TEXT("foam"), Foam) && (*Foam)->TryGetStringField(TEXT("art"), FoamKey) && GreyArt::HasManifestArt(this, FoamKey))
	{
		const FGreyArt Art = GreyArt::FromManifest(this, FoamKey, [this] { return GreyArt::Background(this); });
		FoamSize = Art.Size;
		FoamPos = FVector2D(Num(**Foam, TEXT("x"), 0.0), Num(**Foam, TEXT("y"), 0.0));
		FoamRise = Num(**Foam, TEXT("rise"), 12.0);
		// depth：卷轴关卡里跟着关卡走的程度（1 = 固定在屏幕上）。小于 1 时横向也要铺几列，隔一列左右翻转（两头接不上）
		FoamDepth = bScroll ? Num(**Foam, TEXT("depth"), 1.0) : 1.f;
		FoamCols = FoamDepth < 0.99f ? FMath::CeilToInt((T.LevelLength + T.LevelWidth) * (1.f - FoamDepth) / FMath::Max((float)FoamSize.X, 1.f)) + 2 : 1;
		for (int32 c = 0; c < FoamCols; ++c)
		{
			for (int32 i = 0; i < 2; ++i)
			{
				UFlatSpriteComponent* S = AddRuntimeSprite(RootComponent);
				S->SetArt(Art);
				S->SetFlipX((c % 2) == 1);
				S->SetOpacity(Num(**Foam, TEXT("opacity"), 0.85));
				S->SetLayer(ClayLayer::FrontProp + 5); // 盖在物件前面、边框下面
				FoamSprites.Add(S);
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[Backdrop] 分层背景 %s：%d 份图层%s"), *RelPath, Layers.Num(), FoamSprites.Num() ? TEXT("，有泡沫") : TEXT(""));
}

void ABackdrop::TickLayers(float DeltaSeconds)
{
	if (Layers.Num() == 0 && FoamSprites.Num() == 0)
	{
		return;
	}
	const FClayTuning& T = FClayTuning::Get();
	const AClayGameMode* GM = AClayGameMode::Get(this);
	const float ScrollX = GM ? GM->GetScrollX() : 0.f;
	LayerTime += DeltaSeconds;
	const float Tm = LayerTime;
	for (FSeaLayer& L : Layers)
	{
		UFlatSpriteComponent* S = LayerSprites[L.SpriteIndex];
		FVector2D C = L.Center;
		if (L.Drift != 0.f && L.Wrap > 0.f)
		{
			// 横向漂移，每 wrap 像素循环一次（两份接着画，看不出接缝）
			C.X += FMath::Fmod(L.Drift * Tm, L.Wrap);
			if (L.Drift > 0.f)
			{
				C.X -= L.Wrap;
			}
		}
		if (L.Bob != 0.f)
		{
			C.Y += L.Bob * FMath::Sin(2.f * PI * Tm / L.Period + L.Phase);
		}
		// 画面像素 → 关卡坐标；depth 越大越跟着相机走（1 = 固定在屏幕上）
		FVector2D W = T.ScreenToLevel(C.X, C.Y);
		W.X += ScrollX * L.Depth;
		float Angle = L.Angle;
		if (L.Sway != 0.f)
		{
			// 水草绕根部（图片底边中点）摆动
			Angle += L.Sway * FMath::Sin(2.f * PI * Tm / L.Period + L.Phase);
			const FVector2D Root = W - FVector2D(0.0, L.Size.Y * 0.5f);
			W = Root + Clay2D::Rotate(FVector2D(0.0, L.Size.Y * 0.5f), Angle);
		}
		S->SetRelativeLocationAndRotation(FVector(W.X, -400.0, W.Y), Clay2D::AngleToRot(Angle));
		if (L.Pulse.Z > 0.f && L.Pulse.X < L.Pulse.Y)
		{
			S->SetOpacity(L.Opacity * FMath::Lerp(L.Pulse.X, L.Pulse.Y, 0.5f + 0.5f * FMath::Sin(2.f * PI * Tm / L.Pulse.Z + L.Phase)));
		}
		if (L.Blink.Z > 0.f)
		{
			// 眨眼 / 换表情：隔一段随机时间换成 alt 图，过一会儿换回来
			if (L.BlinkLeft > 0.f)
			{
				L.BlinkLeft -= DeltaSeconds;
				if (L.BlinkLeft <= 0.f)
				{
					S->SetArt(L.Main, L.Size);
				}
			}
			else if ((L.NextBlink -= DeltaSeconds) <= 0.f)
			{
				L.BlinkLeft = L.Blink.Z;
				L.NextBlink = FMath::FRandRange(L.Blink.X, FMath::Max(L.Blink.X, L.Blink.Y));
				S->SetArt(L.Alt, L.Size);
			}
		}
	}
	for (int32 i = 0; i < FoamSprites.Num(); ++i)
	{
		// 往上飘，两张上下接着循环；卷轴关卡里按 depth 视差，横向一列接一列（原来固定在屏幕上，像是跟着角色走）
		const float Off = FMath::Fmod(FoamRise * Tm, FoamSize.Y);
		const int32 Col = i / 2, Row = i % 2;
		const FVector2D C(FoamPos.X + FoamSize.X * (0.5f + Col), FoamPos.Y + FoamSize.Y * 0.5f - Off + Row * FoamSize.Y);
		FVector2D W = T.ScreenToLevel(C.X, C.Y);
		W.X += ScrollX * FoamDepth;
		FoamSprites[i]->SetRelativeLocation(FVector(W.X, 300.0, W.Y));
	}
}

void ABackdrop::BeginPlay()
{
	Super::BeginPlay();
	const FClayTuning& T = FClayTuning::Get();
	const FVector2D Center = T.ScreenCenter();

	// 分层背景（决策 L24）：有配置时不画整张背景
	if (!BackdropPath.IsEmpty())
	{
		BuildLayers(BackdropPath);
	}
	// 外壳装饰（决策 L25）：位置读进来交给 HUD 画（盖住角色 / 平台时要变透明，HUD 那边好判断）
	if (!FrameDecorPath.IsEmpty() && !FrameKey.IsEmpty())
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / FrameDecorPath)) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root)
			&& Root.IsValid() && Root->TryGetArrayField(TEXT("decor"), Arr))
		{
			for (const TSharedPtr<FJsonValue>& V : *Arr)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				FFrameDecor D;
				if (O.IsValid() && O->TryGetStringField(TEXT("art"), D.Art))
				{
					const FVector2D Min(Num(*O, TEXT("x"), 0.0), Num(*O, TEXT("y"), 0.0));
					D.Rect = FBox2D(Min, Min + FVector2D(Num(*O, TEXT("w"), 100.0), Num(*O, TEXT("h"), 100.0)));
					FrameDecor.Add(D);
				}
			}
		}
	}

	// 背景：美术图是整张 1920x1080，对准画面中心；没有时用灰盒背景铺满可玩区
	if (Layers.Num() > 0 && !bKeepBackground)
	{
		Background->SetVisibility(false);
	}
	else if (GreyArt::HasManifestArt(this, BackgroundKey))
	{
		const FGreyArt BgArt = GreyArt::FromManifest(this, BackgroundKey, [this] { return GreyArt::Background(this); });
		Background->SetArt(BgArt);
		Background->SetRelativeLocation(FVector(Center.X, -400.0, Center.Y));
		// 横向卷轴关卡：往右平铺，铺满整个关卡长度。
		// 有游戏机边框的卷轴关卡（套圈关02）：背景图在可玩区外面还画了别的东西（操作提示黑板），只平铺可玩区那一块
		const bool bCrop = T.PlayLeft > 0.f && T.LevelLength > T.LevelWidth + 1.f && BgArt.Size.X > T.LevelWidth;
		// UV 往里收 6 像素（图在可玩区边上有一圈深色描边，拼起来会有一条黑缝），每块再多盖 2 像素
		const FVector2D UVMin((T.PlayLeft + 6.f) / T.ScreenWidth, T.PlayTop / T.ScreenHeight);
		const FVector2D UVMax((T.PlayRight - 6.f) / T.ScreenWidth, T.PlayBottom / T.ScreenHeight);
		const FVector2D CropSize(T.LevelWidth + 2.f, T.LevelHeight);
		if (bCrop)
		{
			Background->SetSize(CropSize);
			Background->SetUVRect(UVMin, UVMax);
			Background->SetRelativeLocation(FVector(T.LevelWidth * 0.5f, -400.0, T.LevelHeight * 0.5f));
		}
		const float TileW = bCrop ? T.LevelWidth : FMath::Max((float)BgArt.Size.X, 1.f);
		const float FirstX = bCrop ? T.LevelWidth * 0.5f : Center.X;
		for (float X = FirstX + TileW; X - TileW * 0.5f < T.LevelLength + T.LevelWidth; X += TileW)
		{
			UFlatSpriteComponent* Tile = AddRuntimeSprite(RootComponent);
			Tile->SetArt(BgArt);
			if (bCrop)
			{
				Tile->SetSize(CropSize);
				Tile->SetUVRect(UVMin, UVMax);
			}
			Tile->SetRelativeLocation(FVector(X, -400.0, bCrop ? T.LevelHeight * 0.5f : Center.Y));
			Tile->SetLayer(ClayLayer::Background);
		}
	}
	else
	{
		Background->SetArt(GreyArt::Background(this));
		Background->SetRelativeLocation(FVector(0.0, -400.0, 0.0));
	}
	Background->SetLayer(ClayLayer::Background);
	BuildAtmosphere();

	// 游戏机边框：盖在关卡最前面，中间镂空的部分就是可玩区
	// 布局里 "frame": "" 表示没有边框（关卡2 全屏，决策 U14）
	Frame->SetVisibility(!FrameKey.IsEmpty());
	Frame->SetArt(GreyArt::FromManifest(this, FrameKey, [this] { return GreyArt::ConsoleFrame(this); }));
	FrameBase = FVector(Center.X, 400.0, Center.Y);
	Frame->SetRelativeLocation(FrameBase);
	Frame->SetLayer(ClayLayer::Frame);

	// 顶部栏底板（UI 稿里属于「游戏机边框」图层组，在边框下面）；没有美术图时由 HUD 画灰盒底板
	const FBox2D BarRect = FClayUILayout::Get().TopBar;
	if (BarRect.bIsValid && GreyArt::HasManifestArt(this, TEXT("UI.TopBar")))
	{
		const FVector2D BarCenter = T.ScreenToLevel(BarRect.GetCenter().X, BarRect.GetCenter().Y);
		TopBar->SetArt(GreyArt::FromManifest(this, TEXT("UI.TopBar"), [this] { return GreyArt::ConsoleFrame(this); }), BarRect.GetSize());
		TopBarBase = FVector(BarCenter.X, 390.0, BarCenter.Y);
		TopBar->SetRelativeLocation(TopBarBase);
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

	// 漂浮的小气泡只在水里有
	FRandomStream Rng(42);
	const FGreyArt BubbleArt = GreyArt::Bubble(this);
	for (int32 i = 0; i < (T.bUnderwater ? 16 : 0); ++i)
	{
		UFlatSpriteComponent* B = AddRuntimeSprite(RootComponent);
		const float Scale = Rng.FRandRange(0.5f, 1.3f);
		B->SetArt(BubbleArt, BubbleArt.Size * Scale);
		B->SetLayer(ClayLayer::BackProp);
		Bubbles.Add(B);
		BubbleState.Add(FVector4f(Rng.FRandRange(20.f, T.LevelLength - 20.f), Rng.FRandRange(18.f, 40.f), Rng.FRandRange(0.f, 10.f), Rng.FRandRange(0.f, T.LevelHeight)));
	}
}

void ABackdrop::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FClayTuning& T = FClayTuning::Get();
	// 游戏机边框、顶部栏固定在屏幕上：跟着相机走
	if (const AClayGameMode* GM = AClayGameMode::Get(this))
	{
		const FVector Scroll(GM->GetScrollX(), 0.0, 0.0);
		Frame->SetRelativeLocation(FrameBase + Scroll);
		TopBar->SetRelativeLocation(TopBarBase + Scroll);
	}
	TickLayers(DeltaSeconds);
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

namespace
{
	/** 压板触发区里压着的东西：没在回收的粘土、角色 */
	void GatherPadWeights(UBoxComponent* Pad, TArray<TWeakObjectPtr<AActor>>& Out)
	{
		Out.Reset();
		TArray<AActor*> Overlaps;
		Pad->GetOverlappingActors(Overlaps);
		for (AActor* A : Overlaps)
		{
			const AClayPiece* Piece = Cast<AClayPiece>(A);
			if ((Piece && !Piece->IsRecalling()) || Cast<AClayPlayer>(A))
			{
				Out.Add(A);
			}
		}
	}

	bool ContainsWeight(const TArray<TWeakObjectPtr<AActor>>& Weights, const AActor* Who)
	{
		return Weights.ContainsByPredicate([Who](const TWeakObjectPtr<AActor>& W) { return W.Get() == Who; });
	}

	/** 在压板上放一块额外粘土（「默认开启水泵」） */
	void SpawnBonusClay(AActor* Owner, float TopZ)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Loc(Owner->GetActorLocation().X, 0.0, TopZ + GreyArt::ClaySize(EClayShape::Block).Y * 0.5 + 0.5);
		if (AClayPiece* Piece = Owner->GetWorld()->SpawnActor<AClayPiece>(Loc, FRotator::ZeroRotator, Params))
		{
			Piece->Init(EClayShape::Block, 0.f, true, true);
			if (AClayGameMode* GM = AClayGameMode::Get(Owner))
			{
				GM->RegisterPiece(Piece);
			}
		}
	}
}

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
	Beam = CreateSprite(TEXT("Beam"), Base);
}

void APump::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	Json.TryGetStringField(TEXT("id"), Id);
	bPad = Bool(Json, TEXT("pad"), false);
	bBonusClay = Bool(Json, TEXT("bonusClay"), false);

	// 外观：带压板的水泵用黄色按钮图（决策 L19），否则是紫色喷气口；有美术图时按图的尺寸
	bArtFlow = GreyArt::HasManifestArt(this, TEXT("L1.Bubbles"));
	const TCHAR* ArtKey = bPad ? TEXT("L1.Button") : TEXT("L1.Nozzle");
	const bool bArt = GreyArt::HasManifestArt(this, ArtKey);
	const FVector2D ArtSize = bPad ? FClayLevelArt::Size(TEXT("Button"), FVector2D(110.0, 30.0)) : FClayLevelArt::Size(TEXT("Nozzle"), FVector2D(110.0, 46.0));
	Width = Num(Json, TEXT("w"), bArt ? ArtSize.X : 110.0);
	Height = Num(Json, TEXT("h"), bArt ? ArtSize.Y : 46.0);
	FlowWidth = Num(Json, TEXT("flowWidth"), bArtFlow ? FClayLevelArt::Get(TEXT("Bubbles.W"), 85.f) : FMath::Max(Width * 0.8f, 60.f));

	// "z"：底边高度（默认地面；套圈关03 的开关在玻璃管里）；"top"：水流最高到哪（默认上 1/3 的分界线）
	Bottom = Num(Json, TEXT("z"), T.FloorZ);
	FlowTop = Num(Json, TEXT("top"), T.UpperLineZ);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 500.0), 0.0, Bottom + Height * 0.5f));
	Base->SetBoxExtent(FVector(Width * 0.5f, 60.0, Height * 0.5f));

	if (bPad)
	{
		PadTrigger->SetBoxExtent(FVector(Width * 0.5f - 6.f, 50.0, 12.0));
		PadTrigger->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f + 10.f));
	}
	else
	{
		PadTrigger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (bArt)
	{
		BaseSprite->SetArt(GreyArt::FromManifest(this, ArtKey, [this] { return GreyArt::PumpBase(this, Width, Height); }), FVector2D(Width, Height));
	}
	else
	{
		BaseSprite->SetArt(GreyArt::PumpBase(this, Width, Height - 8.f));
	}
	BaseSprite->PlaceBottom(0.f, -Height * 0.5f);
	BaseSprite->SetLayer(ClayLayer::Prop);

	const float ColumnH = ColumnHeight();
	if (bArtFlow)
	{
		const FGreyArt Art = GreyArt::FromManifest(this, TEXT("L1.Bubbles"), [this] { return GreyArt::FlowBeam(this); });
		BeamArtHeight = FMath::Max(FClayLevelArt::Get(TEXT("Bubbles.H"), (float)Art.Size.Y), 1.f); // 一张图在画面上的高度（循环一次）
		Beam->SetArt(Art, FVector2D(FlowWidth, ColumnH));
	}
	else
	{
		Beam->SetArt(GreyArt::FlowBeam(this), FVector2D(FlowWidth + 30.f, ColumnH));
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
	}
	Beam->PlaceBottom(0.f, Height * 0.5f, -50.f);
	Beam->SetLayer(ClayLayer::Flow);
	Beam->SetOpacity(0.f);
	LabelOffsetZ = -(Height * 0.5f + 16.f);
}

float APump::GetTopZ() const
{
	return GetActorLocation().Z + Height * 0.5f;
}

float APump::ColumnHeight() const
{
	return FMath::Max(FlowTop - (Bottom + Height), 10.f);
}

void APump::AddButton(APumpButton* Button)
{
	Buttons.AddUnique(Button);
}

void APump::BeginPlay()
{
	Super::BeginPlay();
	if (bPad && bBonusClay)
	{
		SpawnBonusClay(this, GetTopZ());
	}
}

void APump::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const FClayTuning& T = FClayTuning::Get();
	Time += DeltaSeconds;

	bActive = false;
	if (bPad)
	{
		GatherPadWeights(PadTrigger, PadWeights);
		bActive = PadWeights.Num() > 0;
		// 按下：按钮图压扁一点（底边不动）
		PressBlend = FMath::FInterpConstantTo(PressBlend, bActive ? 1.f : 0.f, DeltaSeconds, 8.f);
		BaseSprite->SetSize(FVector2D(Width, Height * (1.f - 0.18f * PressBlend)));
		BaseSprite->PlaceBottom(0.f, -Height * 0.5f);
	}
	for (const TWeakObjectPtr<APumpButton>& B : Buttons)
	{
		bActive |= B.IsValid() && B->IsPressed();
	}
	ActiveBlend = FMath::FInterpConstantTo(ActiveBlend, bActive ? 1.f : 0.f, DeltaSeconds, 3.f);
	Beam->SetOpacity(ActiveBlend);
	// 音效（决策 A3）：直接压在泵上的按钮按下 / 弹起；水流开着时循环水声（分开的按钮在 APumpButton 里响）
	if (bActive != bSfxActive)
	{
		bSfxActive = bActive;
		if (bPad)
		{
			ClayAudio::Play(this, bActive ? TEXT("Ring.ButtonDown") : TEXT("Ring.ButtonUp"));
		}
	}
	ClayAudio::SetLoop(this, FlowLoop, TEXT("Ring.FlowLoop"), bActive);

	const float ColumnH = ColumnHeight();
	if (bArtFlow)
	{
		// 气泡向上流动：UV 的起点随时间增加，图案就向上走（贴图是循环寻址）
		const float V0 = FMath::Fmod(Time * T.FlowSpeed * 0.6f / BeamArtHeight, 1.f);
		Beam->SetUVRect(FVector2D(0.0, V0), FVector2D(1.0, V0 + ColumnH / BeamArtHeight));
		return;
	}
	for (int32 i = 0; i < Chevrons.Num(); ++i)
	{
		const float Z = FMath::Fmod(Time * T.FlowSpeed * 0.6f + i * ColumnH / Chevrons.Num(), ColumnH);
		const float Edge = FMath::Clamp(FMath::Min(Z, ColumnH - Z) / 50.f, 0.f, 1.f);
		Chevrons[i]->SetRelativeLocation(FVector(0.0, -40.0, Height * 0.5f + Z));
		Chevrons[i]->SetOpacity(ActiveBlend * Edge * 0.9f);
	}
}

bool APump::SampleFlow(const FVector& Pos, const AActor* Who, FFlowSample& Out) const
{
	if (!bActive)
	{
		return false;
	}
	// 压着按钮的物体不受这个按钮打开的水流影响（否则会把自己冲走）
	if (bPad && ContainsWeight(PadWeights, Who))
	{
		return false;
	}
	for (const TWeakObjectPtr<APumpButton>& B : Buttons)
	{
		if (B.IsValid() && B->IsPressing(Who))
		{
			return false;
		}
	}
	const FClayTuning& T = FClayTuning::Get();
	const float X = GetActorLocation().X;
	if (FMath::Abs(Pos.X - X) > FlowWidth * 0.5f || Pos.Z < GetTopZ() - 5.f || Pos.Z > FlowTop)
	{
		return false;
	}
	Out.bActive = true;
	Out.TargetVz = T.FlowSpeed * FMath::Clamp((FlowTop - Pos.Z) / T.FlowFade, 0.f, 1.f);
	Out.CenterX = X;
	return true;
}

// ============================================================================
// APumpButton
// ============================================================================

APumpButton::APumpButton()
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
}

void APumpButton::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	bArt = GreyArt::HasManifestArt(this, TEXT("L1.Button"));
	const FVector2D ArtSize = FClayLevelArt::Size(TEXT("Button"), FVector2D(110.0, 30.0));
	Width = Num(Json, TEXT("w"), bArt ? ArtSize.X : 110.0);
	Height = Num(Json, TEXT("h"), bArt ? ArtSize.Y : 30.0);
	bBonusClay = Bool(Json, TEXT("bonusClay"), false);
	const TArray<TSharedPtr<FJsonValue>>* Ids = nullptr;
	if (Json.TryGetArrayField(TEXT("pumps"), Ids))
	{
		for (const TSharedPtr<FJsonValue>& V : *Ids)
		{
			PumpIds.Add(V->AsString());
		}
	}

	// "z"：按钮底边的高度，默认在地面上（也可以放在平台上）
	const float Bottom = Num(Json, TEXT("z"), T.FloorZ);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 500.0), 0.0, Bottom + Height * 0.5f));
	Base->SetBoxExtent(FVector(Width * 0.5f, 60.0, Height * 0.5f));
	PadTrigger->SetBoxExtent(FVector(Width * 0.5f - 6.f, 50.0, 12.0));
	PadTrigger->SetRelativeLocation(FVector(0.0, 0.0, Height * 0.5f + 10.f));

	if (bArt)
	{
		BaseSprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Button"), [this] { return GreyArt::PumpPad(this, Width); }), FVector2D(Width, Height));
		PadSprite->SetVisibility(false);
	}
	else
	{
		BaseSprite->SetArt(GreyArt::PumpBase(this, Width, Height - 8.f));
		PadSprite->SetArt(GreyArt::PumpPad(this, Width - 16.f));
		PadSprite->PlaceBottom(0.f, Height * 0.5f - 10.f);
		PadSprite->SetLayer(ClayLayer::Prop - 1);
	}
	BaseSprite->PlaceBottom(0.f, -Height * 0.5f);
	BaseSprite->SetLayer(ClayLayer::Prop);
	LabelOffsetZ = -(Height * 0.5f + 16.f);
}

float APumpButton::GetTopZ() const
{
	return GetActorLocation().Z + Height * 0.5f;
}

void APumpButton::BeginPlay()
{
	Super::BeginPlay();
	if (bBonusClay)
	{
		// 「默认开启水泵」的按钮上压着的额外粘土
		SpawnBonusClay(this, GetTopZ());
	}
}

void APumpButton::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	GatherPadWeights(PadTrigger, Weights);
	if (IsPressed() != bSfxPressed)
	{
		bSfxPressed = IsPressed();
		ClayAudio::Play(this, bSfxPressed ? TEXT("Ring.ButtonDown") : TEXT("Ring.ButtonUp"));
	}

	// 按下：美术图整体压扁一点（底边不动）；灰盒压板下沉
	PressBlend = FMath::FInterpConstantTo(PressBlend, IsPressed() ? 1.f : 0.f, DeltaSeconds, 8.f);
	if (bArt)
	{
		BaseSprite->SetSize(FVector2D(Width, Height * (1.f - 0.18f * PressBlend)));
		BaseSprite->PlaceBottom(0.f, -Height * 0.5f);
	}
	else
	{
		PadSprite->PlaceBottom(0.f, Height * 0.5f - 10.f - 5.f * PressBlend);
	}
}

bool APumpButton::IsPressing(const AActor* Who) const
{
	return ContainsWeight(Weights, Who);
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
	Radius = Num(Json, TEXT("r"), FClayLevelArt::Get(TEXT("WaterBaby.Radius"), 60.f));
	Json.TryGetStringField(TEXT("content"), Content);
	RingLabel = TEXT("圆环");
	Json.TryGetStringField(TEXT("ringLabel"), RingLabel);
	KeyScale = Num(Json, TEXT("keyScale"), 0.6);
	KeyRise = Num(Json, TEXT("keyRise"), 120.0);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
	Sphere->SetSphereRadius(Radius);

	if (GreyArt::HasManifestArt(this, TEXT("L1.WaterBaby")))
	{
		Sprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.WaterBaby"), [this] { return GreyArt::WaterBaby(this, Radius); }), FVector2D(Radius * 2.f, Radius * 2.f));
	}
	else
	{
		Sprite->SetArt(GreyArt::WaterBaby(this, Radius));
	}
	BaseSize = Sprite->GetSize();
	Sprite->SetLayer(ClayLayer::Prop + 2);
	if (Content == TEXT("star"))
	{
		const bool bArt = GreyArt::HasManifestArt(this, TEXT("L1.Star"));
		ContentSprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Star"), [this] { return GreyArt::Star(this); }), bArt ? FClayLevelArt::Size(TEXT("Star"), FVector2D(42.0, 42.0)) : FVector2D(42.0, 42.0));
	}
	else if (Content == TEXT("ring"))
	{
		const float D = FClayTuning::Get().RingOuter * 2.f;
		ContentSprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Ring"), [this] { return GreyArt::Ring(this); }), FVector2D(D, D));
	}
	else if (Content == TEXT("key") && GreyArt::HasManifestArt(this, TEXT("L2.Key")))
	{
		const FGreyArt Key = GreyArt::FromManifest(this, TEXT("L2.Key"), [this] { return GreyArt::Star(this); });
		ContentSprite->SetArt(Key, Key.Size * KeyScale);
	}
	else
	{
		ContentSprite->SetVisibility(false);
	}
	ContentSprite->SetLayer(ClayLayer::Prop + 3);
	if (Content == TEXT("star") || Content == TEXT("ring") || Content == TEXT("key"))
	{
		ContentSprite->SetOpacity(0.85f);
	}
	LabelOffsetZ = -(Radius + 16.f);
}

void AWaterBaby::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	if (!bPopped)
	{
		// 软软的呼吸
		const float S = 1.f + 0.025f * FMath::Sin(Time * 2.2f);
		Sprite->SetSize(FVector2D(BaseSize.X * S, BaseSize.Y / S));
		return;
	}

	PopTime += DeltaSeconds;
	const float A = FMath::Clamp(PopTime / 0.3f, 0.f, 1.f);
	Sprite->SetSize(BaseSize * (1.f + A * 0.6f));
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
	ClayAudio::Play(this, TEXT("Ring.BubblePop"));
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
		else if (Content == TEXT("key"))
		{
			GM->SpawnKey(Pos, KeyScale, Pos.Y + KeyRise);
		}
		GM->ShowMessage(Content == TEXT("key") ? TEXT("啵！泡泡破了，钥匙浮起来了") : TEXT("啵！水宝宝被扎破了"), 1.5f);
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
	Trigger->SetSphereRadius(30.f);
	ClayCollision::MakeTrigger(Trigger);
	Sprite = CreateSprite(TEXT("Sprite"), Trigger);
	LabelOffsetZ = -44.f;
}

void ARewardStar::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	Json.TryGetStringField(TEXT("art"), ArtKey);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
}

void ARewardStar::BeginPlay()
{
	Super::BeginPlay();
	const bool bArt = GreyArt::HasManifestArt(this, ArtKey);
	FString ArtName;
	ArtKey.Split(TEXT("."), nullptr, &ArtName);
	Sprite->SetArt(GreyArt::FromManifest(this, ArtKey, [this] { return GreyArt::Star(this); }), bArt ? FClayLevelArt::Size(*ArtName, FVector2D(50.0, 50.0)) : FVector2D::ZeroVector);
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
		ClayVfx::SpawnAt(this, ClayVfx::EEffect::Collected, Clay2D::To2D(GetActorLocation())); // 决策 V2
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
	SpriteBack = CreateSprite(TEXT("SpriteBack"), Sphere);
	LabelOffsetZ = -(FClayTuning::Get().RingOuter + 14.f);
}

void ARing::BeginPlay()
{
	Super::BeginPlay();
	Home = GetActorLocation();
	const float Ro = FClayTuning::Get().RingOuter;
	Sphere->SetSphereRadius(Ro);
	const FGreyArt Art = GreyArt::FromManifest(this, TEXT("L1.Ring"), [this] { return GreyArt::Ring(this); });
	// 同一张图按上下两半显示（UV 左上为原点）
	Sprite->SetArt(Art, FVector2D(Ro * 2.f, Ro));
	Sprite->SetUVRect(FVector2D(0.0, 0.5), FVector2D(1.0, 1.0));
	Sprite->SetRelativeLocation(FVector(0.0, 0.0, -Ro * 0.5f));
	SpriteBack->SetArt(Art, FVector2D(Ro * 2.f, Ro));
	SpriteBack->SetUVRect(FVector2D(0.0, 0.0), FVector2D(1.0, 0.5));
	SpriteBack->SetRelativeLocation(FVector(0.0, 0.0, Ro * 0.5f));
	UpdateLayers();
	LabelOffsetZ = -(Ro + 14.f);
}

void ARing::UpdateLayers()
{
	const bool bThreaded = State != EState::Free;
	Sprite->SetLayer(ClayLayer::Ring);
	SpriteBack->SetLayer(bThreaded ? ClayLayer::Stick - 2 : ClayLayer::Ring);
	// 深度也放到桩（-60）后面，排序优先级相同的物件之间不会穿插
	FVector Rel = SpriteBack->GetRelativeLocation();
	Rel.Y = bThreaded ? -70.0 : 0.0;
	SpriteBack->SetRelativeLocation(Rel);
}

void ARing::SetFree(const FVector2D& Velocity)
{
	const FClayTuning& T = FClayTuning::Get();
	State = EState::Free;
	Peg = INDEX_NONE;
	UpdateLayers();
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
	UpdateLayers();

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

void ARing::SetHeld(bool bInHeld)
{
	if (bHeld == bInHeld || State != EState::Free)
	{
		return;
	}
	bHeld = bInHeld;
	if (bHeld)
	{
		Sphere->SetSimulatePhysics(false);
		Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	else
	{
		SetFree(); // 从当前位置自由下落
		ReleaseGrace = 0.f;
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

void ARing::FlyTo(const FVector2D& To, float ApexZ)
{
	if (State != EState::Free || bHeld)
	{
		return;
	}
	FlyFrom = Clay2D::To2D(GetActorLocation());
	FlyEnd = To;
	// 二次贝塞尔：控制点高度取 2 × 最高点 - 两端平均，最高点就在 ApexZ 附近
	const float Top = FMath::Max(ApexZ, (float)FMath::Max(FlyFrom.Y, FlyEnd.Y) + 40.f);
	FlyControlZ = 2.f * Top - (float)(FlyFrom.Y + FlyEnd.Y) * 0.5f;
	FlyDuration = FMath::Clamp((float)FVector2D::Distance(FlyFrom, FlyEnd) / 650.f, 0.6f, 1.4f);
	FlyTime = 0.f;
	LaunchHold = 0.f;
	Sphere->SetSimulatePhysics(false);
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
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

	if (bHeld)
	{
		return; // 被送圈平台托着：位置由平台设置
	}
	if (FlyDuration > 0.f)
	{
		FlyTime += DeltaSeconds;
		const float U = FMath::Min(FlyTime / FlyDuration, 1.f);
		const float X = FMath::Lerp((float)FlyFrom.X, (float)FlyEnd.X, U);
		const float Z = (1.f - U) * (1.f - U) * (float)FlyFrom.Y + 2.f * U * (1.f - U) * FlyControlZ + U * U * (float)FlyEnd.Y;
		SetActorLocation(FVector(X, 0.0, Z), false, nullptr, ETeleportType::TeleportPhysics);
		if (U >= 1.f)
		{
			FlyDuration = 0.f;
			SetFree(FVector2D(0.0, -80.0)); // 从桩尖上方往下落
			ReleaseGrace = 0.f;
		}
		return;
	}
	if (State == EState::Free)
	{
		const FVector Vel = Sphere->GetPhysicsLinearVelocity();
		// 撞到东西（速度一帧里变了一大截）：「圆环轻微碰撞」，撞得越狠越响
		const float Jolt = (Vel - SfxPrevVel).Size();
		if (Jolt > 220.f && SfxPrevVel.Size() > 150.f)
		{
			ClayAudio::Play(this, TEXT("Ring.Bump"), FMath::Clamp(Jolt / 900.f, 0.35f, 1.f), 1.f, 0.12f);
		}
		SfxPrevVel = Vel;
		ReleaseGrace -= DeltaSeconds;
		if (LaunchHold > 0.f)
		{
			LaunchHold -= DeltaSeconds;
			Sphere->SetPhysicsLinearVelocity(Clay2D::To3D(LaunchVelocity));
			return;
		}
		const FFlowSample Flow = GM->SampleFlow(Loc, this);
		// 有水位线的关卡（决策 K2）：水面以上掉得快，进水后变慢
		const bool bAir = T.HasWaterLine() && !T.IsWaterAt(Loc.Z);
		if (T.HasWaterLine())
		{
			Sphere->SetLinearDamping(bAir ? T.AirRingDamping : T.RingDamping);
		}
		Sphere->AddForce(GM->FlowAccel(Flow, Loc, Vel, bAir ? T.AirRingGravity : T.RingGravity), NAME_None, true);

		// 掉到地面：1 秒后回原位（决策 M10）；跷跷板的圆环回到跷跷板上（决策 K8）
		const bool bResets = T.bFallReset || T.bRingFloorReset || ResetSeesaw.IsValid();
		FloorTime = (bResets && Loc.Z - T.RingOuter < T.FloorZ + 8.f && (!ResetSeesaw.IsValid() || Vel.Size() < 60.f)) ? FloorTime + DeltaSeconds : 0.f;
		if (FloorTime > 1.f)
		{
			FloorTime = 0.f;
			if (ASeesaw* Seesaw = ResetSeesaw.Get())
			{
				Seesaw->RearmRing(this);
			}
			else
			{
				SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
				Sphere->SetPhysicsLinearVelocity(FVector::ZeroVector);
				if (bRehangAtHome)
				{
					SetHeld(true); // 套圈关03 的圆环2：回到按钮下面挂着（决策 K18）
				}
			}
			GM->ShowMessage(ResetSeesaw.IsValid() ? TEXT("圆环掉到水底，回到跷跷板上") : TEXT("圆环掉到地上，回到原来的位置"), 2.f);
			UE_LOG(LogTemp, Display, TEXT("[Ring] %s 掉到地面，回到 (%.0f, %.0f)"), *Label, GetActorLocation().X, GetActorLocation().Z);
			return;
		}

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
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Sprite = CreateSprite(TEXT("Sprite"), Root);
	Glow = CreateSprite(TEXT("Glow"), Root);
	LabelOffsetZ = 30.f;
}

void AStick::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	// 量自美术图：图高 445，球形底座的底在图片底边上方 58、球顶在 137；尖端就是图片顶边
	const float StakeScale = Num(Json, TEXT("scale"), 1.0);
	const float ImageH = FClayLevelArt::Get(TEXT("Stake.H"), 420.f) * StakeScale;
	const float BallBottom = FClayLevelArt::Get(TEXT("Stake.BallBottom"), 0.f) * StakeScale;
	const float BallTop = FClayLevelArt::Get(TEXT("Stake.BallTop"), 40.f) * StakeScale;
	const float Z = Num(Json, TEXT("z"), FClayTuning::Get().FloorZ); // 球形底座的底
	TipZ = Z - BallBottom + ImageH;
	BallTopZ = Z + BallTop - BallBottom;
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Z));

	if (GreyArt::HasManifestArt(this, TEXT("L1.Stake")))
	{
		Sprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Stake"), [this] { return GreyArt::Stick(this, 100.f); }), FClayLevelArt::Size(TEXT("Stake"), FVector2D(14.0, ImageH)) * StakeScale);
		Sprite->PlaceBottom(0.f, -BallBottom, -60.f);
	}
	else
	{
		Sprite->SetArt(GreyArt::Stick(this, TipZ - Z));
		Sprite->PlaceBottom(0.f, 0.f, -60.f);
	}
	Sprite->SetLayer(ClayLayer::Stick);

	// 外发光：原点 = 桩的底边（图片底边）；平时看不见
	const float BallR = FMath::Max((BallTop - BallBottom) * 0.5f, 8.f);
	const float Pad = 18.f;
	const float Bottom = GreyArt::HasManifestArt(this, TEXT("L1.Stake")) ? -BallBottom : 0.f;
	Glow->SetArt(GreyArt::StakeGlow(this, TipZ - Z - Bottom, (BallTop + BallBottom) * 0.5f, BallR, Pad));
	Glow->PlaceBottom(0.f, Bottom - Pad, -61.f);
	Glow->SetLayer(ClayLayer::Stick - 1);
	Glow->SetOpacity(0.f);
	HalfW = BallR;
}

void AStick::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AClayGameMode* GM = AClayGameMode::Get(this);
	if (!GM)
	{
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (GM->StakeFlashTime < 0.0)
	{
		// 角色（胶囊）碰到桩的范围：横向 = 球形底座的宽，纵向 = 球底到尖端
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const AClayPlayer* P = PC ? Cast<AClayPlayer>(PC->GetPawn()) : nullptr;
		if (P)
		{
			float Radius = 0.f, HalfHeight = 0.f;
			P->GetCapsuleComponent()->GetScaledCapsuleSize(Radius, HalfHeight);
			const FVector L = P->GetActorLocation();
			const FVector S = GetActorLocation();
			if (FMath::Abs(L.X - S.X) < HalfW + Radius && L.Z + HalfHeight > S.Z && L.Z - HalfHeight < TipZ)
			{
				GM->StakeFlashTime = Now;
				UE_LOG(LogTemp, Display, TEXT("[Stake] 第一次碰到珊瑚桩（%s），所有珊瑚桩闪一次"), *Label);
			}
		}
		return;
	}
	// 闪一次：0.9 秒内亮起再熄灭
	const float T = (float)(Now - GM->StakeFlashTime) / 0.9f;
	Glow->SetOpacity(T < 1.f ? FMath::Sin(T * PI) : 0.f);
}

void AStick::BeginPlay()
{
	Super::BeginPlay();
	if (AClayGameMode* GM = AClayGameMode::Get(this))
	{
		FPegInfo Peg;
		Peg.Owner = this;
		Peg.X = GetActorLocation().X;
		Peg.TipZ = TipZ;
		// 圆环套上后内圈落在球顶上
		Peg.RestZ = BallTopZ + FClayTuning::Get().RingInner;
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
	Body->SetRelativeRotation(FRotator(90.f, 0.f, 0.f)); // 胶囊轴转为水平；尺寸在 Configure 里按美术图设置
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
	bFlip = Bool(Json, TEXT("flip"), false);
	// 原点 = 鱼身中心。碰撞是横向胶囊，按美术图里身体的大小
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
	// "scale"：整体放大（套圈关02 的鱼当障碍，完整形态从下面过不去，决策 K2）
	Scale = Num(Json, TEXT("scale"), 1.0);
	const float HalfW = (FClayLevelArt::Get(TEXT("Fish.BodyHalfW"), 66.f) + 2.f) * Scale;
	const float HalfH = FClayLevelArt::Get(TEXT("Fish.BodyHalfH"), 30.f) * Scale;
	Body->SetCapsuleSize(HalfH, FMath::Max(HalfW, HalfH));
	LabelOffsetZ = -(HalfH + 40.f);

	const float Sign = bFlip ? -1.f : 1.f;
	if (GreyArt::HasManifestArt(this, TEXT("L1.Fish")))
	{
		Sprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Fish"), [this] { return GreyArt::Fish(this); }), FClayLevelArt::Size(TEXT("Fish"), FVector2D(200.0, 120.0)) * Scale);
		Sprite->SetRelativeLocation(FVector(Sign * FClayLevelArt::Get(TEXT("Fish.ImageOffsetX"), 0.f) * Scale, 0.0, FClayLevelArt::Get(TEXT("Fish.ImageOffsetY"), 0.f) * Scale));
	}
	else
	{
		Sprite->SetArt(GreyArt::Fish(this));
	}
	Sprite->SetFlipX(bFlip);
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
	if (!bHasRing)
	{
		return; // 不带圆环的鱼只是障碍，背鳍不当尖刺
	}
	const FClayTuning& T = FClayTuning::Get();
	const FVector Loc = GetActorLocation();
	FPegInfo Peg;
	Peg.Owner = this;
	// 背鳍尖就是尖刺（量自美术图）：圆环挂在鳍上，内圈落在鳍根
	Peg.X = Loc.X + (bFlip ? -1.f : 1.f) * FClayLevelArt::Get(TEXT("Fish.SpikeTipX"), 0.f);
	Peg.TipZ = Loc.Z + FClayLevelArt::Get(TEXT("Fish.SpikeTipY"), 75.f);
	Peg.RestZ = Loc.Z + FClayLevelArt::Get(TEXT("Fish.SpikeBaseY"), 24.f) + T.RingInner;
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
	ClayCollision::MakeSolid(Dome, ClayTags::Sticky);
	Sprite = CreateSprite(TEXT("Sprite"), Root);
	LabelOffsetZ = -95.f;
}

void AJellyfish::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	// 原点 = 伞盖中心；碰撞是一个圆，按美术图伞盖的大小
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), 0.0)));
	if (GreyArt::HasManifestArt(this, TEXT("L1.Jelly")))
	{
		Dome->SetSphereRadius(FClayLevelArt::Get(TEXT("Jelly.DomeRadius"), 36.f));
		Sprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Jelly"), [this] { return GreyArt::Jelly(this); }), FClayLevelArt::Size(TEXT("Jelly"), FVector2D(90.0, 120.0)));
		Sprite->SetRelativeLocation(FVector(0.0, 0.0, FClayLevelArt::Get(TEXT("Jelly.ImageOffsetY"), 0.f)));
	}
	else
	{
		Dome->SetSphereRadius(36.f);
		Dome->SetRelativeLocation(FVector(0.0, 0.0, 2.0));
		Sprite->SetArt(GreyArt::Jelly(this));
	}
	BaseSize = Sprite->GetSize();
	Sprite->SetLayer(ClayLayer::Prop);
	LabelOffsetZ = -(BaseSize.Y * 0.5f + 40.f);
}

void AJellyfish::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	// 只是视觉上的伸缩，碰撞保持不动，方便卡粘土
	const float S = 1.f + 0.04f * FMath::Sin(Time * 1.8f);
	Sprite->SetSize(FVector2D(BaseSize.X / S, BaseSize.Y * S));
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
	bRingReset = Bool(Json, TEXT("ringReset"), false);
	RingLabel = TEXT("圆环");
	Json.TryGetStringField(TEXT("ringLabel"), RingLabel);
	const TArray<TSharedPtr<FJsonValue>>* Launch;
	if (Json.TryGetArrayField(TEXT("launch"), Launch) && Launch->Num() == 2)
	{
		LaunchVelocity = FVector2D((*Launch)[0]->AsNumber(), (*Launch)[1]->AsNumber());
	}
	TargetX = Num(Json, TEXT("targetX"), -1.0);
	ApexZ = Num(Json, TEXT("apexZ"), 450.0);
	const float PivotZ = Num(Json, TEXT("pivotZ"), 140.0);
	SetActorLocation(FVector(Num(Json, TEXT("x"), 1390.0), 0.0, PivotZ));

	Plank->SetBoxExtent(FVector(Half, 60.0, 9.0));
	Plank->SetRelativeLocation(FVector(0.0, 0.0, 9.0));
	LipOuter->SetBoxExtent(FVector(4.0, 60.0, 12.0));
	LipOuter->SetRelativeLocation(FVector(Half - 4.0, 0.0, 9.0 + 18.0));
	// 槽的内宽跟着圆环大小（美术圆环直径 108）
	LipInner->SetBoxExtent(FVector(4.0, 60.0, 9.0));
	LipInner->SetRelativeLocation(FVector(Half - CupWidth() - 12.0, 0.0, 9.0 + 15.0));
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
			if (ARing* Ring = GM->SpawnRing(CupPosition(), RingLabel))
			{
				if (bRingReset)
				{
					Ring->ResetSeesaw = this;
				}
			}
		}
	}
}

FVector2D ASeesaw::CupPosition() const
{
	const FVector CupLocal(Half - 8.0 - CupWidth() * 0.5, 0.0, 18.0 + FClayTuning::Get().RingOuter + 2.0);
	return Clay2D::To2D(Arm->GetComponentTransform().TransformPosition(CupLocal));
}

void ASeesaw::RearmRing(ARing* Ring)
{
	// 跷跷板回到初始角度（圆环那头落下），圆环放回槽里
	Angle = TargetAngle = -MaxAngle;
	FlipTimer = 0.f;
	Arm->SetRelativeRotation(Clay2D::AngleToRot(Angle), false, nullptr, ETeleportType::TeleportPhysics);
	if (Ring)
	{
		Ring->SetActorLocation(Clay2D::To3D(CupPosition()), false, nullptr, ETeleportType::TeleportPhysics);
		Ring->SetFree();
	}
}

float ASeesaw::CupWidth() const
{
	return FClayTuning::Get().RingOuter * 2.f + 6.f;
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
	ClayAudio::Play(this, TEXT("Ring.Seesaw"));

	// 另一端槽里的圆环被弹出去
	UE_LOG(LogTemp, Display, TEXT("[Seesaw] 被砸翻 side=%.0f speed=%.0f"), Side, -Velocity.Z);
	const float Other = -Side;
	AClayGameMode* GM = AClayGameMode::Get(this);
	// "targetX"：飞向离它最近的空桩（决策 T20）
	const FPegInfo* Target = nullptr;
	if (GM && TargetX >= 0.f)
	{
		for (const FPegInfo& P : GM->GetPegs())
		{
			if (P.bGoal && !P.Occupant.IsValid() && (!Target || FMath::Abs(P.X - TargetX) < FMath::Abs(Target->X - TargetX)))
			{
				Target = &P;
			}
		}
	}
	TArray<AActor*> Overlaps;
	WeightZone->GetOverlappingActors(Overlaps, ARing::StaticClass());
	for (AActor* A : Overlaps)
	{
		ARing* Ring = Cast<ARing>(A);
		// 槽在板的这一头；板翻转时半径方向会变，所以放宽到整块板的外半边
		if (Ring && Ring->IsFree() && LeverOf(Ring->GetActorLocation()) * Other > (Target ? Half * 0.5f : Half - CupWidth() - 20.f))
		{
			if (Target)
			{
				Ring->FlyTo(FVector2D(Target->X, Target->TipZ + 12.f), ApexZ);
			}
			else
			{
				Ring->Launch(FVector2D(LaunchVelocity.X * Other, LaunchVelocity.Y));
			}
		}
	}
	if (GM)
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
	ClayCollision::MakeSolid(PlatformBox, ClayTags::Sticky);

	DoorTrigger = CreateDefaultSubobject<UBoxComponent>(TEXT("DoorTrigger"));
	DoorTrigger->SetupAttachment(Mover);
	ClayCollision::MakeTrigger(DoorTrigger);

	PlatformSprite = CreateSprite(TEXT("PlatformSprite"), Mover);
	DoorSprite = CreateSprite(TEXT("DoorSprite"), Mover);
	LabelOffsetZ = -40.f;
}

void AExitGate::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	Rise = Num(Json, TEXT("rise"), 140.0);
	bNeedStars = Bool(Json, TEXT("needStars"), false);
	Json.TryGetStringField(TEXT("openMessage"), OpenMessage);
	const bool bShowPlatform = Bool(Json, TEXT("platform"), true);
	// 原点 = 平台顶面中心。平台借用「平台」美术图（346x22），门 102x152；两者都不跟着 objectScale 缩放，否则门比主角还小
	SetActorLocation(FVector(Num(Json, TEXT("x"), 800.0), 0.0, Num(Json, TEXT("z"), 690.0)));
	const bool bPlatformArt = GreyArt::HasManifestArt(this, TEXT("L1.Platform"));
	const FVector2D Plat = bPlatformArt ? FClayLevelArt::SizeRaw(TEXT("Platform"), FVector2D(220.0, 24.0)) : FVector2D(220.0, 24.0);
	PlatformBox->SetBoxExtent(FVector(Plat.X * 0.5, 60.0, Plat.Y * 0.5));
	PlatformBox->SetRelativeLocation(FVector(0.0, 0.0, -Plat.Y * 0.5));
	PlatformSprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Platform"), [this, Plat] { return GreyArt::Platform(this, Plat.X, Plat.Y); }), Plat);
	PlatformSprite->PlaceBottom(0.f, -Plat.Y);
	PlatformSprite->SetLayer(ClayLayer::Prop);
	if (!bShowPlatform)
	{
		// 门直接立在地面上（套圈关02 的出口在水底）
		PlatformSprite->SetVisibility(false);
		PlatformBox->SetBoxExtent(FVector(1.0, 1.0, 1.0));
		PlatformBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		bNoPlatform = true;
	}

	const bool bDoorArt = GreyArt::HasManifestArt(this, TEXT("L1.Door"));
	DoorSprite->SetArt(GreyArt::FromManifest(this, TEXT("L1.Door"), [this] { return GreyArt::ExitDoor(this); }), bDoorArt ? FClayLevelArt::SizeRaw(TEXT("Door"), FVector2D(100.0, 150.0)) : FVector2D::ZeroVector);
	DoorSprite->PlaceBottom(0.f, 0.f, -20.f);
	DoorSprite->SetLayer(ClayLayer::BackProp + 1);
	const FVector2D Door = DoorSprite->GetSize();
	DoorTrigger->SetBoxExtent(FVector(FMath::Max(Door.X * 0.5 - 10.0, 20.0), 60.0, FMath::Max(Door.Y * 0.5 - 4.0, 20.0)));
	DoorTrigger->SetRelativeLocation(FVector(0.0, 0.0, Door.Y * 0.5 + 4.0));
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
	PlatformBox->SetCollisionEnabled(bSolid && !bNoPlatform ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	DoorTrigger->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void AExitGate::Open()
{
	if (!bOpen)
	{
		bOpen = true;
		OpenTime = 0.f;
		// 海底关卡的出口打开：水宝宝 + 波纹（决策 V3）
		ClayVfx::SpawnAt(this, ClayVfx::EEffect::DoorSea, Clay2D::To2D(GetActorLocation()) + FVector2D(0.0, 80.0));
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
