// 2D 关卡：套圈关02（关卡 6）的机关（送圈平台、管道、小星星、水面）。由 AClayGameMode 根据 Level6_Layout.json 生成。
// 设计与决策见 Docs/系统设计/2D关卡-套圈关02.md（决策 K1～K10）。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxActors.h"
#include "Level6Actors.generated.h"

class AClayPlayer;
class ARing;
class USoundWaveProcedural;

/**
 * 送圈平台（决策 K3）：按钮被角色或粘土压住时，平台从 arm 的起点往右匀速伸出，托着一个圆环，
 * 伸到 maxLength 再缩回，循环往复；松开按钮，平台立刻消失，圆环从当时的位置掉下去。
 * 按下时如果还有圆环没送完，场上上一个没套中的圆环消失、平台上出现新的。
 * 布局 JSON：x、z（按钮底边中心）、w、arm [x, 顶面 z]（平台的固定端）、maxLength、speed、thickness、rings（要送几个）、ringLabel
 */
UCLASS()
class TAPTAP_API ARingFeeder : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ARingFeeder();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsPressed() const { return bPressed; }
	/** 平台现在伸出多长 */
	float GetLength() const { return Length; }
	float GetMaxLength() const { return MaxLength; }
	FVector2D GetArmStart() const { return ArmStart; }
	/** 托着的圆环现在的 x（没有托着时返回 false） */
	bool GetHeldRingX(float& OutX) const;
	int32 GetDelivered() const;
	int32 GetRingCount() const { return RingCount; }

private:
	void SetArm(float NewLength);
	FVector2D RingPosAt(float AtLength) const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Base;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> PadTrigger;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Arm;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> ButtonSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> ArmSprite;

	float Width = 110.f;
	float Height = 30.f;
	FVector2D ArmStart = FVector2D::ZeroVector;
	float MaxLength = 600.f;
	float Speed = 140.f;
	float Thickness = 22.f;
	int32 RingCount = 2;
	FString RingLabel;

	bool bPressed = false;
	float PressBlend = 0.f;
	float Length = 0.f;
	float Dir = 1.f;
	TWeakObjectPtr<ARing> HeldRing;
	TArray<TWeakObjectPtr<ARing>> Spawned;
	TArray<TWeakObjectPtr<AActor>> Weights;
};

/**
 * 管道（决策 K4、K9）：管身是实体。朝上的管道（入口）：角色分裂够 minSplits 块、站在管口上就钻进去，
 * 从 to 指向的管道（朝下，出口）下面掉出来，吐出的粘土飞回身上；块数不够时第一次碰到给提示。
 * 布局 JSON：id、x（中心）、z（管口高度）、dir（"up" / "down"）、w（管口宽）、to、minSplits
 */
UCLASS()
class TAPTAP_API APipe : public AGreyboxActor
{
	GENERATED_BODY()

public:
	APipe();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsEntrance() const { return bUp; }
	float GetMouthZ() const { return MouthZ; }
	float GetWidth() const { return Width; }
	int32 GetMinSplits() const { return MinSplits; }
	const FString& GetTargetId() const { return TargetId; }
	/** 钻过几次（自动测试用） */
	int32 TravelCount = 0;

private:
	void Travel(AClayPlayer* Player);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Body;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;

	bool bUp = true;
	float MouthZ = 0.f;
	float Width = 140.f;
	int32 MinSplits = 2;
	FString TargetId;
	float Cooldown = 0.f;
	bool bHintShown = false;
};

/**
 * 小星星（决策 K5）：碰到就消失 + 音效 + 一圈闪光，GameMode 计数（不算目标）。
 * 布局 JSON："Coin"：x、z；"CoinLine"：points [[x, z], ...]、step（由 GameMode 拆成一颗颗）
 */
UCLASS()
class TAPTAP_API ACoin : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ACoin();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	/** CoinLine 生成的星星：放到这个位置 */
	void Setup(const FVector2D& Pos);
	bool IsCollected() const { return bCollected; }

private:
	void Collect();

	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Flash;

	FVector2D Home = FVector2D::ZeroVector;
	float Radius = 22.f;
	float Time = 0.f;
	bool bCollected = false;
	float CollectTime = 0.f;
};

/** 水面（决策 K2）：水位线上的一条波浪线 + 线以下一层很淡的蓝色。有 tuning.waterLineZ 时由 GameMode 生成 */
UCLASS()
class TAPTAP_API AWaterSurface : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AWaterSurface();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Tint;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Waves;
	float Time = 0.f;
};

/** 程序生成的小音效（项目里还没有音效素材） */
namespace ClaySfx
{
	/** 收集小星星的「叮」 */
	void PlayCoin(const UObject* WorldContext);
}
