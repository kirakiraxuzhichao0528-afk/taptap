// 陀螺关：GameMode（-GreyboxLevel=3 时由 UTaptapGameInstance 换成这个）。
// 读 Content/Greybox/Level3_Layout.json 生成场地，固定步长模拟所有陀螺的移动和碰撞（自己写的圆形碰撞，决策 G12），
// 镜头跟随玩家（大地图 + 全屏，决策 G13、G14）。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TopGameMode.generated.h"

class ATop;
class ATopFx;
class ACameraActor;
class FJsonObject;

/** 场地里的圆形障碍 */
struct FTopPillar
{
	FVector2D Pos = FVector2D::ZeroVector;
	float Radius = 60.f;
};

/** 最近一次和玩家有关的撞击（F1 调试面板显示） */
struct FTopHitInfo
{
	float Closing = 0.f;
	float DamageToPlayer = 0.f;
	float DamageToOther = 0.f;
	float OtherRadius = 0.f;
	double Time = -1.0;
};

UCLASS()
class TAPTAP_API ATopGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATopGameMode();

	static ATopGameMode* Get(const UObject* WorldContext);

	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

	/** F5 / R：重新读取 JSON，整局重来 */
	void ResetLevel();

	ATop* GetPlayerTop() const { return PlayerTop.Get(); }
	const TArray<TWeakObjectPtr<ATop>>& GetTops() const { return Tops; }
	FVector2D GetCameraCenter() const { return CamPos; }
	/** 自动测试在操控玩家时，控制器不写输入 */
	bool IsScripted() const;

	// ---- 给 HUD ----
	bool bShowDebug = false;
	FTopHitInfo LastHit;
	FString Message;
	float MessageTimer = 0.f;
	void ShowMessage(const FString& Text, float Duration = 2.5f);

private:
	FString GetLayoutPath() const;
	TSharedPtr<FJsonObject> LoadLayout();
	void BuildLevel();
	void DestroyLevel();
	void SetupCamera();
	void UpdateCamera(float DeltaSeconds, bool bSnap);
	ATop* SpawnTop(int32 KindIndex, float Radius, const FLinearColor& Color, const FVector2D& Pos);

	void StepSim(float Dt);
	void StepTop(ATop& Top, float Dt);
	void CollideTops(ATop& A, ATop& B);
	void CollideStatic(ATop& Top);
	void OnImpact(ATop* A, ATop* B, const FVector2D& Point, const FVector2D& Normal, float Closing);
	void TickAutoTest(float DeltaSeconds);

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	UPROPERTY(Transient)
	TObjectPtr<ATopFx> Fx;

	TArray<TWeakObjectPtr<AActor>> LevelActors;
	TArray<TWeakObjectPtr<ATop>> Tops;
	TWeakObjectPtr<ATop> PlayerTop;
	TArray<FTopPillar> Pillars;
	FVector2D SpawnPoint = FVector2D(1000.0, 1000.0);
	bool bBuilt = false;
	bool bPlayerDownShown = false;

	float SimAccumulator = 0.f;
	FVector2D CamPos = FVector2D::ZeroVector;
	float ShakeAmp = 0.f;

	// 自动测试：-GreyboxShot=<秒> [-GreyboxTest]
	float AutoShotTime = -1.f;
	float ElapsedTime = 0.f;
	FVector2D TestMark = FVector2D::ZeroVector;
	/** 第一次撞到陀螺后稍等一下截图（看火花） */
	float SparkShotAt = -1.f;
};
