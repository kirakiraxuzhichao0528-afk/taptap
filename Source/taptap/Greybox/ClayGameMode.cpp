#include "Greybox/ClayGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "TaptapGameInstance.h"
#include "Greybox/ClayHUD.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayPlayerController.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/ClayAnim.h"
#include "Greybox/ClayLevelArt.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/Level2Actors.h"
#include "Greybox/Level0Actors.h"
#include "Greybox/MusicActors.h"
#include "Greybox/Level6Actors.h"
#include "Greybox/Level7Actors.h"
#include "Greybox/GreyboxArt.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Engine/World.h"
#include "Greybox/ClayAudio.h"
#include "Greybox/ClayVfx.h"
#include "NiagaraComponent.h"
#include "UnrealClient.h"
#include "GenericPlatform/GenericPlatformMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogClayGreybox, Log, All);

AClayGameMode::AClayGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true; // 暂停菜单打开时自动测试和消息计时仍要走
	DefaultPawnClass = AClayPlayer::StaticClass();
	PlayerControllerClass = AClayPlayerController::StaticClass();
	HUDClass = AClayHUD::StaticClass();
}

AClayGameMode* AClayGameMode::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? Cast<AClayGameMode>(World->GetAuthGameMode()) : nullptr;
}

FString AClayGameMode::GetLayoutPath() const
{
	return FPaths::ProjectContentDir() / FString::Printf(TEXT("Greybox/Level%d_Layout.json"), LevelIndex);
}

// ============================================================================
// 关卡构建
// ============================================================================

void AClayGameMode::StartPlay()
{
	if (!bBuilt)
	{
		BuildLevel();
	}
	Super::StartPlay();
	SetupCamera();
	FParse::Value(FCommandLine::Get(), TEXT("GreyboxShot="), AutoShotTime);
}

void AClayGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!bBuilt)
	{
		BuildLevel();
	}
	const FClayTuning& T = FClayTuning::Get();
	const FVector Loc(SpawnPoint.X, 0.0, FMath::Max(SpawnPoint.Y, T.FloorZ) + T.BodyHeight(T.BodyMax) * 0.5f + 2.f);
	RestartPlayerAtTransform(NewPlayer, FTransform(FRotator::ZeroRotator, Loc));
}

TSharedPtr<FJsonObject> AClayGameMode::LoadLayout()
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (FFileHelper::LoadFileToString(Text, *GetLayoutPath()))
	{
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			UE_LOG(LogClayGreybox, Error, TEXT("布局 JSON 解析失败：%s"), *Reader->GetErrorMessage());
			ShowMessage(FString::Printf(TEXT("布局 JSON 解析失败：%s"), *Reader->GetErrorMessage()), 8.f);
			Root.Reset();
		}
	}
	else
	{
		UE_LOG(LogClayGreybox, Error, TEXT("找不到布局文件 %s"), *GetLayoutPath());
		ShowMessage(FString::Printf(TEXT("找不到布局文件 %s"), *GetLayoutPath()), 8.f);
	}
	return Root;
}

template<typename T>
T* AClayGameMode::SpawnLevelActor(const FVector& Location, const FJsonObject* Json)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.bDeferConstruction = true;
	T* Actor = GetWorld()->SpawnActor<T>(T::StaticClass(), FTransform(Location), Params);
	if (!Actor)
	{
		return nullptr;
	}
	if (Json)
	{
		Actor->Configure(*Json);
	}
	// 与生成时相同的变换 → 保留 Configure 里设置的位置
	Actor->FinishSpawning(FTransform(Location));
	TrackActor(Actor);
	return Actor;
}

void AClayGameMode::TrackActor(AActor* Actor)
{
	if (Actor)
	{
		LevelActors.Add(Actor);
	}
}

void AClayGameMode::BuildLevel()
{
	// 选关：命令行 -GreyboxLevel=N（只在第一次生成时读；角色在 StartPlay 之前就会生成，所以不能放在 StartPlay 里）
	if (!bLevelChosen)
	{
		bLevelChosen = true;
		// F2 从陀螺关切回来时，关卡号在打开场景的选项里（UTaptapGameInstance::OpenGreyboxLevel），优先于命令行
		// 从 3D 房间进来时打开的是关卡入口地图（LV_Ring02 之类），按地图名选关（决策 F12）
		LevelIndex = FMath::Max(UTaptapGameInstance::ResolveLevelIndex(OptionsString, LevelIndex, UGameplayStatics::GetCurrentLevelName(this, true)), 0); // 0 = 引导关
	}
	bBuilt = true;
	RingsDone = RingsTotal = StarsGot = StarsTotal = 0;
	CoinsGot = CoinsTotal = 0;
	bExitOpen = bComplete = false;
	bHasKey = bSongOff = bRockOn = false;
	FallCount = 0;
	LastGoalsDone = -1;
	// 背景音乐（决策 A4）：引导关「床引导关」、套圈关（关卡1 / 套圈关02 / 03）「套圈」；音乐关这次没有音乐文件，不放
	ClayAudio::PlayMusic(this, LevelIndex == 0 ? TEXT("BGM.Tutorial") : (LevelIndex == 1 || LevelIndex == 6 || LevelIndex == 7) ? TEXT("BGM.Ring") : nullptr);
	StakeFlashTime = -1.0;
	InteractTime = -1.0;
	FMemory::Memzero(TutorialEvents);
	TutorialShapesSeen = 0;
	TutorialAllow = AllowAll;
	DialogText.Reset();
	bDialogWaitAction = false;
	Tutorial = nullptr;
	bLampOff = false;
	IrisPhase = EIrisPhase::None;
	IrisRadius = 1.f;
	StoryStage = -1;
	StoryFinaleTime = -1.f;
	StoryStageTime = 0.f;
	IntroTimer = -1.f;
	Pegs.Reset();
	Pumps.Reset();
	PumpButtons.Reset();

	if (UGreyboxArtSubsystem* Art = UGreyboxArtSubsystem::Get(this))
	{
		Art->ReloadManifest();
	}
	FClayAnimSet::Reload();
	const TSharedPtr<FJsonObject> Root = LoadLayout();
	// HUD 位置：关卡1 在掌机边框里，关卡2 全屏（决策 U14）
	FString UILayoutPath = TEXT("Art/UILayout.json");
	if (Root.IsValid())
	{
		Root->TryGetStringField(TEXT("uiLayout"), UILayoutPath);
	}
	FClayUILayout::Reload(UILayoutPath);
	FString CompleteArt;
	if (Root.IsValid() && Root->TryGetStringField(TEXT("completeArt"), CompleteArt))
	{
		FClayUILayout::OverrideCompleteArt(CompleteArt);
	}
	// 关卡物件的美术尺寸（碰撞、尖刺、落点都按它算），要在读 tuning 之前
	FString LevelArtPath = TEXT("Art/LevelArt_L1.json");
	if (Root.IsValid())
	{
		Root->TryGetStringField(TEXT("levelArt"), LevelArtPath);
	}
	FClayLevelArt::Reload(LevelArtPath);
	// 本关覆盖的尺寸（音乐关03 的长条加长、木棍和圆环借用关卡1 的尺寸，决策 M8）
	const TSharedPtr<FJsonObject>* ArtOverride = nullptr;
	if (Root.IsValid() && Root->TryGetObjectField(TEXT("levelArtOverride"), ArtOverride))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*ArtOverride)->Values)
		{
			double V;
			if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(V))
			{
				FClayLevelArt::Override(Pair.Key, (float)V);
			}
		}
	}

	// 剧情漫画（引导关、关卡2）：美术图的格子 / 灰盒气泡的说明文字
	StoryFigure.Reset();
	StoryBubbles.Reset();
	StoryPanels.Reset();
	StoryBackground.Reset();
	StoryFigureArt.Reset();
	StoryFigureRect = FBox2D(ForceInit);
	StoryFinaleArt.Reset();
	auto ReadRect = [](const FJsonObject& Json, const TCHAR* Key, FBox2D& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Json.TryGetArrayField(Key, Arr) && Arr->Num() == 4)
		{
			Out = FBox2D(FVector2D((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber()), FVector2D((*Arr)[2]->AsNumber(), (*Arr)[3]->AsNumber()));
		}
	};
	const TSharedPtr<FJsonObject>* StoryJson = nullptr;
	if (Root.IsValid() && Root->TryGetObjectField(TEXT("story"), StoryJson))
	{
		const FJsonObject& SJ = **StoryJson;
		SJ.TryGetStringField(TEXT("figure"), StoryFigure);
		SJ.TryGetStringField(TEXT("background"), StoryBackground);
		SJ.TryGetStringField(TEXT("figureArt"), StoryFigureArt);
		ReadRect(SJ, TEXT("figureRect"), StoryFigureRect);
		SJ.TryGetStringField(TEXT("finale"), StoryFinaleArt);
		const TArray<TSharedPtr<FJsonValue>>* Bubbles = nullptr;
		if (SJ.TryGetArrayField(TEXT("bubbles"), Bubbles))
		{
			for (const TSharedPtr<FJsonValue>& V : *Bubbles)
			{
				StoryBubbles.Add(V->AsString());
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Panels = nullptr;
		if (SJ.TryGetArrayField(TEXT("panels"), Panels))
		{
			for (const TSharedPtr<FJsonValue>& V : *Panels)
			{
				const TSharedPtr<FJsonObject>* PJ = nullptr;
				if (V->TryGetObject(PJ))
				{
					FStoryPanel Panel;
					(*PJ)->TryGetStringField(TEXT("art"), Panel.Art);
					(*PJ)->TryGetStringField(TEXT("caption"), Panel.Caption);
					ReadRect(**PJ, TEXT("rect"), Panel.Rect);
					StoryPanels.Add(Panel);
				}
			}
		}
	}
	// 每关只在第一次进关时播（决策 F6、S1）；自动测试（-GreyboxTest）只在引导关播，免得挡住其他关的流程
	const bool bTestRun = FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest"));
	StoryStage = GetStoryCount() > 0 && !StoryShownLevels.Contains(LevelIndex) && (!bTestRun || LevelIndex == 0) ? 0 : -1;

	// 进关气泡（决策 S2）
	IntroArt.Reset();
	IntroText.Reset();
	IntroDuration = 5.f;
	const TSharedPtr<FJsonObject>* IntroJson = nullptr;
	if (Root.IsValid() && Root->TryGetObjectField(TEXT("intro"), IntroJson))
	{
		(*IntroJson)->TryGetStringField(TEXT("art"), IntroArt);
		(*IntroJson)->TryGetStringField(TEXT("text"), IntroText);
		IntroDuration = AGreyboxActor::Num(**IntroJson, TEXT("time"), 5.0);
	}
	if (StoryStage < 0)
	{
		StartIntro();
	}

	bRockFilter = Root.IsValid() && AGreyboxActor::Bool(*Root, TEXT("rockFilter"), false);
	RockBlend = 0.f;

	// Mission 面板内容
	Mission = FMissionInfo();
	const TSharedPtr<FJsonObject>* MissionJson = nullptr;
	if (Root.IsValid() && Root->TryGetObjectField(TEXT("mission"), MissionJson))
	{
		(*MissionJson)->TryGetStringField(TEXT("title"), Mission.Title);
		(*MissionJson)->TryGetStringField(TEXT("footer"), Mission.Footer);
		const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
		if ((*MissionJson)->TryGetArrayField(TEXT("items"), Items))
		{
			for (const TSharedPtr<FJsonValue>& V : *Items)
			{
				const TSharedPtr<FJsonObject>* ItemJson = nullptr;
				if (V->TryGetObject(ItemJson))
				{
					FMissionItem Item;
					(*ItemJson)->TryGetStringField(TEXT("line1"), Item.Line1);
					(*ItemJson)->TryGetStringField(TEXT("line2"), Item.Line2);
					(*ItemJson)->TryGetStringField(TEXT("counter"), Item.Counter);
					Mission.Items.Add(Item);
				}
			}
		}
	}
	const TSharedPtr<FJsonObject>* Tuning = nullptr;
	FClayTuning::Get().LoadFromJson(Root.IsValid() && Root->TryGetObjectField(TEXT("tuning"), Tuning) ? *Tuning : nullptr);
	const FClayTuning& T = FClayTuning::Get();

	// 背景、地面、边界
	SpawnLevelActor<ABackdrop>(FVector::ZeroVector, Root.Get());
	if (T.HasWaterLine() && !T.bUnderwater)
	{
		SpawnLevelActor<AWaterSurface>(FVector::ZeroVector); // 套圈关02 的水面（决策 K2）
	}
	auto Wall = [this](const FVector2D& Center, const FVector2D& Extent)
	{
		if (ASolidBlock* Block = SpawnLevelActor<ASolidBlock>(Clay2D::To3D(Center)))
		{
			Block->Setup(Center, Extent, false);
		}
	};
	const float Length = T.LevelLength;
	Wall(FVector2D(Length * 0.5f, T.FloorZ - 100.f), FVector2D(Length * 0.5f + 200.f, 100.f));
	Wall(FVector2D(-100.f, T.LevelHeight * 0.5f), FVector2D(100.f, T.LevelHeight));
	Wall(FVector2D(Length + 100.f, T.LevelHeight * 0.5f), FVector2D(100.f, T.LevelHeight));
	Wall(FVector2D(Length * 0.5f, T.LevelHeight + 100.f), FVector2D(Length * 0.5f + 200.f, 100.f));

	const TArray<TSharedPtr<FJsonValue>>* Objects = nullptr;
	if (Root.IsValid() && Root->TryGetArrayField(TEXT("objects"), Objects))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Objects)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (Value.IsValid() && Value->TryGetObject(Obj))
			{
				SpawnFromJson(**Obj);
			}
		}
	}
	// 按钮 → 水泵：按 "pumps" 里的 id 连接（决策 L11）
	for (const TWeakObjectPtr<APumpButton>& Button : PumpButtons)
	{
		for (const FString& Id : Button.IsValid() ? Button->GetPumpIds() : TArray<FString>())
		{
			const TWeakObjectPtr<APump>* Found = Pumps.FindByPredicate([&Id](const TWeakObjectPtr<APump>& P) { return P.IsValid() && P->GetId() == Id; });
			if (Found)
			{
				(*Found)->AddButton(Button.Get());
			}
			else
			{
				UE_LOG(LogClayGreybox, Warning, TEXT("按钮「%s」要控制的水泵 id=%s 不存在"), *Button->Label, *Id);
			}
		}
	}
	UE_LOG(LogClayGreybox, Display, TEXT("关卡已生成：%d 个物件，%d 根木棍，%d 个奖励"), LevelActors.Num(), RingsTotal, StarsTotal);
}

void AClayGameMode::SpawnFromJson(const FJsonObject& Obj)
{
	FString Type;
	Obj.TryGetStringField(TEXT("type"), Type);
	FString Content;
	Obj.TryGetStringField(TEXT("content"), Content);

	if (Type == TEXT("Spawn"))
	{
		// "z"：出生时脚底的高度（例如站在音箱上），默认地面
		SpawnPoint = FVector2D(AGreyboxActor::Num(Obj, TEXT("x"), 420.0), AGreyboxActor::Num(Obj, TEXT("z"), 0.0));
	}
	else if (Type == TEXT("Platform")) { SpawnLevelActor<ASolidBlock>(FVector::ZeroVector, &Obj); }
	// ---- 引导关 ----
	else if (Type == TEXT("Furniture")) { SpawnLevelActor<AFurniture>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Lamp")) { SpawnLevelActor<ATableLamp>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Tutorial")) { Tutorial = SpawnLevelActor<ATutorialDirector>(FVector::ZeroVector, &Obj); }
	// ---- 关卡2 ----
	else if (Type == TEXT("Speaker")) { SpawnLevelActor<ASpeaker>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("WeighSeesaw")) { SpawnLevelActor<AWeighSeesaw>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Cord")) { SpawnLevelActor<ACord>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Switch")) { SpawnLevelActor<ASwitchButton>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Key")) { SpawnLevelActor<AKeyItem>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Tuba"))
	{
		SpawnLevelActor<ATuba>(FVector::ZeroVector, &Obj);
		// 开窗大号里放着的奖励（决策 R23）：钻过管道拿到，算一个收集物
		bool bReward = false;
		StarsTotal += Obj.TryGetBoolField(TEXT("reward"), bReward) && bReward ? 1 : 0;
	}
	else if (Type == TEXT("LockedDoor")) { SpawnLevelActor<ALockedDoor>(FVector::ZeroVector, &Obj); }
	// ---- 音乐关02 / 03 ----
	else if (Type == TEXT("Mover")) { SpawnLevelActor<AMovingPlatform>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Staff")) { SpawnLevelActor<AStaffRail>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Ring"))
	{
		FString RingLabel = TEXT("圆环");
		Obj.TryGetStringField(TEXT("label"), RingLabel);
		SpawnRing(FVector2D(AGreyboxActor::Num(Obj, TEXT("x"), 0.0), AGreyboxActor::Num(Obj, TEXT("z"), 0.0)), RingLabel);
	}
	else if (Type == TEXT("Pump"))
	{
		Pumps.Add(SpawnLevelActor<APump>(FVector::ZeroVector, &Obj));
	}
	else if (Type == TEXT("PumpButton"))
	{
		PumpButtons.Add(SpawnLevelActor<APumpButton>(FVector::ZeroVector, &Obj));
	}
	else if (Type == TEXT("WaterBaby"))
	{
		SpawnLevelActor<AWaterBaby>(FVector::ZeroVector, &Obj);
		StarsTotal += Content == TEXT("star") ? 1 : 0;
	}
	else if (Type == TEXT("Star"))
	{
		SpawnLevelActor<ARewardStar>(FVector::ZeroVector, &Obj);
		++StarsTotal;
	}
	else if (Type == TEXT("Stick"))
	{
		SpawnLevelActor<AStick>(FVector::ZeroVector, &Obj);
		++RingsTotal;
	}
	else if (Type == TEXT("Fish")) { SpawnLevelActor<AFish>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Jelly")) { SpawnLevelActor<AJellyfish>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Seesaw")) { SpawnLevelActor<ASeesaw>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Exit")) { ExitGate = SpawnLevelActor<AExitGate>(FVector::ZeroVector, &Obj); }
	// ---- 套圈关02（关卡 6） ----
	else if (Type == TEXT("RingFeeder")) { SpawnLevelActor<ARingFeeder>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Pipe")) { SpawnLevelActor<APipe>(FVector::ZeroVector, &Obj); }
	// ---- 套圈关03（关卡 7） ----
	else if (Type == TEXT("Spikes")) { SpawnLevelActor<ASpikes>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("CeilingButton")) { SpawnLevelActor<ACeilingButton>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("GlassTube")) { SpawnLevelActor<AGlassTube>(FVector::ZeroVector, &Obj); }
	else if (Type == TEXT("Coin")) { SpawnLevelActor<ACoin>(FVector::ZeroVector, &Obj); ++CoinsTotal; }
	else if (Type == TEXT("CoinLine"))
	{
		// 沿折线 points 每隔 step 放一颗
		const TArray<TSharedPtr<FJsonValue>>* Points = nullptr;
		const float Step = FMath::Max(10.0, AGreyboxActor::Num(Obj, TEXT("step"), 50.0));
		TArray<FVector2D> Path;
		if (Obj.TryGetArrayField(TEXT("points"), Points))
		{
			for (const TSharedPtr<FJsonValue>& V : *Points)
			{
				const TArray<TSharedPtr<FJsonValue>>* P = nullptr;
				if (V->TryGetArray(P) && P->Num() == 2)
				{
					Path.Add(FVector2D((*P)[0]->AsNumber(), (*P)[1]->AsNumber()));
				}
			}
		}
		float Carry = 0.f;
		for (int32 i = 0; i + 1 < Path.Num(); ++i)
		{
			const FVector2D A = Path[i], B = Path[i + 1];
			const float Len = (float)FVector2D::Distance(A, B);
			float D = Carry;
			for (; D <= Len + 0.01f; D += Step)
			{
				const FVector2D Pos = FMath::Lerp(A, B, (double)(Len > 0.f ? D / Len : 0.f));
				if (ACoin* Coin = SpawnLevelActor<ACoin>(Clay2D::To3D(Pos)))
				{
					Coin->Setup(Pos);
					++CoinsTotal;
				}
			}
			Carry = D - Len;
		}
	}
	else
	{
		UE_LOG(LogClayGreybox, Warning, TEXT("未知物件类型：%s"), *Type);
	}
}

void AClayGameMode::DestroyLevel()
{
	for (const TWeakObjectPtr<AClayPiece>& P : Pieces)
	{
		if (P.IsValid()) { P->Destroy(); }
	}
	for (const TWeakObjectPtr<AActor>& A : LevelActors)
	{
		if (A.IsValid()) { A->Destroy(); }
	}
	Pieces.Reset();
	LevelActors.Reset();
	Pumps.Reset();
	PumpButtons.Reset();
	Pegs.Reset();
	ExitGate = nullptr;
	bBuilt = false;
}

void AClayGameMode::ResetLevel()
{
	DestroyLevel();
	BuildLevel();
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			PC->UnPossess();
			Pawn->Destroy();
		}
		RestartPlayer(PC);
		UpdateCamera(0.f, true);
		if (Camera)
		{
			PC->SetViewTarget(Camera);
		}
	}
	ShowMessage(TEXT("关卡已重置（已重新读取布局 JSON）"), 2.f);
}

FString AClayGameMode::LevelDisplayName(int32 Index)
{
	switch (Index)
	{
	case 0: return TEXT("引导关");
	case 4: return TEXT("音乐关02");
	case 5: return TEXT("音乐关03");
	case 6: return TEXT("套圈关02");
	case 7: return TEXT("套圈关03");
	default: return FString::Printf(TEXT("关卡 %d"), Index);
	}
}

void AClayGameMode::SwitchLevel()
{
	// 剧情顺序（决策 M1、K1、K11）：0 → 1 → 6（套圈关02）→ 7（套圈关03）→ 2 → 4 → 5 → 陀螺关（3）→ 0
	static const int32 Order[] = { 0, 1, 6, 7, 2, 4, 5 };
	constexpr int32 Count = UE_ARRAY_COUNT(Order);
	int32 Pos = INDEX_NONE;
	for (int32 i = 0; i < Count; ++i)
	{
		Pos = Order[i] == LevelIndex ? i : Pos;
	}
	// 最后一关的下一关是陀螺关：要换 GameMode，只能重新打开场景
	if (Pos == Count - 1)
	{
		UE_LOG(LogClayGreybox, Display, TEXT("[Level] 切换到陀螺关"));
		UTaptapGameInstance::OpenGreyboxLevel(this, UTaptapGameInstance::TopLevelIndex);
		return;
	}
	LevelIndex = Order[Pos + 1]; // 不在表里（Pos = -1）时回到引导关
	bLevelChosen = true; // 不再读命令行的 -GreyboxLevel
	UE_LOG(LogClayGreybox, Display, TEXT("[Level] 切换到关卡 %d"), LevelIndex);
	ResetLevel();
	ShowMessage(FString::Printf(TEXT("切换到%s（F2 切到下一关）"), *LevelDisplayName(LevelIndex)), 2.f);
}

int32 AClayGameMode::RecallAllPieces(AClayPlayer* P)
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AClayPiece>& Piece : Pieces)
	{
		if (Piece.IsValid() && P->OwnsPiece(Piece.Get()) && !Piece->IsRecalling())
		{
			Piece->BeginRecall(P);
			++Count;
		}
	}
	RefreshStuckPieces();
	return Count;
}

void AClayGameMode::SendPlayerTo(AClayPlayer* P, const FVector2D& Feet)
{
	// 已放下的粘土自动收回（决策 F5、M4）
	RecallAllPieces(P);
	const float Half = P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	P->SetActorLocation(FVector(Feet.X, 0.0, Feet.Y + Half + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
	P->GetCharacterMovement()->Velocity = FVector::ZeroVector;
}

void AClayGameMode::TickFallReset()
{
	const FClayTuning& T = FClayTuning::Get();
	if (!T.bFallReset || bComplete || GetWorld()->IsPaused())
	{
		return;
	}
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AClayPlayer* P = PC ? Cast<AClayPlayer>(PC->GetPawn()) : nullptr;
	if (!P || P->IsHanging())
	{
		return;
	}
	const UCharacterMovementComponent* Move = P->GetCharacterMovement();
	const float Feet = P->GetActorLocation().Z - P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (Move->IsMovingOnGround() && Feet < T.FloorZ + 4.f)
	{
		++FallCount;
		UE_LOG(LogClayGreybox, Display, TEXT("[Level] 掉到地面（第 %d 次，x=%.0f），回到起点"), FallCount, P->GetActorLocation().X);
		SendPlayerTo(P, SpawnPoint);
		PlayFailSfx();
		UpdateCamera(0.f, true);
		ShowMessage(TEXT("掉到地上了，回到起点（粘土都收回来了）"), 2.5f);
	}
}

void AClayGameMode::SetupCamera()
{
	const FClayTuning& T = FClayTuning::Get();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// 相机在 +Y 看向 -Y：屏幕右 = 世界 +X，屏幕上 = 世界 +Z；对准整张 1920x1080 画面的中心
	const FVector2D Center = T.ScreenCenter();
	Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(Center.X, 3000.f, Center.Y), FRotator(0.f, -90.f, 0.f), Params);
	if (!Camera)
	{
		return;
	}
	UCameraComponent* Cam = Camera->GetCameraComponent();
	Cam->SetProjectionMode(ECameraProjectionMode::Orthographic);
	Cam->SetOrthoWidth(T.ScreenWidth);
	Cam->SetAutoCalculateOrthoPlanes(false);
	Cam->SetOrthoNearClipPlane(1.f);
	Cam->SetOrthoFarClipPlane(10000.f);
	Cam->SetAspectRatio(T.ScreenWidth / T.ScreenHeight);
	Cam->SetConstraintAspectRatio(true);

	// 关掉会改变颜色的后处理，让程序绘制的颜色原样显示
	FPostProcessSettings& PP = Cam->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = T.ExposureBias + FClaySettings::Get().BrightnessExposure();
	PP.bOverride_ToneCurveAmount = true;
	PP.ToneCurveAmount = 0.f;
	PP.bOverride_ExpandGamut = true;
	PP.ExpandGamut = 0.f;
	PP.bOverride_BloomIntensity = true;
	PP.BloomIntensity = 0.f;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.f;
	PP.bOverride_SceneFringeIntensity = true;
	PP.SceneFringeIntensity = 0.f;
	PP.bOverride_LensFlareIntensity = true;
	PP.LensFlareIntensity = 0.f;
	PP.bOverride_FilmGrainIntensity = true;
	PP.FilmGrainIntensity = 0.f;
	PP.bOverride_MotionBlurAmount = true;
	PP.MotionBlurAmount = 0.f;
	PP.bOverride_LocalExposureHighlightContrastScale = true;
	PP.LocalExposureHighlightContrastScale = 1.f;
	PP.bOverride_LocalExposureShadowContrastScale = true;
	PP.LocalExposureShadowContrastScale = 1.f;
	Cam->PostProcessBlendWeight = 1.f;

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->SetViewTarget(Camera);
	}
}

// ============================================================================
// 运行时
// ============================================================================

void AClayGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	MessageTimer = FMath::Max(0.f, MessageTimer - DeltaSeconds);

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (Camera && PC->GetViewTarget() != Camera)
		{
			PC->SetViewTarget(Camera);
		}
	}
	UpdateCamera(DeltaSeconds, false);
	Pieces.RemoveAll([](const TWeakObjectPtr<AClayPiece>& P) { return !P.IsValid(); });
	TickIris(DeltaSeconds);
	TickFallReset();
	TickRockFilter(DeltaSeconds);
	TickAudio(DeltaSeconds);
	TickAutoTest(DeltaSeconds);
}

// ============================================================================
// 引导关：剧情、圆形转场、关灯（决策 F6、F8）
// ============================================================================

void AClayGameMode::NoteTutorialEvent(ETutorialEvent Event)
{
	++TutorialEvents[(int32)Event];
}

void AClayGameMode::NoteTutorialShape(EClayShape Shape)
{
	if (Shape != EClayShape::Count)
	{
		TutorialShapesSeen |= (uint8)(1 << (int32)Shape);
	}
}

ATutorialDirector* AClayGameMode::GetTutorialDirector() const
{
	return Tutorial.Get();
}

bool AClayGameMode::IsInputBlocked() const
{
	return IsStoryActive() || IrisPhase != EIrisPhase::None || bLampOff || IsIntroBlocking();
}

void AClayGameMode::StartIntro()
{
	IntroTimer = IntroText.IsEmpty() ? -1.f : 0.f;
}

bool AClayGameMode::OnUIClick()
{
	if (IsStoryActive())
	{
		// 一格一格出现；全出来以后再点一下：有特写就放大特写转场，否则圆形收缩进入关卡
		if (StoryStage < GetStoryCount())
		{
			++StoryStage;
			StoryStageTime = 0.f;
		}
		else if (!StoryFinaleArt.IsEmpty())
		{
			if (StoryFinaleTime < 0.f && IrisPhase == EIrisPhase::None)
			{
				StoryFinaleTime = 0.f;
			}
		}
		else if (IrisPhase == EIrisPhase::None)
		{
			IrisPhase = EIrisPhase::StoryClose;
			IrisTime = 0.f;
			bIrisOnPlayer = false;
		}
		return true;
	}
	if (IsIntroBlocking())
	{
		IntroTimer = IntroDuration; // 跳过：直接开始缩小
		return true;
	}
	if (ATutorialDirector* T = Tutorial.Get())
	{
		if (!DialogText.IsEmpty() && !bDialogWaitAction)
		{
			T->OnClick();
		}
	}
	return false;
}

void AClayGameMode::OnLampOff()
{
	if (bLampOff)
	{
		return;
	}
	bLampOff = true;
	DialogText.Reset();
	ClayAudio::Play(this, TEXT("UI.IrisClose"));
	IrisPhase = EIrisPhase::LampClose;
	IrisTime = 0.f;
	bIrisOnPlayer = true;
	UE_LOG(LogClayGreybox, Display, TEXT("[L0] 关灯"));
}

void AClayGameMode::TickIris(float DeltaSeconds)
{
	StoryStageTime += DeltaSeconds;
	// 特写放大到盖满画面（约 1.4 秒），直接接上黑屏 → 圆形从角色身上张开
	if (StoryFinaleTime >= 0.f)
	{
		StoryFinaleTime += DeltaSeconds;
		if (StoryFinaleTime >= StoryFinaleDuration && IrisPhase == EIrisPhase::None)
		{
			IrisPhase = EIrisPhase::StoryHold;
			IrisTime = 0.f;
			IrisRadius = 0.f;
		}
	}
	if (IntroTimer >= 0.f && !GetWorld()->IsPaused())
	{
		IntroTimer += DeltaSeconds;
		if (IntroTimer > IntroDuration + IntroShrinkTime)
		{
			IntroTimer = -1.f;
		}
	}
	if (IrisPhase == EIrisPhase::None || IrisPhase == EIrisPhase::Black)
	{
		return;
	}
	IrisTime += DeltaSeconds;
	auto Next = [this](EIrisPhase Phase) { IrisPhase = Phase; IrisTime = 0.f; };
	auto Ease = [](float A) { return FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(A, 0.f, 1.f), 2.f); };
	switch (IrisPhase)
	{
	case EIrisPhase::StoryClose:
		IrisRadius = 1.f - Ease(IrisTime / 0.9f);
		if (IrisTime >= 0.9f) { Next(EIrisPhase::StoryHold); }
		break;
	case EIrisPhase::StoryHold:
		IrisRadius = 0.f;
		if (IrisTime >= 0.4f)
		{
			// 黑屏时撤掉剧情，圆形从角色身上张开
			StoryStage = -1;
			StoryFinaleTime = -1.f;
			StoryShownLevels.Add(LevelIndex);
			bIrisOnPlayer = true;
			ClayAudio::Play(this, TEXT("UI.IrisOpen"));
			Next(EIrisPhase::StoryOpen);
		}
		break;
	case EIrisPhase::StoryOpen:
		IrisRadius = Ease(IrisTime / 0.8f);
		if (IrisTime >= 0.8f)
		{
			IrisRadius = 1.f;
			Next(EIrisPhase::None);
			StartIntro();
		}
		break;
	case EIrisPhase::LampClose:
		// 画面从外圈变黑，可视圆向主角收缩，在焦点短暂停留后完全闭合
		IrisRadius = FMath::Lerp(1.f, 0.09f, Ease(IrisTime / 1.4f));
		if (IrisTime >= 1.4f) { Next(EIrisPhase::LampHold); }
		break;
	case EIrisPhase::LampHold:
		IrisRadius = 0.09f;
		if (IrisTime >= 0.7f) { Next(EIrisPhase::LampFinal); }
		break;
	case EIrisPhase::LampFinal:
		IrisRadius = 0.09f * (1.f - Ease(IrisTime / 0.35f));
		if (IrisTime >= 0.35f)
		{
			IrisRadius = 0.f;
			Next(EIrisPhase::Black);
			CompleteLevel();
		}
		break;
	default:
		break;
	}
}

void AClayGameMode::UpdateCamera(float DeltaSeconds, bool bSnap)
{
	// 横向卷轴（决策 R2）：角色保持在屏幕中间，到两头时相机停住；单屏关卡 MaxScroll = 0，相机不动
	const FClayTuning& T = FClayTuning::Get();
	const float MaxScroll = FMath::Max(T.LevelLength - T.LevelWidth, 0.f);
	float Target = 0.f;
	if (MaxScroll > 0.f)
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr)
		{
			Target = FMath::Clamp((float)Pawn->GetActorLocation().X - T.LevelWidth * 0.5f, 0.f, MaxScroll);
		}
	}
	ScrollX = bSnap ? Target : FMath::FInterpTo(ScrollX, Target, DeltaSeconds, 6.f);
	if (Camera)
	{
		const FVector2D Center = T.ScreenCenter();
		Camera->SetActorLocation(FVector(Center.X + ScrollX, 3000.0, Center.Y));
	}
}

void AClayGameMode::ShowMessage(const FString& Text, float Duration)
{
	Message = Text;
	MessageTimer = Duration;
}

FFlowSample AClayGameMode::SampleFlow(const FVector& Pos, const AActor* Who) const
{
	FFlowSample Out;
	for (const TWeakObjectPtr<APump>& Pump : Pumps)
	{
		if (Pump.IsValid() && Pump->SampleFlow(Pos, Who, Out))
		{
			break;
		}
	}
	return Out;
}

FVector AClayGameMode::FlowAccel(const FFlowSample& Flow, const FVector& Pos, const FVector& Vel, float Gravity) const
{
	if (!Flow.bActive)
	{
		return FVector(0.0, 0.0, -Gravity);
	}
	// 水流内：抵消下沉并追随目标上升速度，同时往水柱中线收拢
	const FClayTuning& T = FClayTuning::Get();
	const float Ax = (Flow.CenterX - Pos.X) * T.FlowCentering - Vel.X * 0.5f;
	const float Az = (Flow.TargetVz - Vel.Z) * T.FlowGain;
	return FVector(Ax, 0.0, Az);
}

void AClayGameMode::RegisterPiece(AClayPiece* Piece)
{
	Pieces.AddUnique(Piece);
}

void AClayGameMode::UnregisterPiece(AClayPiece* Piece)
{
	Pieces.Remove(Piece);
}

AClayPiece* AClayGameMode::FindPieceAt(const FVector2D& Point) const
{
	for (int32 i = Pieces.Num() - 1; i >= 0; --i)
	{
		AClayPiece* P = Pieces[i].Get();
		if (P && !P->IsRecalling() && P->ContainsPoint(Point))
		{
			return P;
		}
	}
	return nullptr;
}

void AClayGameMode::RefreshStuckPieces()
{
	for (int32 Pass = 0; Pass < 6; ++Pass)
	{
		bool bChanged = false;
		for (const TWeakObjectPtr<AClayPiece>& Weak : Pieces)
		{
			AClayPiece* P = Weak.Get();
			if (!P || !P->IsStuck() || P->IsRecalling())
			{
				continue;
			}
			const AClayPiece::FPlacementTest Test = AClayPiece::TestPlacement(GetWorld(), P->GetBody(), P->GetActorLocation(), P->GetActorQuat(), { P });
			if (!Test.bSticky)
			{
				P->SetStuck(false);
				bChanged = true;
			}
		}
		if (!bChanged)
		{
			break;
		}
	}
}

int32 AClayGameMode::AddPeg(const FPegInfo& Peg)
{
	return Pegs.Add(Peg);
}

ARing* AClayGameMode::SpawnRing(const FVector2D& Pos, const FString& Label)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARing* Ring = GetWorld()->SpawnActor<ARing>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
	if (Ring)
	{
		Ring->Label = Label;
		Ring->SetFree();
		TrackActor(Ring);
	}
	return Ring;
}

void AClayGameMode::OnRingCaptured()
{
	RingsDone = 0;
	for (const FPegInfo& Peg : Pegs)
	{
		RingsDone += (Peg.bGoal && Peg.Occupant.IsValid()) ? 1 : 0;
	}
	UE_LOG(LogClayGreybox, Display, TEXT("[Ring] 套中 %d/%d（t=%.2f）"), RingsDone, RingsTotal, ElapsedTime);
	ClayAudio::Play(this, RingsTotal > 0 && RingsDone >= RingsTotal ? TEXT("Ring.AllDone") : TEXT("Ring.Score"));
	if (RingsTotal > 0 && RingsDone >= RingsTotal && !ExitGate.IsValid())
	{
		// 音乐关03：套中后钥匙出现（决策 M10）
		ShowMessage(TEXT("套中了！钥匙出现了"), 3.f);
	}
	else if (!TryOpenExit())
	{
		const bool bAllRings = RingsTotal > 0 && RingsDone >= RingsTotal;
		ShowMessage(bAllRings ? FString::Printf(TEXT("圆环都套上了！还差 %d 个奖励"), StarsTotal - StarsGot)
			: FString::Printf(TEXT("套中了！圆环 %d / %d"), RingsDone, RingsTotal), 2.f);
	}
}

bool AClayGameMode::TryOpenExit()
{
	if (bExitOpen || !ExitGate.IsValid() || RingsTotal <= 0 || RingsDone < RingsTotal)
	{
		return false;
	}
	// 套圈关02：奖励也要收齐（决策 K7）
	if (ExitGate->NeedsStars() && StarsGot < StarsTotal)
	{
		return false;
	}
	bExitOpen = true;
	ExitGate->Open();
	ShowMessage(ExitGate->GetOpenMessage(), 4.f);
	UE_LOG(LogClayGreybox, Display, TEXT("[Level] 出口出现（t=%.2f）"), ElapsedTime);
	return true;
}

void AClayGameMode::OnCoinCollected()
{
	++CoinsGot;
}

AActor* AClayGameMode::SpawnKey(const FVector2D& Pos, float Scale, float RiseToZ)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AKeyItem* Key = GetWorld()->SpawnActor<AKeyItem>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
	if (Key)
	{
		Key->Label = TEXT("钥匙");
		Key->InitFloating(Scale, RiseToZ);
		TrackActor(Key);
	}
	return Key;
}

AActor* AClayGameMode::SpawnStar(const FVector2D& Pos, const FString& Label)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARewardStar* Star = GetWorld()->SpawnActor<ARewardStar>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
	if (Star)
	{
		Star->Label = Label;
		TrackActor(Star);
	}
	return Star;
}

void AClayGameMode::OnStarCollected()
{
	++StarsGot;
	UE_LOG(LogClayGreybox, Display, TEXT("[Star] 奖励 %d/%d（t=%.2f）"), StarsGot, StarsTotal, ElapsedTime);
	PlayCollectSfx();
	if (!TryOpenExit())
	{
		ShowMessage(FString::Printf(TEXT("拿到奖励！%d / %d"), StarsGot, StarsTotal), 2.f);
	}
}

void AClayGameMode::OnExitReached()
{
	if (bExitOpen)
	{
		CompleteLevel();
	}
}

void AClayGameMode::ReturnToBedroom()
{
	const FGreyboxLevelResult Result = MakeLevelResult();
	UE_LOG(LogClayGreybox, Display, TEXT("[Flow] 返回卧室：关卡 %d，通关=%d，目标 %d / %d"), LevelIndex, bComplete ? 1 : 0, Result.GoalsDone, Result.GoalsTotal);
	UTaptapGameInstance* GI = UTaptapGameInstance::Get(this);
	const bool bHandled = GI && GI->ReturnToBedroom(Result);
	if (!bHandled)
	{
		ResetLevel();
		ShowMessage(TEXT("（不是从房间进来的，先回到关卡开头）"), 3.f);
	}
}

void AClayGameMode::FinishAutoTest()
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("RoomReturnTest")))
	{
		FPlatformMisc::RequestExit(false);
		return;
	}
	if (!bRoomReturnRequested)
	{
		bRoomReturnRequested = true;
		UE_LOG(LogClayGreybox, Display, TEXT("[Flow] 自动测试走完，回 3D 房间"));
		// 保险：90 秒还没离开关卡（没回成房间）就退出，不让测试窗口一直开着
		FTimerHandle Fallback;
		GetWorldTimerManager().SetTimer(Fallback, [] { UE_LOG(LogTemp, Warning, TEXT("[Flow] 90 秒没回到房间，测试退出")); FPlatformMisc::RequestExit(false); }, 90.f, false);
		ReturnToBedroom();
	}
}

FGreyboxLevelResult AClayGameMode::MakeLevelResult() const
{
	FGreyboxLevelResult Result;
	Result.LevelIndex = LevelIndex;
	GetGoalProgress(Result.GoalsDone, Result.GoalsTotal);
	int32 Index = 0;
	for (const FMissionItem& Item : Mission.Items)
	{
		int32 Done = 0, Total = 0;
		if (GetMissionProgress(Item.Counter, Done, Total) && Total > 0 && Done >= Total)
		{
			Result.GoalMask |= 1 << Index;
		}
		++Index;
	}
	if (Mission.Items.Num() == 0 && Result.GoalsDone > 0)
	{
		Result.GoalMask = (1 << Result.GoalsDone) - 1;
	}
	return Result;
}

void AClayGameMode::GetGoalProgress(int32& OutDone, int32& OutTotal) const
{
	OutDone = 0;
	OutTotal = 0;
	for (const FMissionItem& Item : Mission.Items)
	{
		int32 Done = 0, Total = 0;
		++OutTotal;
		if (GetMissionProgress(Item.Counter, Done, Total) && Total > 0 && Done >= Total)
		{
			++OutDone;
		}
	}
	if (OutTotal == 0)
	{
		OutTotal = 1;
		OutDone = bComplete ? 1 : 0;
	}
}

void AClayGameMode::ApplyDisplaySettings()
{
	if (Camera)
	{
		Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = FClayTuning::Get().ExposureBias + FClaySettings::Get().BrightnessExposure();
	}
}

void AClayGameMode::CompleteLevel()
{
	if (!bComplete)
	{
		bComplete = true;
		MessageTimer = 0.f; // 完成界面会盖住画面，不再弹「通关」消息
		UE_LOG(LogClayGreybox, Display, TEXT("[Level] 关卡 %d 通关（t=%.2f）"), LevelIndex, ElapsedTime);
		// 通关时先把完成的目标存进 3D 房间的进度（报告成功就存档，不用等回房间）
		if (UTaptapGameInstance* GI = UTaptapGameInstance::Get(this))
		{
			GI->ReportGoals(MakeLevelResult());
		}
	}
}

AGreyboxActor* AClayGameMode::FindActorById(const FString& Id) const
{
	if (Id.IsEmpty())
	{
		return nullptr;
	}
	for (const TWeakObjectPtr<AActor>& A : LevelActors)
	{
		AGreyboxActor* G = Cast<AGreyboxActor>(A.Get());
		if (G && G->ActorId == Id)
		{
			return G;
		}
	}
	return nullptr;
}

void AClayGameMode::OnSongOff()
{
	bSongOff = true;
	ClayAudio::Play(this, TEXT("Music.Stop"));
	ShowMessage(bRockOn ? TEXT("伤感情歌停了，摇滚乐响起来！") : TEXT("电线断了，妈妈的伤感情歌停了！"), 2.5f);
}

void AClayGameMode::OnRockOn()
{
	bRockOn = true;
	ClayAudio::Play(this, TEXT("Music.Start"));
	ShowMessage(TEXT("摇滚乐响起来了！"), 2.5f);
}

void AClayGameMode::TickRockFilter(float DeltaSeconds)
{
	// 10-19 试玩反馈「太深、太红」（决策 T37）：只做到完整效果的六成，留一点原来的颜色
	const float Target = bRockFilter && bRockOn ? 0.6f : 0.f;
	if (!Camera || RockBlend == Target)
	{
		return;
	}
	// 美术用渐变映射做的效果：先去色（只剩亮度），再乘红色——黑还是黑、亮的地方变成大红。
	// 用相机后处理的调色（去饱和 + 增益）实现，不用额外的材质；HUD 在后处理之后画，不受影响。0.8 秒渐变过去
	RockBlend = FMath::FInterpConstantTo(RockBlend, Target, DeltaSeconds, 1.f / 0.8f);
	const float A = RockBlend;
	FPostProcessSettings& PP = Camera->GetCameraComponent()->PostProcessSettings;
	PP.bOverride_ColorSaturation = true;
	PP.ColorSaturation = FVector4(1.0, 1.0, 1.0, FMath::Lerp(1.0, 0.0, A));
	PP.bOverride_ColorGain = true;
	// 增益在引擎的工作色域（AP1）里乘，换回 sRGB 时红色会把绿、蓝往下拉：绿 0.126、蓝 0.05 出来正好是效果图的红（绿≈蓝≈红的 1/9）。
	// 对比度加大，让暗部沉下去（效果图里地板是黑的、墙的上半截是深红）
	PP.ColorGain = FVector4(1.0, FMath::Lerp(1.0, 0.126, A), FMath::Lerp(1.0, 0.05, A), 1.0);
	PP.bOverride_ColorContrast = true;
	PP.ColorContrast = FVector4(1.0, 1.0, 1.0, FMath::Lerp(1.0, 1.45, A));
	// 红色通道减一点：深色（地板、横条）压成黑色（只减红色，绿、蓝本来就很小，减了会变成负数被截掉、颜色偏掉）
	PP.bOverride_ColorOffset = true;
	PP.ColorOffset = FVector4(FMath::Lerp(0.0, -0.035, A), 0.0, 0.0, 0.0);
}

void AClayGameMode::OnKeyTaken()
{
	bHasKey = true;
	PlayCollectSfx();
	ShowMessage(TEXT("拿到了钥匙！"), 2.f);
	UE_LOG(LogClayGreybox, Display, TEXT("[Level] 拿到钥匙（t=%.2f）"), ElapsedTime);
}

bool AClayGameMode::IsAutoTestGrabHeld() const
{
	static const bool bTest = FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest"));
	return AutoShotTime >= 0.f && bTest;
}

void AClayGameMode::PlayFailSfx()
{
	ClayAudio::Play(this, TEXT("Player.Fail"));
	RespawnSfxTimer = 0.45f;
}

void AClayGameMode::PlayCollectSfx()
{
	ClayAudio::Play(this, IsMusicLevel() ? TEXT("Music.Collect") : TEXT("Ring.Collect"));
}

void AClayGameMode::TickAudio(float DeltaSeconds)
{
	if (RespawnSfxTimer >= 0.f && (RespawnSfxTimer -= DeltaSeconds) < 0.f)
	{
		ClayAudio::Play(this, TEXT("Player.Respawn"));
	}
	// Mission 里多打了一个勾：「任务完成」；音乐关全部完成时换成录音机那套的「全部目标完成」（决策 A3）
	int32 Done = 0, Total = 0;
	GetGoalProgress(Done, Total);
	if (LastGoalsDone >= 0 && Done > LastGoalsDone && !Mission.Items.IsEmpty())
	{
		ClayAudio::Play(this, IsMusicLevel() && Done >= Total ? TEXT("Music.AllDone") : TEXT("UI.Objective"));
	}
	LastGoalsDone = Done;
}

void AClayGameMode::SetInteractPrompt(const FString& Text, const FVector& WorldAnchor)
{
	InteractText = Text;
	InteractAnchor = WorldAnchor;
	InteractTime = GetWorld()->GetTimeSeconds();
}

bool AClayGameMode::GetInteractPrompt(FString& OutText, FVector& OutAnchor) const
{
	if (InteractTime < 0.0 || GetWorld()->GetTimeSeconds() - InteractTime > 0.1)
	{
		return false;
	}
	OutText = InteractText;
	OutAnchor = InteractAnchor;
	return true;
}

void AClayGameMode::Interact()
{
	for (const TWeakObjectPtr<AActor>& A : LevelActors)
	{
		if (ALockedDoor* Door = Cast<ALockedDoor>(A.Get()); Door && Door->IsPlayerNear())
		{
			Door->TryOpen();
			return;
		}
	}
}

bool AClayGameMode::GetMissionProgress(const FString& Counter, int32& Done, int32& Total) const
{
	if (Counter == TEXT("rings"))
	{
		Done = RingsDone;
		Total = RingsTotal;
		return true;
	}
	if (Counter == TEXT("exit"))
	{
		Done = bComplete ? 1 : 0;
		Total = 1;
		return true;
	}
	if (Counter == TEXT("music"))
	{
		// 关卡2 任务①：关掉伤感情歌 + 打开摇滚乐
		Done = (bSongOff ? 1 : 0) + (bRockOn ? 1 : 0);
		Total = 2;
		return true;
	}
	if (Counter == TEXT("stars"))
	{
		Done = StarsGot;
		Total = StarsTotal;
		return true;
	}
	if (Counter == TEXT("lamp"))
	{
		Done = bLampOff ? 1 : 0;
		Total = 1;
		return true;
	}
	return false;
}

void AClayGameMode::GetLabeledActors(TArray<AGreyboxActor*>& Out) const
{
	for (const TWeakObjectPtr<AActor>& A : LevelActors)
	{
		AGreyboxActor* G = Cast<AGreyboxActor>(A.Get());
		if (G && !G->Label.IsEmpty())
		{
			Out.Add(G);
		}
	}
}

// ============================================================================
// 自动测试：-GreyboxShot=<秒> 截图后退出；-GreyboxTest 额外自动执行几个机关
// ============================================================================

void AClayGameMode::TickAutoTest(float DeltaSeconds)
{
	if (AutoShotTime < 0.f)
	{
		return;
	}
	const float Prev = ElapsedTime;
	ElapsedTime += DeltaSeconds;
	if (FParse::Param(FCommandLine::Get(), TEXT("VfxTest")))
	{
		// 特效检查（-VfxTest）：每个特效放两份（上排转到画面平面、下排原样），截三张图看朝向和大小
		auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
		const FString Dir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");
		// 着色器第一次用时要编译：每 1.5 秒重放一次，后面几次才截图
		if (FMath::FloorToInt(Prev / 1.5f) != FMath::FloorToInt(ElapsedTime / 1.5f))
		{
			const FVector2D C = FClayTuning::Get().ScreenCenter();
			for (int32 i = 0; i < (int32)ClayVfx::EEffect::ClayTail; ++i)
			{
				const float X = C.X - 600.f + i * 400.f;
				UNiagaraComponent* N = ClayVfx::SpawnAt(this, (ClayVfx::EEffect)i, FVector2D(X, C.Y + 200.f));
				ClayVfx::SpawnAt(this, (ClayVfx::EEffect)i, FVector2D(X, C.Y - 200.f), 3.f);
				static bool bLogged[(int32)ClayVfx::EEffect::Count] = {};
				if (N && !bLogged[i] && ElapsedTime > 10.f)
				{
					bLogged[i] = true;
					TArray<UMaterialInterface*> Used;
					N->GetUsedMaterials(Used);
					UE_LOG(LogTemp, Display, TEXT("[VfxTest] 特效 %d 用到 %d 个材质"), i, Used.Num());
					for (int32 m = 0; m < Used.Num(); ++m)
					{
						UMaterialInterface* Mat = Used[m];
						UE_LOG(LogTemp, Display, TEXT("[VfxTest] 特效 %d 材质 %d：%s（相关性 %s）"), i, m, Mat ? *Mat->GetPathName() : TEXT("null"),
							Mat && Mat->CheckMaterialUsage_Concurrent(MATUSAGE_NiagaraSprites) ? TEXT("可用于 Niagara 精灵") : TEXT("不可用"));
					}
				}
			}
		}
		// 拖尾：挂在一个绕圈走的点上
		static TWeakObjectPtr<UNiagaraComponent> Tail;
		if (!Tail.IsValid() && RootComponent)
		{
			Tail = ClayVfx::SpawnAttached(ClayVfx::EEffect::ClayTail, RootComponent);
			if (Tail.IsValid()) { Tail->SetUsingAbsoluteLocation(true); }
		}
		if (Tail.IsValid())
		{
			const FVector2D C = FClayTuning::Get().ScreenCenter();
			Tail->SetWorldLocation(FVector(C.X + 600.0 + 150.0 * FMath::Cos(ElapsedTime * 3.0), 200.0, C.Y + 150.0 * FMath::Sin(ElapsedTime * 3.0)));
		}
		for (int32 k = 0; k < 3; ++k)
		{
			if (Crossed(15.25f + k * 0.4f))
			{
				FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("shot_vfx_%d.png"), k), true, false);
			}
		}
		if (Crossed(16.6f))
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (LevelIndex == 2)
	{
		TickAutoTestLevel2(DeltaSeconds, Prev);
		return;
	}
	if (LevelIndex == 0)
	{
		TickAutoTestLevel0(DeltaSeconds, Prev);
		return;
	}
	if (LevelIndex == 4 || LevelIndex == 5)
	{
		TickAutoTestMusic(DeltaSeconds, Prev);
		return;
	}
	if (LevelIndex == 6)
	{
		TickAutoTestRing02(DeltaSeconds, Prev);
		return;
	}
	if (LevelIndex == 7)
	{
		TickAutoTestRing03(DeltaSeconds, Prev);
		return;
	}
	auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
	const bool bScenario = FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest")) && LevelIndex == 1;
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");

	auto Spawn = [this](EClayShape Shape, const FVector2D& Pos, bool bStuck) -> AClayPiece*
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
		if (Piece)
		{
			Piece->Init(Shape, 0.f, bStuck, false);
			RegisterPiece(Piece);
		}
		return Piece;
	};

	if (bScenario && Crossed(1.0f))
	{
		UE_LOG(LogClayGreybox, Display, TEXT("[Test] 扎水宝宝A / 压水泵A / 扎圆环水宝宝 / 砸跷跷板"));
		// 坐标对应 Level1_Layout.json（objectScale 0.65）：水宝宝A 顶部上方 / 水泵A 按钮上 / 圆环水宝宝顶部上方 / 跷跷板翘起的左端上方
		Spawn(EClayShape::Triangle, FVector2D(180.0, 172.6 + 52.3 + 60.0), false);
		Spawn(EClayShape::Block, FVector2D(480.0, 26.65 + GreyArt::ClaySize(EClayShape::Block).Y * 0.5 + 0.5), true);
		Spawn(EClayShape::Triangle, FVector2D(790.0, 480.0 + 52.3 + 55.0), false);
		SmashBlock = Spawn(EClayShape::Block, FVector2D(1240.0, 330.0), false);
	}
	// 砸跷跷板的方块：翻转后拿走，不让它滑到「水泵按钮」上把圆环3 吹走（玩家砸完也会收回）
	if (bScenario && Crossed(1.7f) && SmashBlock.IsValid())
	{
		SmashBlock->Destroy();
	}
	if (bScenario && Crossed(AutoShotTime + 0.5f))
	{
		// 回收「默认开启水泵」上的额外粘土 → 水流关闭，圆环2 落下
		AClayPlayer* Player = Cast<AClayPlayer>(GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr);
		for (const TWeakObjectPtr<AClayPiece>& P : Pieces)
		{
			if (P.IsValid() && P->IsBonus() && Player)
			{
				P->BeginRecall(Player);
				RefreshStuckPieces();
				UE_LOG(LogClayGreybox, Display, TEXT("[Test] 回收额外粘土"));
			}
		}
	}
	// 角色浮力分层：分裂 2 块 → 下 2/3 漂浮；分裂 3 块 → 浮到上 1/3
	if (bScenario && (Crossed(AutoShotTime + 1.5f) || Crossed(AutoShotTime + 4.f)))
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr))
		{
			// 测试用：直接黏在右上角的空处，不影响任何机关
			static const FVector2D Spots[4] = { FVector2D(1240.0, 725.0), FVector2D(1335.0, 725.0), FVector2D(1430.0, 725.0), FVector2D(1430.0, 630.0) };
			const int32 TargetSplits = Crossed(AutoShotTime + 1.5f) ? 2 : 3;
			for (int32 Guard = 0; Guard < 4 && ClayPawn->Splits() < TargetSplits && ClayPawn->CanSplit(); ++Guard)
			{
				const FVector2D Pos = Spots[FMath::Clamp(ClayPawn->GetPieceCount(), 0, 3)];
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params))
				{
					Piece->Init(EClayShape::Block, 0.f, true, false);
					RegisterPiece(Piece);
					ClayPawn->OnPiecePlaced(Piece);
				}
			}
			UE_LOG(LogClayGreybox, Display, TEXT("[Test] 本体分裂 %d 块（共放出 %d 块，临时粘土剩 %d）"), ClayPawn->Splits(), ClayPawn->GetPieceCount(), ClayPawn->GetTempLeft());
		}
	}
	// 推圆环：圆环2 被水流顶出鱼刺后停在分界线，角色从左边推它；推过 x=520 就松手，让它自己沉到木棍1 上
	if (bScenario && ElapsedTime >= AutoShotTime + 2.0f && ElapsedTime < AutoShotTime + 3.0f)
	{
		APlayerController* PushPC = GetWorld()->GetFirstPlayerController();
		if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(PushPC ? PushPC->GetPawn() : nullptr))
		{
			if (Crossed(AutoShotTime + 2.0f))
			{
				ClayPawn->SetActorLocation(FVector(380.0, 0.0, 525.0), false, nullptr, ETeleportType::TeleportPhysics);
				bPushReleased = false;
			}
			for (const TWeakObjectPtr<AActor>& A : LevelActors)
			{
				if (const ARing* Ring = Cast<ARing>(A.Get()); Ring && Ring->Label == TEXT("圆环2") && Ring->GetActorLocation().X > 520.f)
				{
					bPushReleased = true;
				}
			}
			if (!bPushReleased)
			{
				ClayPawn->MoveInput(1.f);
			}
		}
	}
	if (bScenario && ElapsedTime >= AutoShotTime + 1.9f && ElapsedTime < AutoShotTime + 4.5f && FMath::FloorToInt(Prev * 4.f) != FMath::FloorToInt(ElapsedTime * 4.f))
	{
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			if (const ARing* Ring = Cast<ARing>(A.Get()); Ring && Ring->Label == TEXT("圆环2"))
			{
				const APlayerController* PushPC = GetWorld()->GetFirstPlayerController();
				const APawn* P = PushPC ? PushPC->GetPawn() : nullptr;
				UE_LOG(LogClayGreybox, Display, TEXT("[Push] t=%.2f 圆环2 state=%d pos=(%.0f, %.0f) vel=(%.0f, %.0f)  角色=(%.0f, %.0f)"), ElapsedTime, (int32)Ring->GetState(),
					Ring->GetActorLocation().X, Ring->GetActorLocation().Z, Ring->GetVelocity2D().X, Ring->GetVelocity2D().Y, P ? P->GetActorLocation().X : 0.f, P ? P->GetActorLocation().Z : 0.f);
			}
		}
	}
	// 出口流程：把圆环1 直接挂到空着的木棍上 → 出口升起 → 角色漂到门口
	if (bScenario && Crossed(AutoShotTime + 5.f))
	{
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			ARing* Ring = Cast<ARing>(A.Get());
			if (Ring && Ring->GetState() != ARing::EState::OnStick)
			{
				for (int32 i = 0; i < Pegs.Num(); ++i)
				{
					if (Pegs[i].bGoal && !Pegs[i].Occupant.IsValid())
					{
						Ring->AttachToPeg(i, true);
						break;
					}
				}
			}
		}
	}
	if (bScenario && Crossed(AutoShotTime + 8.f))
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (APawn* ClayPawn = PC ? PC->GetPawn() : nullptr)
		{
			ClayPawn->SetActorLocation(FVector(1050.0, 0.0, 675.0), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	// 操作改版：分裂轮盘、暂停菜单截图
	if (bScenario)
	{
		APlayerController* FirstPC = GetWorld()->GetFirstPlayerController();
		if (AClayPlayerController* ClayPC = Cast<AClayPlayerController>(FirstPC))
		{
			if (Crossed(AutoShotTime + 2.5f)) { ClayPC->DebugEnterSplit(2); }
			if (Crossed(AutoShotTime + 2.6f)) { ClayPC->DebugShowPreview(FVector2D(275.0, 120.3 + GreyArt::ClaySize(EClayShape::Block).Y * 0.5 + 1.0), EClayShape::Block); }
			if (Crossed(AutoShotTime + 2.8f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_wheel.png"), true, false); }
			if (Crossed(AutoShotTime + 3.0f)) { ClayPC->DebugEnterSplit(-1); }
			// 变形动画：先出方块，再在显示着的时候换成长条 / 三角（播「方块变长条 / 三角」），各截播到一半的一张，三角再截播完的一张。
			// 方块从小球变出来播到一半就是上面的 shot_wheel。
			// 只在加 -MorphShots 时截：连续截图会卡帧、拖慢物理，圆环2 会来不及在第 9 秒前沉到木棍上
			if (FParse::Param(FCommandLine::Get(), TEXT("MorphShots")))
			{
				const FVector2D At(330.0, 330.0);
				if (Crossed(AutoShotTime + 3.1f)) { ClayPC->DebugShowPreview(At, EClayShape::Block); }
				if (Crossed(AutoShotTime + 3.5f)) { ClayPC->DebugShowPreview(At, EClayShape::Bar); }
				if (Crossed(AutoShotTime + 3.64f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_morph_bar.png"), true, false); }
				if (Crossed(AutoShotTime + 3.9f)) { ClayPC->DebugShowPreview(At, EClayShape::Block); }
				if (Crossed(AutoShotTime + 4.3f)) { ClayPC->DebugShowPreview(At, EClayShape::Triangle); }
				if (Crossed(AutoShotTime + 4.45f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_morph_tri.png"), true, false); }
				if (Crossed(AutoShotTime + 4.8f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_morph_end.png"), true, false); }
				if (Crossed(AutoShotTime + 4.95f)) { ClayPC->DebugEnterSplit(-1); }
			}
			// 暂停菜单截图放在三个圆环都套上之后，暂停不影响圆环测试
			if (Crossed(AutoShotTime + 5.2f)) { ClayPC->DebugSetMenu(true); }
			if (Crossed(AutoShotTime + 5.35f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_menu.png"), true, false); }
			// 截图请求同一时间只能有一个，间隔开
			if (Crossed(AutoShotTime + 5.45f)) { ClayPC->DebugSetMenuPage(AClayPlayerController::EMenuPage::Settings, 4); }
			if (Crossed(AutoShotTime + 5.6f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_settings.png"), true, false); }
			if (Crossed(AutoShotTime + 5.75f)) { ClayPC->DebugSetMenuPage(AClayPlayerController::EMenuPage::ConfirmQuit, 1); }
			if (Crossed(AutoShotTime + 5.9f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_confirm.png"), true, false); }
			if (Crossed(AutoShotTime + 6.05f)) { ClayPC->DebugSetMenu(false); }
		}
	}
	// 主角动画截图：起跳 / 空中 / 分裂转换
	if (bScenario)
	{
		APlayerController* AnimPC = GetWorld()->GetFirstPlayerController();
		if (AClayPlayer* ClayPawn = Cast<AClayPlayer>(AnimPC ? AnimPC->GetPawn() : nullptr))
		{
			if (Crossed(AutoShotTime - 2.4f)) { ClayPawn->JumpInput(); }
			if (Crossed(AutoShotTime - 2.25f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_jump.png"), true, false); }
			if (Crossed(AutoShotTime + 1.6f)) { FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_split.png"), true, false); }
			// 钻平台：在吸收额外粘土之前，分裂 2 块（状态 3，高 100）从右边走进低矮平台下方（空隙 106），再收回
			// 两块粘土临时放在右上角空处，不影响任何机关
			if (Crossed(AutoShotTime - 1.6f))
			{
				for (int32 i = 0; i < 2; ++i)
				{
					FActorSpawnParameters Params;
					Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(FVector(1240.0 + i * 95.0, 0.0, 725.0), FRotator::ZeroRotator, Params))
					{
						Piece->Init(EClayShape::Block, 0.f, true, false);
						RegisterPiece(Piece);
						ClayPawn->OnPiecePlaced(Piece);
					}
				}
				ClayPawn->SetActorLocation(FVector(380.0, 0.0, 60.0), false, nullptr, ETeleportType::TeleportPhysics);
			}
			if (ElapsedTime > AutoShotTime - 1.6f && ElapsedTime < AutoShotTime - 0.4f)
			{
				ClayPawn->MoveInput(-1.f);
				if (FMath::FloorToInt(Prev * 5.f) != FMath::FloorToInt(ElapsedTime * 5.f))
				{
					const UCharacterMovementComponent* CM = ClayPawn->GetCharacterMovement();
					UE_LOG(LogClayGreybox, Display, TEXT("[Under] t=%.2f x=%.0f z=%.0f v=(%.0f,%.0f) mode=%d maxspeed=%.0f"), ElapsedTime, ClayPawn->GetActorLocation().X, ClayPawn->GetActorLocation().Z, CM->Velocity.X, CM->Velocity.Z, (int32)CM->MovementMode.GetValue(), CM->GetMaxSpeed());
				}
			}
			if (Crossed(AutoShotTime - 0.4f))
			{
				UE_LOG(LogClayGreybox, Display, TEXT("[Test] 钻平台：状态 %d 位置=(%.0f, %.0f) 半高=%.0f（平台右缘 x=327，下沿 z=106）"), ClayPawn->GetBody(), ClayPawn->GetActorLocation().X, ClayPawn->GetActorLocation().Z, ClayPawn->GetSimpleCollisionHalfHeight());
				FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_under.png"), true, false);
			}
			if (Crossed(AutoShotTime - 0.35f))
			{
				for (const TWeakObjectPtr<AClayPiece>& P : Pieces)
				{
					if (P.IsValid() && !P->IsBonus() && ClayPawn->OwnsPiece(P.Get()))
					{
						P->BeginRecall(ClayPawn);
					}
				}
			}
		}
	}
	if (Crossed(AutoShotTime))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_1.png"), true, false);
	}
	if (bScenario && Crossed(AutoShotTime + 3.95f))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_2.png"), true, false);
	}
	if (bScenario && Crossed(AutoShotTime + 7.f))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_3.png"), true, false);
	}
	if (bScenario && Crossed(AutoShotTime + 9.f))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_4.png"), true, false);
	}
	// 珊瑚桩第一次被碰到时闪一下：把角色放到木棍3 旁边，闪到最亮时截图
	if (bScenario && Crossed(AutoShotTime + 9.3f))
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (APawn* Pawn = PC ? PC->GetPawn() : nullptr)
		{
			Pawn->SetActorLocation(FVector(1030.0, 0.0, 200.0), false, nullptr, ETeleportType::TeleportPhysics);
		}
	}
	if (bScenario && Crossed(AutoShotTime + 9.75f))
	{
		FScreenshotRequest::RequestScreenshot(Dir / TEXT("shot_stake.png"), true, false);
	}
	if (FMath::FloorToInt(Prev) != FMath::FloorToInt(ElapsedTime))
	{
		for (const TWeakObjectPtr<AActor>& A : LevelActors)
		{
			if (const ARing* Ring = Cast<ARing>(A.Get()))
			{
				UE_LOG(LogClayGreybox, Display, TEXT("[Test] t=%.0f %s state=%d pos=(%.0f, %.0f)"), ElapsedTime, *Ring->Label, (int32)Ring->GetState(), Ring->GetActorLocation().X, Ring->GetActorLocation().Z);
			}
		}
		FString PumpStates;
		for (const TWeakObjectPtr<APump>& Pump : Pumps)
		{
			if (Pump.IsValid())
			{
				PumpStates += FString::Printf(TEXT(" %s=%d"), *Pump->Label, Pump->IsActive() ? 1 : 0);
			}
		}
		UE_LOG(LogClayGreybox, Display, TEXT("[Test] t=%.0f rings=%d/%d stars=%d/%d exit=%d 水泵:%s"), ElapsedTime, RingsDone, RingsTotal, StarsGot, StarsTotal, bExitOpen ? 1 : 0, *PumpStates);
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (const AClayPlayer* ClayPawn = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr))
		{
			UE_LOG(LogClayGreybox, Display, TEXT("[Test] t=%.0f player splits=%d body=%d/%d temp=%d z=%.0f"), ElapsedTime, ClayPawn->Splits(), ClayPawn->GetBody(), ClayPawn->GetBodyMax(), ClayPawn->GetTempLeft(), ClayPawn->GetActorLocation().Z);
		}
	}
	if (Crossed(AutoShotTime + (bScenario ? 10.f : 1.5f)))
	{
		if (UGreyboxArtSubsystem* Art = UGreyboxArtSubsystem::Get(this))
		{
			Art->ExportAll(FPaths::ProjectSavedDir() / TEXT("GreyboxArt"));
		}
		FinishAutoTest();
	}
}

// ============================================================================
// 关卡2 自动测试：从出生点一路通关（-GreyboxLevel=2 -GreyboxShot=1 -GreyboxTest）
// 按阶段推进，每个阶段有超时；需要精确操作的地方（平台跳跃、落进喇叭口）超时后用传送补上，并在日志里注明
// ============================================================================

void AClayGameMode::TickAutoTestLevel2(float DeltaSeconds, float Prev)
{
	auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");
	auto Shot = [&](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(Dir / Name, true, false); };
	if (!FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest")))
	{
		// 只截图：先一格一格点完剧情漫画（每格截一张），再截进关气泡和缩小中的气泡（决策 S1～S3）
		if (ElapsedTime < AutoShotTime)
		{
			return;
		}
		L2StageTime += DeltaSeconds;
		if (IsStoryActive() || IrisPhase != EIrisPhase::None)
		{
			if (L2StageTime > 0.7f && IrisPhase == EIrisPhase::None && StoryFinaleTime < 0.f)
			{
				Shot(*FString::Printf(TEXT("shot_l2_story%d.png"), StoryStage));
				OnUIClick();
				L2StageTime = 0.f;
			}
			if (StoryFinaleTime >= 0.f && StoryFinaleTime - DeltaSeconds < 0.6f && StoryFinaleTime >= 0.6f)
			{
				Shot(TEXT("shot_l2_story_finale.png"));
			}
			L2Stage = 0;
			return;
		}
		if (L2Stage == 0)
		{
			L2Stage = 1;
			L2StageTime = 0.f;
		}
		if (L2Stage == 1 && L2StageTime > 1.f)
		{
			Shot(TEXT("shot_l2_intro.png"));
			L2Stage = 2;
		}
		if (L2Stage == 2 && IntroTimer > IntroDuration + IntroShrinkTime * 0.5f)
		{
			Shot(TEXT("shot_l2_intro_shrink.png"));
			L2Stage = 3;
			L2StageTime = 0.f;
		}
		if (L2Stage == 3 && L2StageTime > 1.f)
		{
			Shot(TEXT("shot_l2_start.png"));
			L2Stage = 4;
			L2StageTime = 0.f;
		}
		if (L2Stage == 4 && L2StageTime > 0.5f)
		{
			FinishAutoTest();
		}
		return;
	}
	if (Crossed(AutoShotTime))
	{
		Shot(TEXT("shot_l2_start.png"));
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AClayPlayer* P = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr);
	if (!P || ElapsedTime < AutoShotTime + 0.2f)
	{
		return;
	}
	UCharacterMovementComponent* Move = P->GetCharacterMovement();
	const FVector Loc = P->GetActorLocation();
	const bool bGround = Move->IsMovingOnGround();
	L2StageTime += DeltaSeconds;

	auto Next = [&](int32 Stage, const TCHAR* Note)
	{
		UE_LOG(LogClayGreybox, Display, TEXT("[L2] 阶段 %d → %d：%s（t=%.2f 角色=(%.0f, %.0f) 本体=%d）"), L2Stage, Stage, Note, ElapsedTime, Loc.X, Loc.Z, P->GetBody());
		L2Stage = Stage;
		L2StageTime = 0.f;
	};
	auto Place = [&](const FVector2D& Pos)
	{
		if (!P->CanSplit())
		{
			UE_LOG(LogClayGreybox, Warning, TEXT("[L2] 不能再分裂了，跳过 (%.0f, %.0f)"), Pos.X, Pos.Y);
			return;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params))
		{
			Piece->Init(EClayShape::Block, 0.f, true, false);
			RegisterPiece(Piece);
			P->OnPiecePlaced(Piece);
		}
	};
	// 回收：只回收在回收范围内的（和玩家操作一样）
	auto RecallInRange = [&]()
	{
		int32 Count = 0;
		for (const TWeakObjectPtr<AClayPiece>& Piece : Pieces)
		{
			if (Piece.IsValid() && P->OwnsPiece(Piece.Get()) && !Piece->IsRecalling()
				&& FVector2D::Distance(Piece->GetPos2D(), Clay2D::To2D(Loc)) <= FClayTuning::Get().PlaceRange)
			{
				Piece->BeginRecall(P);
				++Count;
			}
		}
		RefreshStuckPieces();
		return Count;
	};
	auto Teleport = [&](const FVector2D& Pos, const TCHAR* Why)
	{
		UE_LOG(LogClayGreybox, Warning, TEXT("[L2] 用传送补上：%s → (%.0f, %.0f)"), Why, Pos.X, Pos.Y);
		P->SetActorLocation(Clay2D::To3D(Pos), false, nullptr, ETeleportType::TeleportPhysics);
		Move->Velocity = FVector::ZeroVector;
	};
	if (FMath::FloorToInt(Prev * 4.f) != FMath::FloorToInt(ElapsedTime * 4.f))
	{
		UE_LOG(LogClayGreybox, Display, TEXT("[L2] t=%.2f 阶段 %d 角色=(%.0f, %.0f) v=(%.0f, %.0f) 地面=%d 本体=%d 镜头=%.0f"), ElapsedTime, L2Stage, Loc.X, Loc.Z, Move->Velocity.X, Move->Velocity.Z, bGround ? 1 : 0, P->GetBody(), ScrollX);
	}

	switch (L2Stage)
	{
	case 0:
		// 在平台下方、天线右边贴 4 块粘土（站在平台上时够得着回收）→ 分裂 4 块
		Place(FVector2D(600.0, 560.0));
		Place(FVector2D(691.0, 560.0));
		Place(FVector2D(600.0, 651.0));
		Place(FVector2D(691.0, 651.0));
		Next(1, TEXT("分裂 4 块，等音箱把角色震上平台"));
		break;
	case 1:
		// 按住右：走到天线前被挡住，按节拍被震起，越过天线落到平台上
		if (bGround && Loc.X > 480.f && Loc.Z > 870.f)
		{
			P->MoveInput(0.f);
			Shot(TEXT("shot_l2_platform.png"));
			Next(2, TEXT("到达右边平台"));
		}
		else if (L2StageTime > 8.f)
		{
			Teleport(FVector2D(560.0, 920.0), TEXT("没被震上平台"));
			Next(2, TEXT("（传送）到达右边平台"));
		}
		else
		{
			P->MoveInput(1.f);
		}
		break;
	case 2:
		if (L2StageTime < DeltaSeconds * 1.5f)
		{
			UE_LOG(LogClayGreybox, Display, TEXT("[L2] 在平台上回收了 %d 块"), RecallInRange());
		}
		if (L2StageTime > 1.2f)
		{
			Next(3, TEXT("满重量，往右滑下专辑和海报"));
		}
		break;
	case 3:
		if (bSongOff)
		{
			P->MoveInput(0.f);
			Shot(TEXT("shot_l2_cut.png"));
			Next(4, TEXT("小刀切断电线"));
		}
		else if (L2StageTime > 6.f)
		{
			Next(4, TEXT("超时：电线没有切断"));
		}
		else
		{
			// 在平台和专辑上按住右，滑出专辑后松手，让角色顺着海报滑到跷跷板左边
			//（按住不放也接得住，见技术档案；但滑出海报后还按着右会落到支点附近）
			P->MoveInput(Loc.Z > 700.f ? 1.f : 0.f);
		}
		break;
	case 4:
		if (L2StageTime > 0.6f)
		{
			// 吐出 4 块（不能吐在跷跷板上）：一块放到播放器2 顶上的左边（之后要回收它），三块放在跷跷板左边的地上
			Place(FVector2D(1240.0, 210.0 + 46.0));
			Place(FVector2D(560.0, 46.0));
			Place(FVector2D(560.0, 137.0));
			Place(FVector2D(560.0, 228.0));
			Next(5, TEXT("吐光粘土，跷跷板翻回"));
		}
		break;
	case 5:
		// 飞行中按住右（松手会在空中减速）
		if (L2StageTime > 0.3f && bGround)
		{
			P->MoveInput(0.f);
			Shot(TEXT("shot_l2_s2.png"));
			Next(6, Loc.X > 1100.f && Loc.Z > 210.f ? TEXT("落到播放器2 上") : TEXT("没落到播放器2 上"));
		}
		else if (L2StageTime > 3.f)
		{
			Next(6, TEXT("超时：还没落地"));
		}
		else
		{
			P->MoveInput(1.f);
		}
		break;
	case 6:
		if (L2StageTime < DeltaSeconds * 1.5f)
		{
			if (Loc.X < 1100.f || Loc.Z < 210.f)
			{
				Teleport(FVector2D(1280.0, 280.0), TEXT("没落到播放器2 上"));
			}
			// 只收回最近的一块（放到开关上以后本体回到 1 块 = 分裂 4 块，能被震到最高）
			AClayPiece* Nearest = nullptr;
			for (const TWeakObjectPtr<AClayPiece>& Piece : Pieces)
			{
				if (Piece.IsValid() && P->OwnsPiece(Piece.Get()) && !Piece->IsRecalling()
					&& (!Nearest || FVector2D::Distance(Piece->GetPos2D(), Clay2D::To2D(Loc)) < FVector2D::Distance(Nearest->GetPos2D(), Clay2D::To2D(Loc))))
				{
					Nearest = Piece.Get();
				}
			}
			if (Nearest)
			{
				Nearest->BeginRecall(P);
				RefreshStuckPieces();
			}
			UE_LOG(LogClayGreybox, Display, TEXT("[L2] 在播放器2 上回收了 %d 块"), Nearest ? 1 : 0);
		}
		if (L2StageTime > 1.f)
		{
			Place(FVector2D(1347.5, 225.0 + 46.0));
			Next(7, TEXT("粘土放到开关上，等摇滚乐把角色震起"));
		}
		break;
	case 7:
		if (bGround && Loc.X > 1560.f && Loc.Z > 480.f)
		{
			P->MoveInput(0.f);
			Shot(TEXT("shot_l2_rock.png"));
			Next(8, TEXT("被摇滚乐震上平台1"));
		}
		else if (L2StageTime > 6.f)
		{
			Teleport(FVector2D(1650.0, 560.0), TEXT("没被震上平台1"));
			Next(8, TEXT("（传送）平台1"));
		}
		else
		{
			// 被震起来以后一直按右（站在播放器2 上时不动，否则会走下去）
			P->MoveInput(Loc.Z > 300.f ? 1.f : 0.f);
		}
		break;
	case 8:
		// 平台跳跃：一路往右，到平台边缘时起跳
		if (bHasKey)
		{
			Shot(TEXT("shot_l2_key.png"));
			Next(9, TEXT("拿到钥匙"));
		}
		else if (L2StageTime > 8.f && L2StageTime < 8.f + DeltaSeconds * 1.5f)
		{
			Teleport(FVector2D(2115.0, 670.0), TEXT("平台跳跃没跳上去"));
		}
		else
		{
			P->MoveInput(1.f);
			// 起跳点：平台1（顶 500）→ 平台2（顶 620）
			const bool bEdge2 = Loc.Z > 470.f && Loc.Z < 590.f && Loc.X > 1855.f && Loc.X < 1915.f;
			if (bGround && bEdge2)
			{
				P->JumpInput();
			}
		}
		break;
	case 9:
		// 从平台2 走到喇叭口上方，落进去
		if (!P->GetActorEnableCollision())
		{
			Next(10, TEXT("钻进大号"));
		}
		else if (L2StageTime > 4.f)
		{
			Teleport(FVector2D(2473.0, 470.0), TEXT("没落进喇叭口"));
			L2StageTime = 2.f;
		}
		else
		{
			P->MoveInput(Loc.X < 2460.f ? 1.f : (Loc.X > 2486.f ? -1.f : 0.f));
		}
		break;
	case 10:
		if (P->GetActorEnableCollision() && bGround)
		{
			Shot(TEXT("shot_l2_room.png"));
			Next(11, TEXT("从管道出来，走向门"));
		}
		else if (L2StageTime > 5.f)
		{
			Next(11, TEXT("超时：管道没出来"));
		}
		break;
	case 11:
		if (bComplete)
		{
			P->MoveInput(0.f);
			Next(12, TEXT("通关"));
		}
		else if (L2StageTime > 6.f)
		{
			Next(12, TEXT("超时：没开门"));
		}
		else
		{
			P->MoveInput(-1.f);
			// 走到门口按 E
			for (const TWeakObjectPtr<AActor>& A : LevelActors)
			{
				if (const ALockedDoor* Door = Cast<ALockedDoor>(A.Get()); Door && Door->IsPlayerNear())
				{
					P->MoveInput(0.f);
					Shot(TEXT("shot_l2_door.png"));
					Interact();
				}
			}
		}
		break;
	case 12:
		if (L2StageTime > 1.f)
		{
			Shot(TEXT("shot_l2_end.png"));
			Next(13, TEXT("结束"));
		}
		break;
	case 13:
		if (L2StageTime > 0.5f)
		{
			int32 GoalsDone = 0, GoalsTotal = 0;
			GetGoalProgress(GoalsDone, GoalsTotal);
			UE_LOG(LogClayGreybox, Display, TEXT("[L2] 结果：电线=%d 摇滚=%d 钥匙=%d 收集物=%d/%d 通关=%d 目标=%d/%d"), bSongOff ? 1 : 0, bRockOn ? 1 : 0, bHasKey ? 1 : 0, StarsGot, StarsTotal, bComplete ? 1 : 0, GoalsDone, GoalsTotal);
			FinishAutoTest();
			L2Stage = 14;
		}
		break;
	default:
		break;
	}
	if (ElapsedTime > 90.f && L2Stage < 13)
	{
		Next(13, TEXT("总超时"));
	}
}

// ============================================================================
// 引导关自动测试：剧情 → 旁白 → 跳到 ① → 分裂教学 → 长条台阶上书柜 → 搭桥上床 → 床上动不了 → 垫方块上柜子 → 关灯
// （-GreyboxLevel=0 -GreyboxShot=1 -GreyboxTest）。需要精确操作的地方超时后用传送补上，并在日志里注明
// ============================================================================

void AClayGameMode::TickAutoTestLevel0(float DeltaSeconds, float Prev)
{
	// 10-18 换小书柜后床、床头柜整体左移（决策 F19）：右半段的坐标按原来的写，加上这两个偏移
	constexpr double BedDx = -158.0, CabDx = -186.0;
	auto Crossed = [&](float At) { return Prev < At && ElapsedTime >= At; };
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");
	auto Shot = [&](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(Dir / Name, true, false); };
	if (Crossed(AutoShotTime))
	{
		Shot(TEXT("shot_l0_story0.png"));
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("GreyboxTest")))
	{
		if (Crossed(AutoShotTime + 1.5f))
		{
			FinishAutoTest();
		}
		return;
	}
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	AClayPlayerController* ClayPC = Cast<AClayPlayerController>(PC);
	AClayPlayer* P = Cast<AClayPlayer>(PC ? PC->GetPawn() : nullptr);
	if (!P || !ClayPC || ElapsedTime < AutoShotTime + 0.2f)
	{
		return;
	}
	UCharacterMovementComponent* Move = P->GetCharacterMovement();
	const FVector Loc = P->GetActorLocation();
	const bool bGround = Move->IsMovingOnGround();
	const float Half = P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	L0StageTime += DeltaSeconds;
	ATutorialDirector* Dir0 = Tutorial.Get();
	// -L0NoBridge：不搭长条（验证两处间隔不搭桥跳不过去）
	const bool bNoBridge = FParse::Param(FCommandLine::Get(), TEXT("L0NoBridge"));

	auto Next = [&](int32 Stage, const TCHAR* Note)
	{
		UE_LOG(LogClayGreybox, Display, TEXT("[L0] 阶段 %d → %d：%s（t=%.2f 角色=(%.0f, %.0f) 本体=%d 教学第 %d 句）"), L0Stage, Stage, Note, ElapsedTime, Loc.X, Loc.Z, P->GetBody(), Dir0 ? Dir0->GetStep() : -1);
		L0Stage = Stage;
		L0StageTime = 0.f;
	};
	auto Teleport = [&](const FVector2D& Feet, const TCHAR* Why)
	{
		UE_LOG(LogClayGreybox, Warning, TEXT("[L0] 用传送补上：%s → (%.0f, %.0f)"), Why, Feet.X, Feet.Y);
		P->SetActorLocation(FVector(Feet.X, 0.0, Feet.Y + Half + 2.0), false, nullptr, ETeleportType::TeleportPhysics);
		Move->Velocity = FVector::ZeroVector;
	};
	auto PlacePiece = [&](EClayShape Shape, const FVector2D& Pos) -> AClayPiece*
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AClayPiece* Piece = GetWorld()->SpawnActor<AClayPiece>(Clay2D::To3D(Pos), FRotator::ZeroRotator, Params);
		if (Piece)
		{
			Piece->Init(Shape, 0.f, true, false);
			RegisterPiece(Piece);
			P->OnPiecePlaced(Piece);
			NoteTutorialEvent(ETutorialEvent::Place);
			if (Shape == EClayShape::Block) { NoteTutorialEvent(ETutorialEvent::PlaceBlock); }
		}
		return Piece;
	};
	auto RecallAll = [&]()
	{
		for (const TWeakObjectPtr<AClayPiece>& Piece : Pieces)
		{
			if (Piece.IsValid() && P->OwnsPiece(Piece.Get()) && !Piece->IsRecalling())
			{
				Piece->BeginRecall(P);
				NoteTutorialEvent(ETutorialEvent::Recall);
			}
		}
		RefreshStuckPieces();
	};
	// 每隔 0.35 秒点一下鼠标（翻剧情 / 旁白）
	const bool bClickTick = FMath::FloorToInt(Prev / 0.35f) != FMath::FloorToInt(ElapsedTime / 0.35f);
	if (FMath::FloorToInt(Prev * 4.f) != FMath::FloorToInt(ElapsedTime * 4.f))
	{
		FHitResult Block;
		FCollisionQueryParams QP(SCENE_QUERY_STAT(L0Probe), false, P);
		if (GetWorld()->SweepSingleByChannel(Block, Loc + FVector(0.0, 0.0, 2.0), Loc + FVector(20.0, 0.0, 2.0), FQuat::Identity, ECC_Pawn, P->GetCapsuleComponent()->GetCollisionShape(), QP))
		{
			UE_LOG(LogClayGreybox, Display, TEXT("[L0] 右边挡住：%s/%s 法线=(%.2f, %.2f) 点=(%.0f, %.0f) 起始重叠=%d"), Block.GetActor() ? *Block.GetActor()->GetName() : TEXT("-"), Block.GetComponent() ? *Block.GetComponent()->GetName() : TEXT("-"),
				Block.ImpactNormal.X, Block.ImpactNormal.Z, Block.ImpactPoint.X, Block.ImpactPoint.Z, Block.bStartPenetrating ? 1 : 0);
		}
		const AActor* FloorActor = bGround ? Move->CurrentFloor.HitResult.GetActor() : nullptr;
		const AGreyboxActor* FloorG = Cast<AGreyboxActor>(FloorActor);
		UE_LOG(LogClayGreybox, Display, TEXT("[L0] t=%.2f 阶段 %d 角色=(%.0f, %.0f) v=(%.0f, %.0f) 地面=%d（%s） 本体=%d 镜头=%.0f 文本=%s"), ElapsedTime, L0Stage, Loc.X, Loc.Z, Move->Velocity.X, Move->Velocity.Z, bGround ? 1 : 0,
			FloorG ? *FloorG->Label : (FloorActor ? *FloorActor->GetName() : TEXT("-")), P->GetBody(), ScrollX, *FString::Printf(TEXT("%s 速度上限=%.0f 输入=%.2f 模式=%d"), *DialogText.Left(8), Move->MaxWalkSpeed, P->GetLastMovementInputVector().X, (int32)Move->MovementMode.GetValue()));
	}

	switch (L0Stage)
	{
	case 0:
		// 剧情：点 5 下（4 个气泡 + 进入关卡）
		if (IsStoryActive())
		{
			if (bClickTick && IrisPhase == EIrisPhase::None)
			{
				OnUIClick();
				if (StoryStage == 2) { Shot(TEXT("shot_l0_story2.png")); }
				if (StoryStage == 4) { Shot(TEXT("shot_l0_story4.png")); }
			}
		}
		else if (!IsInputBlocked())
		{
			Next(1, TEXT("剧情结束，进入关卡"));
		}
		break;
	case 1:
		// 旁白：截一张，然后点掉
		if (L0StageTime > 0.5f && L0StageTime < 0.5f + DeltaSeconds * 1.5f)
		{
			Shot(TEXT("shot_l0_start.png"));
		}
		if (Dir0 && Dir0->IsWaitingAction())
		{
			Next(2, TEXT("旁白结束，出现操作提示"));
		}
		else if (bClickTick && L0StageTime > 0.8f)
		{
			OnUIClick();
		}
		break;
	case 2:
	{
		// 一路往右跳到 ①：在每段家具的右边缘起跳
		static const float JumpAt[] = { 268.f, 478.f, 690.f, 1075.f, 1470.f };
		static const float JumpTo[] = { 290.f, 500.f, 715.f, 1100.f, 1497.f };
		if (bGround && Loc.X > 1600.f && Loc.X < 1760.f && Loc.Z < 200.f)
		{
			P->MoveInput(0.f);
			Shot(TEXT("shot_l0_mark1.png"));
			Next(3, TEXT("到达 ①"));
			break;
		}
		if (L0StageTime > 14.f)
		{
			Teleport(FVector2D(1700.0, 60.0), TEXT("没跳到 ①"));
			L0StageTime = 8.f;
			break;
		}
		// 站在沙发上截一张（陷进去的效果，决策 T32）
		static bool bSofaShot = false;
		if (!bSofaShot && bGround && Loc.X > 1330.f && Loc.X < 1460.f)
		{
			bSofaShot = true;
			Shot(TEXT("shot_l0_sofa.png"));
		}
		// 从沙发上跳下来以后松手，落在拖鞋上
		P->MoveInput(Loc.X > 1610.f ? (Loc.X > 1715.f ? -1.f : 0.f) : 1.f);
		for (int32 i = 0; i < UE_ARRAY_COUNT(JumpAt); ++i)
		{
			if (bGround && Loc.X > JumpAt[i] && Loc.X < JumpTo[i])
			{
				P->JumpInput();
			}
		}
		// 按着右却走不动（顶在更高的家具侧面）：起跳
		if (bGround && Loc.X < 1600.f && FMath::Abs(Move->Velocity.X) < 20.f && L0StageTime > 0.3f)
		{
			P->JumpInput();
		}
		break;
	}
	case 3:
	{
		// 分裂教学：按当前句子要求做（模拟操作），旁白点掉
		using E = ETutorialEvent;
		if (!Dir0)
		{
			Next(4, TEXT("没有引导流程"));
			break;
		}
		const int32 S = Dir0->GetStep();
		if (S >= 18)
		{
			ClayPC->DebugEnterSplit(-1);
			Next(4, TEXT("分裂教学结束"));
			break;
		}
		if (!bClickTick)
		{
			break;
		}
		if (!Dir0->IsWaitingAction())
		{
			OnUIClick();
			break;
		}
		if (S == 6) { ClayPC->DebugEnterSplit(1); Shot(TEXT("shot_l0_split.png")); }
		else if (S == 10) { ClayPC->DebugEnterSplit(0); ClayPC->DebugEnterSplit(2); ClayPC->DebugEnterSplit(1); }
		else if (S == 11) { ClayPC->DebugShowPreview(FVector2D(1760.0, 200.0), EClayShape::Bar); NoteTutorialEvent(E::StartDrag); Shot(TEXT("shot_l0_drag.png")); }
		else if (S == 12) { NoteTutorialEvent(E::Rotate); }
		else if (S == 13) { ClayPC->DebugEnterSplit(-1); PlacePiece(EClayShape::Block, FVector2D(1600.0, 200.0)); }
		else if (S == 15) { Shot(TEXT("shot_l0_recall.png")); RecallAll(); }
		break;
	}
	case 4:
		// 在书柜左侧贴一根长条当台阶
		if (L0StageTime > 0.6f)
		{
			if (!bNoBridge) { PlacePiece(EClayShape::Bar, FVector2D(1981.0, 118.0)); }
			Next(5, TEXT("书柜左侧贴长条"));
		}
		break;
	case 5:
		// 从 ① 跳到长条上，再跳上书柜，走到小熊
		if (bGround && Loc.X > 2190.f && Loc.Z > 180.f)
		{
			P->MoveInput(0.f);
			Shot(TEXT("shot_l0_bear.png"));
			Next(6, StarsGot >= StarsTotal ? TEXT("到书柜上，两个收集物都拿到了") : TEXT("到书柜上（收集物没拿全）"));
			break;
		}
		if (L0StageTime > 8.f)
		{
			Teleport(FVector2D(2151.0, 196.0), TEXT("没跳上书柜"));
			L0StageTime = 4.f;
			break;
		}
		P->MoveInput(Loc.X > 2215.f ? 0.f : 1.f);
		if (bGround && ((Loc.X > 1722.f && Loc.X < 1760.f) || (FMath::Abs(Move->Velocity.X) < 20.f && L0StageTime > 0.3f)))
		{
			P->JumpInput();
		}
		break;
	case 6:
		// 收回台阶，在床垫左侧再贴一根长条
		if (L0StageTime > 0.3f && L0StageTime < 0.3f + DeltaSeconds * 1.5f)
		{
			RecallAll();
		}
		if (L0StageTime > 1.2f)
		{
			if (!bNoBridge) { PlacePiece(EClayShape::Bar, FVector2D(2641.0 + BedDx, 225.0)); }
			Next(7, TEXT("床垫左侧贴长条"));
		}
		break;
	case 7:
	{
		// 跳到长条上，再上床；本体 4 块，落到床上就动不了
		const AFurniture* OnFurniture = bGround ? Cast<AFurniture>(Move->CurrentFloor.HitResult.GetActor()) : nullptr;
		if (OnFurniture && OnFurniture->GetStickyBody() > 0)
		{
			Next(8, TEXT("上床"));
			break;
		}
		if (L0StageTime > 8.f)
		{
			Teleport(FVector2D(2760.0 + BedDx, 270.0), TEXT("没跳上床"));
			L0StageTime = 4.f;
			break;
		}
		P->MoveInput(1.f);
		if (bGround && ((Loc.X > 2395.f + BedDx && Loc.X < 2420.f + BedDx && Loc.Z < 290.f) || (FMath::Abs(Move->Velocity.X) < 20.f && L0StageTime > 0.3f)))
		{
			P->JumpInput();
		}
		break;
	}
	case 8:
		// 一直按右，动不了；3 秒后应出现提示
		P->MoveInput(1.f);
		if (L0StageTime > 3.6f)
		{
			Shot(TEXT("shot_l0_stuck.png"));
			Next(9, P->IsStuckOnQuilt() ? TEXT("床上动不了（正确）") : TEXT("床上没被黏住（错误）"));
		}
		break;
	case 9:
		// 在床头放一块方块（吐出第二块，本体 3 块，能动了），踩着它跳上床头柜
		if (L0StageTime > 0.6f && L0StageTime < 0.6f + DeltaSeconds * 1.5f)
		{
			PlacePiece(EClayShape::Block, FVector2D(3275.0 + CabDx, 270.0 + GreyArt::ClaySize(EClayShape::Block).Y * 0.5 + 1.0));
		}
		if (L0StageTime < 1.2f)
		{
			break;
		}
		if (bLampOff)
		{
			Shot(TEXT("shot_l0_lamp.png"));
			Next(10, TEXT("关灯"));
			break;
		}
		if (L0StageTime > 10.f)
		{
			Teleport(FVector2D(3431.0 + CabDx, 434.0), TEXT("没跳上床头柜"));
			L0StageTime = 5.f;
			break;
		}
		P->MoveInput(1.f);
		if (bGround && ((Loc.X > 3180.f + CabDx && Loc.X < 3235.f + CabDx && Loc.Z < 330.f) || (FMath::Abs(Move->Velocity.X) < 20.f && L0StageTime > 1.5f)))
		{
			P->JumpInput();
		}
		break;
	case 10:
		if (L0StageTime > 1.0f && L0StageTime < 1.0f + DeltaSeconds * 1.5f)
		{
			Shot(TEXT("shot_l0_iris.png"));
		}
		if (bComplete && L0StageTime > 3.f)
		{
			Shot(TEXT("shot_l0_end.png"));
			Next(11, TEXT("通关"));
		}
		else if (L0StageTime > 8.f)
		{
			Next(11, TEXT("超时：没通关"));
		}
		break;
	case 11:
		if (L0StageTime > 0.6f)
		{
			UE_LOG(LogClayGreybox, Display, TEXT("[L0] 结果：收集物=%d/%d 关灯=%d 通关=%d"), StarsGot, StarsTotal, bLampOff ? 1 : 0, bComplete ? 1 : 0);
			FinishAutoTest();
			L0Stage = 12;
		}
		break;
	default:
		break;
	}
	if (ElapsedTime > 150.f && L0Stage < 11)
	{
		Next(11, TEXT("总超时"));
	}
}
