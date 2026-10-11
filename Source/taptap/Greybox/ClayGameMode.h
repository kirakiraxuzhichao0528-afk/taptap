// 2D 关卡灰盒：GameMode。读取 Content/Greybox/Level1_Layout.json 生成整个关卡，管理水流、圆环、奖励与通关。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ClayGameMode.generated.h"

class AGreyboxActor;
class AClayPiece;
class APump;
class ARing;
class AExitGate;
class ACameraActor;
class FJsonObject;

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

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	TArray<TWeakObjectPtr<AActor>> LevelActors;
	TArray<TWeakObjectPtr<APump>> Pumps;
	TArray<TWeakObjectPtr<AClayPiece>> Pieces;
	TArray<FPegInfo> Pegs;
	TWeakObjectPtr<AExitGate> ExitGate;
	FVector2D SpawnPoint = FVector2D(420.0, 120.0);
	bool bBuilt = false;

	// 自动截图测试：命令行 -GreyboxShot=<秒>
	float AutoShotTime = -1.f;
	float ElapsedTime = 0.f;
	int32 AutoShotStage = 0;
};
