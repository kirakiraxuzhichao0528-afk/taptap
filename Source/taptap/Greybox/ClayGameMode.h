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
	/** F2（调试）：在引导关（0）、关卡1、关卡2 之间循环切换，重新读取布局 */
	void SwitchLevel();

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
	void OnStarCollected();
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
	/** 下方文本框（引导流程写入，HUD 显示）；空 = 不显示。bDialogWaitAction：这句在等玩家操作 */
	FString DialogText;
	bool bDialogWaitAction = false;
	ATutorialDirector* GetTutorialDirector() const;
	/** 点鼠标左键：剧情翻下一格（用掉这次点击，返回 true）/ 旁白翻下一句（不用掉，照常当成游戏操作） */
	bool OnUIClick();
	/** 剧情漫画（灰盒，决策 F6）：-1 = 不显示；0～4 = 已经出现的气泡数。文字来自布局 JSON 的 "story" */
	int32 StoryStage = -1;
	FString StoryFigure;
	TArray<FString> StoryBubbles;
	bool IsStoryActive() const { return StoryStage >= 0; }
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
	void TickIris(float DeltaSeconds);

	int32 TutorialEvents[(int32)ETutorialEvent::Count] = {};
	TWeakObjectPtr<ATutorialDirector> Tutorial;
	/** 剧情只在第一次进引导关时播（F5 / 重启游戏不再播） */
	bool bStoryShown = false;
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
	float ElapsedTime = 0.f;
	int32 AutoShotStage = 0;
	bool bPushReleased = false;
	int32 L2Stage = 0;
	TWeakObjectPtr<AClayPiece> SmashBlock;
	float L2StageTime = 0.f;
};
