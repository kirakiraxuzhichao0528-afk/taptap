#include "Greybox/Level0Actors.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/ClayLevelArt.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"

// ============================================================================
// 灰盒素材（引导关专用）
// ============================================================================

namespace
{
	FGreyArt Paint(const UObject* Ctx, const FString& Key, float W, float H, const FVector2D& Pivot, TFunctionRef<void(FArtCanvas&)> Painter)
	{
		FGreyArt Art;
		Art.Size = FVector2D(W, H);
		Art.Pivot = Pivot;
		if (UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(Ctx))
		{
			Art.Texture = Sub->GetOrPaint(Key, W, H, 1.f, Painter);
		}
		return Art;
	}

	/** 没有图的家具（拖鞋、书堆、书柜、纸箱）：圆角方块 */
	FGreyArt FurnitureBox(const UObject* Ctx, float W, float H)
	{
		const FLinearColor Fill(0.62f, 0.55f, 0.72f, 1.f), Line(0.30f, 0.26f, 0.40f, 1.f);
		return Paint(Ctx, FString::Printf(TEXT("l0_box_%d_%d"), (int32)W, (int32)H), W, H, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Shape([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 1.f, H * 0.5f - 1.f), FMath::Min(10.f, FMath::Min(W, H) * 0.3f)); }, Fill, Line, 3.f);
		});
	}

	/** 台灯的暖光：中心亮、向外淡出的椭圆 */
	FGreyArt LampLight(const UObject* Ctx, float W, float H)
	{
		return Paint(Ctx, FString::Printf(TEXT("l0_light_%d_%d"), (int32)W, (int32)H), W, H, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Paint([&](const FVector2f& P)
			{
				const FVector2f D((P.X - W * 0.5f) / (W * 0.5f), (P.Y - H * 0.5f) / (H * 0.5f));
				const float A = FMath::Pow(FMath::Clamp(1.f - D.Size(), 0.f, 1.f), 1.8f) * 0.55f;
				return FLinearColor(1.f, 0.93f, 0.62f, A);
			});
		});
	}

	bool ReadVec2(const FJsonObject& Json, const TCHAR* Key, FVector2D& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Json.TryGetArrayField(Key, Arr) && Arr->Num() == 2)
		{
			Out = FVector2D((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber());
			return true;
		}
		return false;
	}

	/** 美术出的灯光（光锥、台灯光圈，「叠加」）的不透明度：100% 颜色太重，75% 也还偏重（10-21 试玩反馈） */
	constexpr float LightOpacity = 0.55f;

	/** 吊灯的光锥：上窄下宽的梯形，两边虚化，越往下越淡，底下一圈椭圆光斑（美术出图前的临时画法） */
	FGreyArt ConeLight(const UObject* Ctx, float TopW, float BottomW, float H)
	{
		const float W = BottomW + 40.f;
		return Paint(Ctx, FString::Printf(TEXT("l0_cone_%d_%d_%d"), (int32)TopW, (int32)BottomW, (int32)H), W, H, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
		{
			C.Paint([&](const FVector2f& P)
			{
				// 画布的 Y 朝上（P.Y = 0 是底边）：T = 0 是顶（灯）、1 是地板。10-19 之前写反了，光柱上宽下窄（试玩反馈「位置、长度不对」）
				const float T = FMath::Clamp(1.f - P.Y / H, 0.f, 1.f);
				const float Half = FMath::Lerp(TopW, BottomW, T) * 0.5f;
				const float Dx = FMath::Abs(P.X - W * 0.5f);
				const float Edge = FMath::Clamp((Half - Dx) / 18.f + 0.5f, 0.f, 1.f);
				float A = Edge * FMath::Lerp(0.55f, 0.32f, T);
				// 地板上的光斑
				const FVector2f E((P.X - W * 0.5f) / (BottomW * 0.55f), (P.Y - 14.f) / 26.f);
				A = FMath::Max(A, FMath::Clamp(1.f - E.Size(), 0.f, 1.f) * 0.45f);
				return FLinearColor(0.78f, 1.f, 0.9f, A);
			});
		});
	}

	AClayPlayer* GetPlayer(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AClayPlayer>(PC->GetPawn()) : nullptr;
	}
}

// ============================================================================
// AFurniture
// ============================================================================

AFurniture::AFurniture()
{
	USceneComponent* Root = CreateRoot();
	Sprite = CreateSprite(TEXT("Sprite"), Root);
}

void AFurniture::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	const FClayTuning& T = FClayTuning::Get();
	FString ArtKey;
	Json.TryGetStringField(TEXT("art"), ArtKey);
	const bool bArt = !ArtKey.IsEmpty() && GreyArt::HasManifestArt(this, ArtKey);
	FString ArtName;
	ArtKey.Split(TEXT("."), nullptr, &ArtName);

	// 显示尺寸 Size（有图时 = 图的原尺寸 × objectScale × "scale"），碰撞方块按图片像素写，Raw → Size 的比例是 K
	FVector2D Size(Num(Json, TEXT("w"), 100.0), Num(Json, TEXT("h"), 100.0));
	FVector2D Raw = Size;
	if (!ArtName.IsEmpty() && FClayLevelArt::GetRaw(*(ArtName + TEXT(".W")), 0.f) > 0.f)
	{
		Raw = FClayLevelArt::SizeRaw(*ArtName, Size);
		Size = FClayLevelArt::Size(*ArtName, Size) * Num(Json, TEXT("scale"), 1.0);
	}
	const FVector2D K(Size.X / FMath::Max(Raw.X, 1.0), Size.Y / FMath::Max(Raw.Y, 1.0));
	const float X = Num(Json, TEXT("x"), 0.0);
	const float Z = Num(Json, TEXT("z"), T.FloorZ);
	SetActorLocation(FVector(X, 0.0, Z));

	const bool bDecor = Bool(Json, TEXT("decor"), false);
	Sprite->SetArt(bArt ? GreyArt::FromManifest(this, ArtKey, [&] { return FurnitureBox(this, Size.X, Size.Y); }) : FurnitureBox(this, Size.X, Size.Y), Size);
	Sprite->PlaceBottom(0.f, 0.f, bDecor ? -200.f : -30.f);
	Sprite->SetLayer(Bool(Json, TEXT("front"), false) ? ClayLayer::FrontProp : (bDecor ? ClayLayer::BackProp : ClayLayer::Prop));
	LabelOffsetZ = Size.Y + 24.f;

	FVector2D ConeW;
	FString ConeArt;
	Json.TryGetStringField(TEXT("coneArt"), ConeArt);
	if (!ConeArt.IsEmpty() && GreyArt::HasManifestArt(this, ConeArt))
	{
		// 美术出的光锥（10-21，「叠加」图层）：原尺寸，顶边比灯的底边高 23 像素（灯泡嵌在顶上的缺口里），
		// 亮的部分比图中心偏左 8 像素，对准灯的中心
		const FGreyArt Art = GreyArt::FromManifest(this, ConeArt, [this] { return GreyArt::Background(this); });
		Cone = AddRuntimeSprite(RootComponent);
		Cone->SetBlend(EClayBlend::Overlay);
		Cone->SetArt(Art);
		Cone->SetRelativeLocation(FVector(8.0, 40.0, 23.0 - Art.Size.Y * 0.5f));
		Cone->SetLayer(ClayLayer::Fx + 5); // 美术稿里在最上层：盖住氛围层、家具和角色
		Cone->SetOpacity(LightOpacity);
	}
	else if (ReadVec2(Json, TEXT("cone"), ConeW) && Z > T.FloorZ)
	{
		const float H = Z - T.FloorZ + 20.f;
		Cone = AddRuntimeSprite(RootComponent);
		Cone->SetArt(ConeLight(this, ConeW.X, ConeW.Y, H));
		Cone->SetRelativeLocation(FVector(0.0, 40.0, -H * 0.5f + 12.f));
		Cone->SetLayer(ClayLayer::FrontProp + 2);
	}

	bCheckpoint = Bool(Json, TEXT("checkpoint"), false);
	StickyBody = (int32)Num(Json, TEXT("stickyBody"), 0.0);
	if (bDecor)
	{
		return;
	}

	TArray<FVector4> Rects;
	const TArray<TSharedPtr<FJsonValue>>* BoxArr = nullptr;
	if (Json.TryGetArrayField(TEXT("boxes"), BoxArr))
	{
		for (const TSharedPtr<FJsonValue>& V : *BoxArr)
		{
			const TArray<TSharedPtr<FJsonValue>>* R = nullptr;
			if (V->TryGetArray(R) && R->Num() == 4)
			{
				Rects.Add(FVector4((*R)[0]->AsNumber(), (*R)[1]->AsNumber(), (*R)[2]->AsNumber(), (*R)[3]->AsNumber()));
			}
		}
	}
	if (Rects.Num() == 0)
	{
		Rects.Add(FVector4(0.0, 0.0, Raw.X, Raw.Y));
	}
	for (const FVector4& R : Rects)
	{
		UBoxComponent* B = NewObject<UBoxComponent>(this);
		B->SetupAttachment(RootComponent);
		ClayCollision::MakeSolid(B, ClayTags::Sticky);
		B->SetBoxExtent(FVector((R.Z - R.X) * K.X * 0.5, 60.0, (R.W - R.Y) * K.Y * 0.5));
		B->SetRelativeLocation(FVector(-Size.X * 0.5 + (R.X + R.Z) * 0.5 * K.X, 0.0, (R.Y + R.W) * 0.5 * K.Y));
		B->RegisterComponent();
		AddInstanceComponent(B);
		Boxes.Add(B);
	}
	const FVector4& First = Rects[0];
	CheckpointPos = FVector2D(X - Size.X * 0.5 + (First.X + First.Z) * 0.5 * K.X, Z + First.W * K.Y);
}

// ============================================================================
// ATableLamp
// ============================================================================

ATableLamp::ATableLamp()
{
	PrimaryActorTick.bCanEverTick = true;
	USceneComponent* Root = CreateRoot();
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(Root);
	ClayCollision::MakeTrigger(Trigger);
	Light = CreateSprite(TEXT("Light"), Root);
	Sprite = CreateSprite(TEXT("Sprite"), Root);
}

void ATableLamp::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	// 原点 = 图片底边中心（放在床头柜顶上）
	SetActorLocation(FVector(Num(Json, TEXT("x"), 0.0), 0.0, Num(Json, TEXT("z"), FClayTuning::Get().FloorZ)));
	const FVector2D Size = FClayLevelArt::Size(TEXT("Lamp"), FVector2D(186.0, 255.0));
	Sprite->SetArt(GreyArt::FromManifest(this, TEXT("L0.Lamp"), [&] { return FurnitureBox(this, Size.X, Size.Y); }), Size);
	Sprite->PlaceBottom(0.f, 0.f, -20.f);
	Sprite->SetLayer(ClayLayer::Prop + 1);
	if (GreyArt::HasManifestArt(this, TEXT("L0.LampGlow")))
	{
		// 美术效果图（10-21）：「叠加」的一大圈暖光，盖在家具和氛围层上面；按效果图量的比例：
		// 直径 ≈ 灯高 5.5 倍（下沿刚好落到地板），圆心在灯罩中间往右上各偏一点
		const float D = Size.Y * 5.5f;
		Light->SetBlend(EClayBlend::Overlay);
		Light->SetArt(GreyArt::FromManifest(this, TEXT("L0.LampGlow"), [this] { return GreyArt::Background(this); }), FVector2D(D, D));
		Light->SetRelativeLocation(FVector(Size.X * 0.44f, 60.0, Size.Y * 1.08f));
		Light->SetLayer(ClayLayer::Fx + 5); // 美术稿里在最上层
		LightScale = LightOpacity;
	}
	else
	{
		// 灯光：以灯罩下沿（约 60% 高处）为中心的一大团暖光
		const FVector2D LightSize(Size.X * 4.f, Size.X * 3.2f);
		Light->SetArt(LampLight(this, LightSize.X, LightSize.Y));
		Light->SetRelativeLocation(FVector(0.0, -40.0, Size.Y * 0.62f));
		Light->SetLayer(ClayLayer::BackProp + 1);
	}
	Trigger->SetBoxExtent(FVector(Size.X * 0.45f, 60.0, Size.Y * 0.5f));
	Trigger->SetRelativeLocation(FVector(0.0, 0.0, Size.Y * 0.5f));
	LabelOffsetZ = Size.Y + 24.f;
}

void ATableLamp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	if (!bOff)
	{
		Light->SetOpacity((0.85f + 0.15f * FMath::Sin(Time * 2.f)) * LightScale);
		TArray<AActor*> Overlaps;
		Trigger->GetOverlappingActors(Overlaps, AClayPlayer::StaticClass());
		if (Overlaps.Num() > 0)
		{
			bOff = true;
			Light->SetOpacity(0.f);
			Sprite->SetTint(FLinearColor(0.45f, 0.45f, 0.58f, 1.f));
			if (AClayGameMode* GM = AClayGameMode::Get(this))
			{
				GM->OnLampOff();
			}
		}
	}
}

// ============================================================================
// ATutorialDirector
// ============================================================================

namespace
{
	void ReadLines(const FJsonObject& Json, const TCHAR* Key, TArray<FString>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Json.TryGetArrayField(Key, Arr))
		{
			for (const TSharedPtr<FJsonValue>& V : *Arr)
			{
				Out.Add(V->AsString());
			}
		}
	}
}

ATutorialDirector::ATutorialDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	CreateRoot();
}

void ATutorialDirector::Configure(const FJsonObject& Json)
{
	Super::Configure(Json);
	LineTime = Num(Json, TEXT("lineTime"), 2.6);
	BedDelay = Num(Json, TEXT("bedDelay"), 3.0);
	CabinetDelay = Num(Json, TEXT("cabinetDelay"), 30.0);
	Json.TryGetStringField(TEXT("fallText"), FallText);
	ReadLines(Json, TEXT("bedText"), BedText);
	ReadLines(Json, TEXT("cabinetText"), CabinetText);
	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Json.TryGetArrayField(TEXT("steps"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			const TSharedPtr<FJsonObject>* O = nullptr;
			if (V->TryGetObject(O))
			{
				FStep S;
				(*O)->TryGetStringField(TEXT("text"), S.Text);
				S.Wait = TEXT("time");
				(*O)->TryGetStringField(TEXT("wait"), S.Wait);
				S.X = (float)Num(**O, TEXT("x"), 0.0);
				Steps.Add(S);
			}
		}
	}
}

bool ATutorialDirector::IsWaitingAction() const
{
	return Queued.Num() == 0 && Steps.IsValidIndex(Step) && Steps[Step].Wait != TEXT("time");
}

void ATutorialDirector::SetStep(int32 NewStep)
{
	Step = NewStep;
	StepTime = 0.f;
	if (Steps.IsValidIndex(Step))
	{
		UE_LOG(LogTemp, Display, TEXT("[Tutorial] 第 %d 句（%s）：%s"), Step, *Steps[Step].Wait, *Steps[Step].Text);
	}
	else
	{
		UE_LOG(LogTemp, Display, TEXT("[Tutorial] 教学结束"));
	}
}

void ATutorialDirector::PushLines(const TArray<FString>& Lines)
{
	Queued.Append(Lines);
	QueuedTime = 0.f;
}

void ATutorialDirector::OnClick()
{
	if (Queued.Num() > 0)
	{
		Queued.RemoveAt(0);
		QueuedTime = 0.f;
	}
	else if (Steps.IsValidIndex(Step) && Steps[Step].Wait == TEXT("time"))
	{
		SetStep(Step + 1);
	}
}

uint32 ATutorialDirector::AllowedFor(const FString& Wait)
{
	using G = AClayGameMode;
	// 分裂相关的几句：Shift 一直能按（不小心退出了还能再进），前面几步学过的也能继续用；「旋转」那句松开鼠标不会放下
	if (Wait == TEXT("reach")) { return G::AllowMove | G::AllowJump; }
	if (Wait == TEXT("split")) { return G::AllowSplit; }
	if (Wait == TEXT("shapes")) { return G::AllowSplit | G::AllowShape; }
	if (Wait == TEXT("drag")) { return G::AllowSplit | G::AllowShape | G::AllowDrag; }
	if (Wait == TEXT("rotate")) { return G::AllowSplit | G::AllowShape | G::AllowDrag | G::AllowRotate; }
	if (Wait == TEXT("place")) { return G::AllowSplit | G::AllowShape | G::AllowDrag | G::AllowRotate | G::AllowPlace; }
	if (Wait == TEXT("recall")) { return G::AllowRecall; }
	return 0; // 旁白：全锁，点鼠标翻页
}

bool ATutorialDirector::IsStepDone(const FStep& S, AClayPlayer* P) const
{
	const AClayGameMode* GM = AClayGameMode::Get(this);
	using E = AClayGameMode::ETutorialEvent;
	if (S.Wait == TEXT("time")) { return StepTime >= LineTime; }
	if (S.Wait == TEXT("split")) { return GM->GetTutorialEventCount(E::EnterSplit) > 0; }
	if (S.Wait == TEXT("shapes"))
	{
		const uint8 All = (1 << (int32)EClayShape::Block) | (1 << (int32)EClayShape::Bar) | (1 << (int32)EClayShape::Triangle);
		return (GM->TutorialShapesSeen & All) == All;
	}
	if (S.Wait == TEXT("drag")) { return GM->GetTutorialEventCount(E::StartDrag) > 0; }
	if (S.Wait == TEXT("rotate")) { return GM->GetTutorialEventCount(E::Rotate) > 0; }
	if (S.Wait == TEXT("place")) { return GM->GetTutorialEventCount(E::Place) > 0; }
	if (S.Wait == TEXT("recall")) { return GM->GetTutorialEventCount(E::Recall) > 0; }
	if (S.Wait == TEXT("reach")) { return P->GetActorLocation().X >= S.X && P->GetCharacterMovement()->IsMovingOnGround(); }
	return StepTime >= LineTime;
}

void ATutorialDirector::UpdateCheckpoint(AClayPlayer* P)
{
	const UCharacterMovementComponent* Move = P->GetCharacterMovement();
	if (!Move->IsMovingOnGround())
	{
		return;
	}
	const AFurniture* F = Cast<AFurniture>(Move->CurrentFloor.HitResult.GetActor());
	if (F && F->IsCheckpoint() && (!bHasCheckpoint || !Checkpoint.Equals(F->GetCheckpoint(), 1.0)))
	{
		Checkpoint = F->GetCheckpoint();
		bHasCheckpoint = true;
		UE_LOG(LogTemp, Display, TEXT("[Tutorial] 检查点：%s (%.0f, %.0f)"), *F->Label, Checkpoint.X, Checkpoint.Y);
	}
}

void ATutorialDirector::RespawnFromFloor(AClayPlayer* P)
{
	AClayGameMode* GM = AClayGameMode::Get(this);
	const FVector2D Target = bHasCheckpoint ? Checkpoint : GM->GetSpawnPoint();
	GM->SendPlayerTo(P, Target); // 已放下的粘土自动收回（决策 F5）
	GM->PlayFailSfx();
	if (!FallText.IsEmpty())
	{
		GM->ShowMessage(FallText, 2.f);
	}
	UE_LOG(LogTemp, Display, TEXT("[Tutorial] 掉到地板，回到 (%.0f, %.0f)"), Target.X, Target.Y);
}

void ATutorialDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AClayGameMode* GM = AClayGameMode::Get(this);
	AClayPlayer* P = GetPlayer(GetWorld());
	if (!GM || !P)
	{
		return;
	}
	GM->TutorialAllow = AClayGameMode::AllowAll;
	if (GM->bLampOff || GM->bComplete)
	{
		GM->DialogText.Reset();
		return;
	}

	// ---- 检查点 / 掉到地板 ----
	UpdateCheckpoint(P);
	const UCharacterMovementComponent* Move = P->GetCharacterMovement();
	const float Feet = P->GetActorLocation().Z - P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (Move->IsMovingOnGround() && Feet < FClayTuning::Get().FloorZ + 4.f)
	{
		RespawnFromFloor(P);
	}

	// 剧情、转场结束后才开始
	if (Step < 0)
	{
		if (GM->IsInputBlocked())
		{
			return;
		}
		SetStep(0);
	}

	// 引导弹窗期间只放开这句要求的操作（决策 T31）
	if (Steps.IsValidIndex(Step))
	{
		GM->TutorialAllow = AllowedFor(Steps[Step].Wait);
	}

	// ---- 文本框：先显示插进来的旁白，再显示当前步骤 ----
	if (Queued.Num() > 0)
	{
		QueuedTime += DeltaSeconds;
		GM->DialogText = Queued[0];
		GM->bDialogWaitAction = false;
		if (QueuedTime >= LineTime)
		{
			Queued.RemoveAt(0);
			QueuedTime = 0.f;
		}
	}
	else if (Steps.IsValidIndex(Step))
	{
		StepTime += DeltaSeconds;
		const FStep& S = Steps[Step];
		GM->DialogText = S.Text;
		GM->bDialogWaitAction = S.Wait != TEXT("time");
		if (IsStepDone(S, P))
		{
			SetStep(Step + 1);
		}
	}
	else
	{
		GM->DialogText.Reset();
	}

	// ---- 床：动不了时一直按方向键 3 秒，提示变轻 ----
	const AFurniture* Floor = Move->IsMovingOnGround() ? Cast<AFurniture>(Move->CurrentFloor.HitResult.GetActor()) : nullptr;
	const bool bOnBed = Floor && Floor->GetStickyBody() > 0;
	const double Now = GetWorld()->GetTimeSeconds();
	if (!bBedHintShown && P->IsStuckOnQuilt() && P->StuckTryTime >= 0.0 && Now - P->StuckTryTime < 0.25)
	{
		StuckTryTime += DeltaSeconds;
		if (StuckTryTime >= BedDelay)
		{
			bBedHintShown = true;
			PushLines(BedText);
			UE_LOG(LogTemp, Display, TEXT("[Tutorial] 床上动不了的提示"));
		}
	}

	// ---- 床头：在床上能走以后 30 秒还没放过方块，提示用方块垫脚 ----
	using E = AClayGameMode::ETutorialEvent;
	if (!bCabinetHintShown && bOnBed && !P->IsStuckOnQuilt())
	{
		if (BlocksAtBed < 0)
		{
			BlocksAtBed = GM->GetTutorialEventCount(E::PlaceBlock);
		}
		BedFreeTime += DeltaSeconds;
		if (GM->GetTutorialEventCount(E::PlaceBlock) > BlocksAtBed)
		{
			bCabinetHintShown = true; // 已经在用方块了，不用提示
		}
		else if (BedFreeTime >= CabinetDelay)
		{
			bCabinetHintShown = true;
			PushLines(CabinetText);
			UE_LOG(LogTemp, Display, TEXT("[Tutorial] 床头用方块的提示"));
		}
	}
}
