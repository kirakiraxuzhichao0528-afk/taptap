// 2D 关卡灰盒：GameMode。读取 Content/Greybox/Level1_Layout.json 生成整个关卡，管理水流、圆环、奖励与通关。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Greybox/ClayTuning.h"
#include "ClayGameMode.generated.h"

class AGreyboxActor;
class AClayPiece;
class APump;
class APumpButton;
class ARing;
class AExitGate;
class ACameraActor;
class FJsonObject;
class ATutorialDirector;
class AClayPlayer;

struct FFlowSample
{
	bool bActive = false;
	float TargetVz = 0.f;
	float CenterX = 0.f;
};

/** Mission 面板的一项任务（两行文字 + 进度） */
struct FMissionItem
{
	FString Line1;
	FString Line2;     // 可以含 {count}，显示时替换成「(已完成/总数)」
	FString Counter;   // "rings" / "stars"
};

/** Mission 面板内容，来自布局 JSON 的 "mission" */
struct FMissionInfo
{
	FString Title;
	TArray<FMissionItem> Items;
	FString Footer;
};

/** 剧情漫画的一格（布局 JSON "story" 的 "panels"，参考坐标 1920x1080） */
struct FStoryPanel
{
	FString Art;
	FBox2D Rect = FBox2D(ForceInit);
	FString Caption;   // 格子下面的台词，空 = 不写字
};

/** 圆环可以套的位置：木棍（目标）或鱼背尖刺 */
struct FPegInfo
{
	TWeakObjectPtr<AActor> Owner;
	float X = 0.f;
	float TipZ = 0.f;
	float RestZ = 0.f;
	bool bGoal = true;
	TWeakObjectPtr<ARing> Occupant;
};

UCLASS()
class TAPTAP_API AClayGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AClayGameMode();

	static AClayGameMode* Get(const UObject* WorldContext);

	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

	/** F5：重新读取 JSON 并重建关卡 */
	void ResetLevel();
	/** F2（调试）：引导关（0）→ 关卡1 → 套圈关02（6）→ 套圈关03（7）→ 关卡2 → 音乐关02（4）→ 音乐关03（5）→ 陀螺关 → 引导关（决策 M1、K1、K11） */
	void SwitchLevel();
	/** 关卡名（提示文字用） */
	static FString LevelDisplayName(int32 Index);
	/**
	 * 把角色送回某处（脚底位置）：放下的粘土全部自动收回。
	 * 引导关掉到地板回检查点（决策 F5）、音乐关掉到地面回起点（决策 M4）共用
	 */
	void SendPlayerTo(AClayPlayer* Player, const FVector2D& Feet);
	/** 放下的粘土不管多远全部飞回身上（套圈关03 出玻璃管，决策 K19）；返回收回了几块 */
	int32 RecallAllPieces(AClayPlayer* Player);

	// ---- 水流 ----
	FFlowSample SampleFlow(const FVector& Pos, const AActor* Who) const;
	FVector FlowAccel(const FFlowSample& Flow, const FVector& Pos, const FVector& Vel, float Gravity) const;

	// ---- 粘土 ----
	void RegisterPiece(AClayPiece* Piece);
	void UnregisterPiece(AClayPiece* Piece);
	AClayPiece* FindPieceAt(const FVector2D& Point) const;
	const TArray<TWeakObjectPtr<AClayPiece>>& GetPieces() const { return Pieces; }
	/** 回收后检查：失去黏着支点的粘土开始下落 */
	void RefreshStuckPieces();

	// ---- 圆环 ----
	int32 AddPeg(const FPegInfo& Peg);
	TArray<FPegInfo>& GetPegs() { return Pegs; }
	/** 生成一个自由的圆环 */
	ARing* SpawnRing(const FVector2D& Pos, const FString& Label);
	void OnRingCaptured();

	// ---- 奖励 / 出口 ----
	AActor* SpawnStar(const FVector2D& Pos, const FString& Label);
	/** 生成一把慢慢浮到 RiseToZ 的钥匙（音乐关02 泡泡破了，决策 M5） */
	AActor* SpawnKey(const FVector2D& Pos, float Scale, float RiseToZ);
	void OnStarCollected();
	/** 水下的小星星（套圈关02，决策 K5）：只计数，不算目标 */
	void OnCoinCollected();
	/** 圆环（和需要时的奖励）都完成了就让出口出现；出现了返回 true */
	bool TryOpenExit();
	void OnExitReached();
	/** 通关（关卡1 由出口门触发，关卡2 由上锁的门触发） */
	void CompleteLevel();
	/**
	 * 离开关卡、返回 3D 卧室（暂停目录「关机」、完成界面「确认」，决策 U12、U16）。
	 * 结果（完成了几个目标）交给 UTaptapGameInstance::OnReturnToBedroom；3D 卧室还没接上（决策 F2），没有人接时先重新开始本关
	 */
	void ReturnToBedroom();
	/** 完成了几个任务目标（Mission 里每一项算一个目标，进度满了算完成；没有任务项时按是否通关算 1 个） */
	void GetGoalProgress(int32& OutDone, int32& OutTotal) const;
	/** 本关结果（目标完成数、哪几个完成了），交给 3D 房间 */
	struct FGreyboxLevelResult MakeLevelResult() const;
	/** 自动测试走完：平时退出游戏；带 -RoomReturnTest 时改成「报告目标 → 回 3D 房间」（测整个循环，决策 F14） */
	void FinishAutoTest();
	/** 系统设置里的亮度：相机后处理的曝光补偿 */
	void ApplyDisplaySettings();

	// ---- 引导关（关卡 0，决策 F4～F8） ----
	/** 玩家的操作，引导流程按「做过没有」判断（控制器在发生时调用） */
	enum class ETutorialEvent : uint8 { EnterSplit, StartDrag, Rotate, Place, PlaceBlock, Recall, Count };
	void NoteTutorialEvent(ETutorialEvent Event);
	/** 轮盘选到过的形状 */
	void NoteTutorialShape(EClayShape Shape);
	int32 GetTutorialEventCount(ETutorialEvent Event) const { return TutorialEvents[(int32)Event]; }
	/** 选到过的形状（按位：1 << 形状） */
	uint8 TutorialShapesSeen = 0;
	/**
	 * 引导弹窗期间玩家能做的操作（按位，决策 T31）：引导流程每帧按当前那句设置，只放开那句要求的操作；
	 * 旁白句子 = 0（全锁，点鼠标翻页）。没有引导流程的关卡一直是 AllowAll
	 */
	enum ETutorialAllow : uint32
	{
		AllowMove = 1 << 0, AllowJump = 1 << 1, AllowSplit = 1 << 2, AllowShape = 1 << 3, AllowDrag = 1 << 4,
		AllowRotate = 1 << 5, AllowPlace = 1 << 6, AllowRecall = 1 << 7, AllowInteract = 1 << 8, AllowAll = 0xFFFFFFFFu
	};
	uint32 TutorialAllow = AllowAll;
	bool Allows(uint32 Bits) const { return (TutorialAllow & Bits) == Bits; }
	/** 下方文本框（引导流程写入，HUD 显示）；空 = 不显示。bDialogWaitAction：这句在等玩家操作 */
	FString DialogText;
	bool bDialogWaitAction = false;
	ATutorialDirector* GetTutorialDirector() const;
	/** 点鼠标左键：剧情翻下一格（用掉这次点击，返回 true）/ 旁白翻下一句（不用掉，照常当成游戏操作） */
	bool OnUIClick();
	/**
	 * 剧情漫画（决策 F6、S1～S3）：-1 = 不显示；0～N = 已经出现的格数。来自布局 JSON 的 "story"：
	 * 有 "panels"（美术图）时按图画，否则按 "bubbles" 画灰盒气泡。每关只在第一次进关时播（F5 / 重启不再播）
	 */
	int32 StoryStage = -1;
	FString StoryFigure;
	TArray<FString> StoryBubbles;
	TArray<FStoryPanel> StoryPanels;
	FString StoryBackground;          // 整屏背景图
	FString StoryFigureArt;           // 坐在下面的主角
	FBox2D StoryFigureRect = FBox2D(ForceInit);
	FString StoryFinaleArt;           // 最后一下：这张特写放大盖满画面，转场进关卡（关卡2 的阴险脸）
	float StoryFinaleTime = -1.f;     // >= 0：特写正在放大
	float StoryStageTime = 0.f;       // 最新的一格出现了多久（淡入用）
	static constexpr float StoryFinaleDuration = 1.4f;
	bool IsStoryActive() const { return StoryStage >= 0; }
	int32 GetStoryCount() const { return StoryPanels.Num() > 0 ? StoryPanels.Num() : StoryBubbles.Num(); }
	/**
	 * 进关气泡（决策 S2）：剧情播完（或没有剧情时进关）后，屏幕中间弹出装着文字的气泡，
	 * IntroDuration 秒后缩到右上角的 Mission 面板。布局 JSON 的 "intro"：art、text、time
	 */
	FString IntroArt;
	FString IntroText;
	float IntroDuration = 5.f;
	float IntroTimer = -1.f;          // < 0：不显示；0～IntroDuration：在中间；之后 0.6 秒缩小
	static constexpr float IntroShrinkTime = 0.6f;
	/** 气泡在中间时挡住操作（点一下 / 空格跳过） */
	bool IsIntroBlocking() const { return IntroTimer >= 0.f && IntroTimer < IntroDuration; }
	/** 圆形转场：可视圆的大小，1 = 全开（不画），0 = 全黑。bIrisOnPlayer：圆心在角色身上，否则在画面中心 */
	float IrisRadius = 1.f;
	bool bIrisOnPlayer = false;
	/** 剧情、转场、关灯演出时不能操作角色 */
	bool IsInputBlocked() const;
	/** 台灯：碰到就关灯 → 圆形收缩 → 通关 */
	bool bLampOff = false;
	void OnLampOff();

	// ---- 关卡1 ----
	/** 角色第一次碰到珊瑚桩的时间：所有珊瑚桩一起闪一次提示（整关只闪一次）；还没碰到时 < 0 */
	double StakeFlashTime = -1.0;

	// ---- 关卡2 ----
	/** 按布局 JSON 的 "id" 找物件 */
	AGreyboxActor* FindActorById(const FString& Id) const;
	void OnSongOff();
	void OnRockOn();
	void OnKeyTaken();
	bool bHasKey = false;
	bool bSongOff = false;
	bool bRockOn = false;
	/** 摇滚滤镜（决策 R27）：布局 JSON 根节点 rockFilter = true 的关卡，摇滚乐响起后整个画面渐变成红色的渐变映射 */
	bool bRockFilter = false;
	float RockBlend = 0.f;
	void TickRockFilter(float DeltaSeconds);

	// ---- 音效（决策 A1～A6） ----
	/** 失败（掉到地上、碰到尖刺）：「失败」音，过一会儿「重生」音（决策 A3）。传送本身由调用方做 */
	void PlayFailSfx();
	/** 收集物 / 钥匙：音乐关用录音机那套的「收集物获得」，其他关用套圈关那套 */
	void PlayCollectSfx();
	bool IsMusicLevel() const { return LevelIndex == 2 || LevelIndex == 4 || LevelIndex == 5; }
	void TickAudio(float DeltaSeconds);
	float RespawnSfxTimer = -1.f;
	int32 LastGoalsDone = -1;

	// ---- 交互（E） ----
	/** 由可交互物件每帧调用：角色在旁边时显示提示 */
	void SetInteractPrompt(const FString& Text, const FVector& WorldAnchor);
	/** 本帧要显示的提示；没有时返回 false */
	bool GetInteractPrompt(FString& OutText, FVector& OutAnchor) const;
	/** 按 E */
	void Interact();

	// ---- 给 HUD 的状态 ----
	int32 RingsDone = 0;
	int32 RingsTotal = 0;
	int32 StarsGot = 0;
	int32 StarsTotal = 0;
	int32 CoinsGot = 0;
	int32 CoinsTotal = 0;
	bool bExitOpen = false;
	bool bComplete = false;
	bool bShowLabels = false; // 名称标签默认隐藏，F1 可临时打开
	FString Message;
	float MessageTimer = 0.f;
	void ShowMessage(const FString& Text, float Duration = 2.5f);

	void GetLabeledActors(TArray<AGreyboxActor*>& Out) const;

	FMissionInfo Mission;
	/** 任务项的进度；Counter 不认识时返回 false */
	bool GetMissionProgress(const FString& Counter, int32& Done, int32& Total) const;
	FVector2D GetSpawnPoint() const { return SpawnPoint; }
	FString GetLayoutPath() const;
	/** 当前关卡编号（命令行 -GreyboxLevel=N，默认 1），决定读哪个布局文件 */
	int32 GetLevelIndex() const { return LevelIndex; }
	/** 横向卷轴：相机相对第一屏向右移动的距离（单屏关卡始终为 0）。边框、HUD 都要加上它才能固定在屏幕上 */
	float GetScrollX() const { return ScrollX; }

	template<typename T>
	T* SpawnLevelActor(const FVector& Location, const FJsonObject* Json = nullptr);

private:
	void BuildLevel();
	void DestroyLevel();
	TSharedPtr<FJsonObject> LoadLayout();
	void SpawnFromJson(const FJsonObject& Obj);
	void SetupCamera();
	void TrackActor(AActor* Actor);
	void TickAutoTest(float DeltaSeconds);
	void UpdateCamera(float DeltaSeconds, bool bSnap);
	void TickAutoTestLevel2(float DeltaSeconds, float Prev);
	void TickAutoTestLevel0(float DeltaSeconds, float Prev);
	void TickAutoTestMusic(float DeltaSeconds, float Prev);
	void TickAutoTestRing02(float DeltaSeconds, float Prev);
	void TickAutoTestRing03(float DeltaSeconds, float Prev);
	/** 掉到地面回起点（决策 M4） */
	void TickFallReset();
	void TickIris(float DeltaSeconds);

	bool bRoomReturnRequested = false;

	int32 TutorialEvents[(int32)ETutorialEvent::Count] = {};
	TWeakObjectPtr<ATutorialDirector> Tutorial;
	/** 播过剧情的关卡（F5 / 重启游戏不再播） */
	TSet<int32> StoryShownLevels;
	void StartIntro();
	enum class EIrisPhase : uint8 { None, StoryClose, StoryHold, StoryOpen, LampClose, LampHold, LampFinal, Black };
	EIrisPhase IrisPhase = EIrisPhase::None;
	float IrisTime = 0.f;
	int32 L0Stage = 0;
	float L0StageTime = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	TArray<TWeakObjectPtr<AActor>> LevelActors;
	TArray<TWeakObjectPtr<APump>> Pumps;
	TArray<TWeakObjectPtr<APumpButton>> PumpButtons;
	TArray<TWeakObjectPtr<AClayPiece>> Pieces;
	TArray<FPegInfo> Pegs;
	TWeakObjectPtr<AExitGate> ExitGate;
	FVector2D SpawnPoint = FVector2D(420.0, 0.0); // x, 脚底高度
	bool bBuilt = false;
	int32 LevelIndex = 1;
	bool bLevelChosen = false;
	float ScrollX = 0.f;
	FString InteractText;
	FVector InteractAnchor = FVector::ZeroVector;
	double InteractTime = -1.0;

	// 自动截图测试：命令行 -GreyboxShot=<秒>
	float AutoShotTime = -1.f;
public:
	/** 自动测试时当作一直按着空格（测试里松手直接调 Release）：滑索 / 摆锤的「按住抓」 */
	bool IsAutoTestGrabHeld() const;
private:
	float ElapsedTime = 0.f;
	int32 AutoShotStage = 0;
	bool bPushReleased = false;
	int32 L2Stage = 0;
	TWeakObjectPtr<AClayPiece> SmashBlock;
	float L2StageTime = 0.f;
	int32 MusicStage = 0;
	float MusicStageTime = 0.f;
	/** 被音箱震到移动平台上：平台的横向速度（每帧量），起跳那一刻决定这次要不要飞过去 */
	float BounceMoverPrevX = 0.f;
	float BounceMoverVX = 0.f;
	bool bBounceGo = true;
	bool bBounceWasGround = true;
	int32 FallCount = 0;
};
