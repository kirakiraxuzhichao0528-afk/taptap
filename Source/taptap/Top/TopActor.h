// 陀螺关：一只陀螺（玩家或敌人）。只负责状态和画面，移动与碰撞统一在 ATopGameMode::StepSim 里算（决策 G12）。
// 坐标：沿用 2D 关卡的 XZ 平面（屏幕右 = +X，屏幕上 = +Z）；俯视玩法里屏幕上方就当作「北」。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Greybox/GreyboxArt.h"
#include "Top/TopParts.h"
#include "TopActor.generated.h"

class UFlatSpriteComponent;

enum class ETopKind : uint8
{
	Player,
	/** 木桩陀螺：不会主动动，被撞开后慢慢回原位（G-3 起只在自动测试里用） */
	Dummy,
	// ---- G-3 敌人（决策 G20） ----
	/** 游走型（小鱼）：随机游荡，比玩家小时看到玩家就逃 */
	Wanderer,
	/** 追击型：靠近玩家，蓄力后冲撞 */
	Chaser,
	/** 弹幕型：和玩家保持距离绕圈，定时甩弹幕 */
	Shooter,
	/** 大块头：又大又重，慢慢逼近 */
	Brute,
	/** Boss（G-5）：10 级出场，追你、冲撞、甩弹幕；碰到就咬合 */
	Boss,
};

UCLASS()
class TAPTAP_API ATop : public APawn
{
	GENERATED_BODY()

public:
	ATop();

	void Init(ETopKind InKind, float InRadius, const FLinearColor& InColor, const FVector2D& InPos);

	/** 玩家：按等级和配件重新算半径、质量、转速上限，并刷新画面（升级、装配件后调用） */
	void RecomputeStats();

	/** 每帧更新画面：旋转、晃动、倒下、体型对比描边、护盾 */
	void UpdateVisual(float DeltaSeconds, float PlayerRadius, bool bShowCompare);

	bool IsPlayer() const { return Kind == ETopKind::Player; }
	bool IsAlive() const { return !bToppled; }
	/** 转速比例（0～1，画面和手感用） */
	float SpinFrac() const;
	/** 转速能存到多少（吞噬：上限的 150%） */
	float SpinCap() const;
	/** 碰撞时用的质量（稳住时更重） */
	float EffectiveMass() const;
	/** 掉转速；归零就倒下 */
	void Damage(float Amount);
	void Topple();
	/** 回到原位、转速回满 */
	void Revive();
	int32 Star(ETopPart P) const { return Loadout.StarOf(P); }

	// ---- 模拟状态（由 GameMode 读写） ----
	ETopKind Kind = ETopKind::Dummy;
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Vel = FVector2D::ZeroVector;
	FVector2D Home = FVector2D::ZeroVector;
	float Radius = 40.f;
	float Mass = 1.f;
	float Spin = 1000.f;
	float MaxSpin = 1000.f;
	/** 画面旋转角（度，顺时针为负） */
	float Angle = 0.f;

	// 输入（玩家由控制器每帧写入，自动测试也写这里）
	FVector2D InputDir = FVector2D::ZeroVector;
	bool bBrake = false;
	bool bDashPressed = false;

	float DashTimer = 0.f;
	float DashCooldownLeft = 0.f;
	bool bToppled = false;
	float ToppleTimer = 0.f;
	float RespawnTimer = 0.f;
	/** 被撞后弹一下 */
	float HitFlash = 0.f;

	// ---- 成长与配件（玩家） ----
	int32 Level = 1;
	float Xp = 0.f;
	FTopLoadout Loadout;
	bool bShield = false;
	float ShieldTimer = 0.f;
	float BladeTimer = 0.f;
	float OrbitAngle = 0.f;
	/** 连闪：还剩多久可以再冲一次（0 = 不能） */
	float SecondDashLeft = 0.f;
	float BallDashCooldown = 0.f;
	float WindEmitTimer = 0.f;
	/** 区块冲量的记号：区块编号 → 已经吃过的那一次（冲击波 / 钢琴键） */
	TMap<int32, int32> ZoneMarks;
	/** 被刃旋风打到后的无敌时间（敌人） */
	float OrbitHitCooldown = 0.f;

	// ---- 敌人行为（G-3） ----
	bool IsEnemy() const { return Kind != ETopKind::Player && Kind != ETopKind::Dummy; }
	FVector2D WanderTarget = FVector2D::ZeroVector;
	float AiTimer = 0.f;
	/** 追击型：蓄力剩余时间（> 0 时原地发抖） */
	float WindUp = 0.f;
	float ChargeCooldown = 0.f;
	/** 弹幕型：开火计时、甩法（0 环形 1 螺旋 2 扇形）、螺旋剩余时间和角度 */
	float FireTimer = 0.f;
	uint8 Pattern = 0;
	float SpiralLeft = 0.f;
	float SpiralAngle = 0.f;
	float SpiralEmit = 0.f;
	/** 绕圈方向（+1 / -1） */
	float OrbitSign = 1.f;
	/** 倒下时掉碎片的倍数 */
	float ShardMul = 1.f;

private:
	void RefreshArt();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> ShadowSprite;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> BodySprite;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> OutlineSprite;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> ShieldSprite;

	FLinearColor Color = FLinearColor::White;
	FLinearColor RingColor = FLinearColor::Transparent;
	float ArtRadius = -1.f;
	float WobblePhase = 0.f;
};

/** 场地里不动的东西（地面、围墙、立柱）：一张图 */
UCLASS()
class TAPTAP_API ATopProp : public AActor
{
	GENERATED_BODY()

public:
	ATopProp();
	UFlatSpriteComponent* GetSprite() const { return Sprite; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> Sprite;
};

/** 一组同一张图的精灵（碎片、飞刃、尾迹）：GameMode 每帧摆位置，没用到的隐藏 */
UCLASS()
class TAPTAP_API ATopSpritePool : public AActor
{
	GENERATED_BODY()

public:
	ATopSpritePool();
	void Setup(const FGreyArt& Art, int32 Count, int32 Layer);
	int32 Num() const { return Sprites.Num(); }
	/** 摆第 Index 个；Index 超出池子大小时忽略 */
	void Place(int32 Index, const FVector2D& Pos, float Scale, float Angle, const FLinearColor& Tint);
	/** 隐藏 Used 之后的所有精灵 */
	void HideFrom(int32 Used);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UFlatSpriteComponent>> Sprites;
};

/** 撞击火花 + 震荡波纹：固定大小的粒子池 */
UCLASS()
class TAPTAP_API ATopFx : public AActor
{
	GENERATED_BODY()

public:
	ATopFx();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 在 Pos 处沿 Dir 两侧喷出 Count 颗火花 */
	void Burst(const FVector2D& Pos, const FVector2D& Dir, int32 Count, float Speed);
	/** 一圈扩散的波纹（震荡、升级） */
	void Ripple(const FVector2D& Pos, float Radius, const FLinearColor& Color);

private:
	struct FParticle
	{
		FVector2D Pos = FVector2D::ZeroVector;
		FVector2D Vel = FVector2D::ZeroVector;
		float Life = 0.f;
		float MaxLife = 1.f;
		float Size = 1.f;
	};
	TArray<FParticle> Particles;

	struct FRipple
	{
		FVector2D Pos = FVector2D::ZeroVector;
		float Radius = 100.f;
		float Life = 0.f;
		FLinearColor Color = FLinearColor::White;
	};
	TArray<FRipple> Ripples;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UFlatSpriteComponent>> Sprites;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UFlatSpriteComponent>> RippleSprites;

	int32 Next = 0;
	int32 NextRipple = 0;
};
