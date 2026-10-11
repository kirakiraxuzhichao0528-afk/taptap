// 2D 关卡灰盒：关卡物件。全部由 AClayGameMode 根据 Level1_Layout.json 生成。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Greybox/ClayTuning.h"
#include "GreyboxActors.generated.h"

class FJsonObject;
class UBoxComponent;
class USphereComponent;
class UCapsuleComponent;
class UFlatSpriteComponent;
class UPrimitiveComponent;
class AClayPiece;
struct FFlowSample;

// 碰撞标签：放置判定与支撑判定都靠它
namespace ClayTags
{
	extern const FName Solid;   // 实体：会挡住粘土放置
	extern const FName Sticky;  // 静态支点：粘土贴上去会黏住
	extern const FName Support; // 活动支点：粘土贴上去会变成动态刚体（如跷跷板）
	extern const FName Soft;    // 软体：不算支点（水宝宝）
	extern const FName Player;
}

namespace ClayCollision
{
	/** 圆环专用的碰撞对象类型（DefaultEngine.ini 里定义的 "Ring"）：与角色只重叠不阻挡，推动由代码控制 */
	constexpr ECollisionChannel RingChannel = ECC_GameTraceChannel1;

	void MakeSolid(UPrimitiveComponent* Comp, FName SupportTag);
	void MakeTrigger(UPrimitiveComponent* Comp);
	void LockToPlane(UPrimitiveComponent* Comp);
}

/** 所有灰盒物件的基类：带一个在 HUD 上显示的名字标签 */
UCLASS(Abstract)
class TAPTAP_API AGreyboxActor : public AActor
{
	GENERATED_BODY()

public:
	AGreyboxActor();

	virtual void Configure(const FJsonObject& Json);
	virtual FVector GetLabelAnchor() const { return GetActorLocation() + FVector(0.0, 0.0, LabelOffsetZ); }

	UPROPERTY(VisibleAnywhere, Category = "Greybox")
	FString Label;

	static double Num(const FJsonObject& Json, const TCHAR* Key, double Default);
	static bool Bool(const FJsonObject& Json, const TCHAR* Key, bool Default);

protected:
	UFlatSpriteComponent* CreateSprite(FName Name, USceneComponent* Parent);
	UFlatSpriteComponent* AddRuntimeSprite(USceneComponent* Parent);
	USceneComponent* CreateRoot();

	float LabelOffsetZ = -40.f;
};

/** 静态实体：平台、地面、墙 */
UCLASS()
class TAPTAP_API ASolidBlock : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ASolidBlock();
	virtual void Configure(const FJsonObject& Json) override;
	void Setup(const FVector2D& Center, const FVector2D& Extent, bool bPlatformArt);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Box;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> Sprite;
};

/** 背景 + 地面图 + 漂浮气泡 + 游戏机边框 */
UCLASS()
class TAPTAP_API ABackdrop : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ABackdrop();
	/** 读取布局 JSON 根节点的 "background" / "frame"（资源清单里的 key） */
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	FString BackgroundKey = TEXT("L1.Background");
	FString FrameKey = TEXT("Common.Frame");

	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Background;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Frame;
	/** 顶部栏底板：和 UI 稿一样放在边框下面，边缘被边框盖住 */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> TopBar;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> GroundSprite;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Bubbles;
	TArray<FVector4f> BubbleState; // x, 速度, 相位, 大小
};

/** 水泵：顶部压板有重量（粘土或角色）就向上喷水 */
UCLASS()
class TAPTAP_API APump : public AGreyboxActor
{
	GENERATED_BODY()

public:
	APump();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsActive() const { return bActive; }
	bool IsPressing(const AActor* Who) const;
	bool SampleFlow(const FVector& Pos, const AActor* Who, FFlowSample& Out) const;
	float GetTopZ() const;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Base;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> PadTrigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> BaseSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PadSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Beam;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Chevrons;

	float Width = 110.f;
	float Height = 46.f;
	bool bBonusClay = false;
	bool bActive = false;
	float ActiveBlend = 0.f;
	float Time = 0.f;
	TArray<TWeakObjectPtr<AActor>> Weights;
};

/** 水宝宝：被三角尖端以足够速度扎到就会爆开，放出里面的东西 */
UCLASS()
class TAPTAP_API AWaterBaby : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AWaterBaby();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	void Pop();
	float GetRadius() const { return Radius; }
	bool IsPopped() const { return bPopped; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Sphere;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> ContentSprite;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Droplets;

	float Radius = 60.f;
	FString Content; // "star" / "ring" / ""
	FString RingLabel;
	bool bPopped = false;
	float PopTime = 0.f;
	float Time = 0.f;
};

/** 收集用的奖励星星 */
UCLASS()
class TAPTAP_API ARewardStar : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ARewardStar();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Trigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	float Time = 0.f;
	bool bCollected = false;
};

/** 套圈用的圆环 */
UCLASS()
class TAPTAP_API ARing : public AGreyboxActor
{
	GENERATED_BODY()

public:
	enum class EState : uint8 { Free, OnSpike, OnStick };

	ARing();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void SetFree(const FVector2D& Velocity = FVector2D::ZeroVector);
	FVector2D GetVelocity2D() const;
	void SetVelocity2D(const FVector2D& Velocity);
	void AttachToPeg(int32 PegIndex, bool bSnap);
	void Launch(const FVector2D& Velocity);
	EState GetState() const { return State; }
	bool IsFree() const { return State == EState::Free; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Sphere;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;

	EState State = EState::Free;
	int32 Peg = INDEX_NONE;
	float ReleaseGrace = 0.f;
	FVector2D LaunchVelocity = FVector2D::ZeroVector;
	float LaunchHold = 0.f; // 弹射后锁定速度的时间，避免跷跷板继续推动造成轨迹随帧率变化
};

/** 木棍：圆环的目标 */
UCLASS()
class TAPTAP_API AStick : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AStick();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;

private:
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	float TopZ = 420.f;
	float BottomZ = 40.f;
};

/** 漂浮的塑料鱼，背上的尖刺套着一个圆环 */
UCLASS()
class TAPTAP_API AFish : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AFish();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCapsuleComponent> Body;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	bool bHasRing = true;
	FString RingLabel;
};

/** 漂浮的水母（静止的支点） */
UCLASS()
class TAPTAP_API AJellyfish : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AJellyfish();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Dome;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	float Time = 0.f;
};

/** 跷跷板：两侧按重量缓慢倾斜；粘土从高处砸到翘起的一端会快速翻转，把另一端槽里的圆环弹出去 */
UCLASS()
class TAPTAP_API ASeesaw : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ASeesaw();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void OnImpact(AClayPiece* Piece, const FVector& Velocity, const FVector& Point);

private:
	FVector2D PlankDir() const;
	float LeverOf(const FVector& Pos) const;

	UPROPERTY()
	TObjectPtr<USceneComponent> Arm;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Plank;
	UPROPERTY()
	TObjectPtr<UBoxComponent> LipOuter;
	UPROPERTY()
	TObjectPtr<UBoxComponent> LipInner;
	UPROPERTY()
	TObjectPtr<UBoxComponent> WeightZone;
	UPROPERTY()
	TObjectPtr<UBoxComponent> PivotBox;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PlankSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PivotSprite;

	float Half = 125.f;
	float MaxAngle = 14.f;
	float Angle = -14.f;
	float TargetAngle = -14.f;
	float FlipTimer = 0.f;
	FVector2D LaunchVelocity = FVector2D(-430.0, 640.0);
	bool bHasRing = true;
	FString RingLabel;
};

/** 出口：3 个圆环都套上后从下方缓缓升起 */
UCLASS()
class TAPTAP_API AExitGate : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AExitGate();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void Open();
	bool IsOpen() const { return bOpen; }

private:
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);
	void ApplyRise(float Alpha);

	UPROPERTY()
	TObjectPtr<USceneComponent> Mover;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> PlatformBox;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> DoorTrigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PlatformSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> DoorSprite;

	float Rise = 140.f;
	bool bOpen = false;
	float OpenTime = -1.f;
};
