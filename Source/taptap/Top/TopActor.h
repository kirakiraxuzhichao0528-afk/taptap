// 陀螺关：一只陀螺（玩家或敌人）。只负责状态和画面，移动与碰撞统一在 ATopGameMode::StepSim 里算（决策 G12）。
// 坐标：沿用 2D 关卡的 XZ 平面（屏幕右 = +X，屏幕上 = +Z）；俯视玩法里屏幕上方就当作「北」。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TopActor.generated.h"

class UFlatSpriteComponent;

enum class ETopKind : uint8
{
	Player,
	/** G-1 用来撞的木桩陀螺：不会主动动，被撞开后慢慢回原位，倒下后复活 */
	Dummy,
};

UCLASS()
class TAPTAP_API ATop : public APawn
{
	GENERATED_BODY()

public:
	ATop();

	void Init(ETopKind InKind, float InRadius, const FLinearColor& InColor, const FVector2D& InPos);

	/** 每帧更新画面：旋转、晃动、倒下、体型对比描边 */
	void UpdateVisual(float DeltaSeconds, float PlayerRadius, bool bShowCompare);

	bool IsPlayer() const { return Kind == ETopKind::Player; }
	bool IsAlive() const { return !bToppled; }
	float SpinFrac() const;
	/** 碰撞时用的质量（稳住时更重） */
	float EffectiveMass() const;
	/** 掉转速；归零就倒下 */
	void Damage(float Amount);
	void Topple();
	/** 木桩陀螺复活：回到原位、转速回满 */
	void Revive();

	// ---- 模拟状态（由 GameMode 读写） ----
	ETopKind Kind = ETopKind::Dummy;
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Vel = FVector2D::ZeroVector;
	FVector2D Home = FVector2D::ZeroVector;
	float Radius = 40.f;
	float Mass = 1.f;
	float Spin = 1000.f;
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
	/** 被撞后闪白 */
	float HitFlash = 0.f;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> ShadowSprite;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> BodySprite;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> OutlineSprite;

	FLinearColor Color = FLinearColor::White;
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

/** 撞击火花：一个固定大小的粒子池 */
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

	UPROPERTY(Transient)
	TArray<TObjectPtr<UFlatSpriteComponent>> Sprites;

	int32 Next = 0;
};
