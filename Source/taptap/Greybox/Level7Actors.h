// 2D 关卡：套圈关03（关卡 7）的机关（尖刺、顶上的按钮、玻璃管）。由 AClayGameMode 根据 Level7_Layout.json 生成。
// 设计与决策见 Docs/系统设计/2D关卡-套圈关03.md（决策 K11～K18）。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxActors.h"
#include "Level7Actors.generated.h"

class ARing;

/**
 * 尖刺（决策 K16）：一排立在地上的尖刺，角色碰到就回出生点（放下的粘土全部收回）。
 * 布局 JSON：x0、x1、z（底边，默认地面）、h（高）
 */
UCLASS()
class TAPTAP_API ASpikes : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ASpikes();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 碰到过几次（自动测试用） */
	int32 HitCount = 0;

private:
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	float X0 = 0.f;
	float X1 = 100.f;
	float Bottom = 0.f;
	float Height = 46.f;
};

/**
 * 顶上的按钮（决策 K14）：挂在可玩区顶上，下面吊着一个圆环。角色跳起来用头顶一下按钮，
 * delay 秒后圆环掉下去（套在正下方的珊瑚上）；圆环没套中、掉到地上 1 秒后回来挂着（决策 K18）。
 * 布局 JSON：x、z（按钮朝下那一面的高度）、w、delay、ringLabel
 */
UCLASS()
class TAPTAP_API ACeilingButton : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ACeilingButton();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	float GetBottomZ() const { return BottomZ; }
	bool IsRingHanging() const;
	int32 PressCount = 0;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Box;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PlateSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> ButtonSprite;

	float BottomZ = 700.f;
	float Width = 104.f;
	float Height = 27.f;
	float Delay = 0.8f;
	FString RingLabel;
	TWeakObjectPtr<ARing> Ring;
	float ReleaseTimer = -1.f;
	float PressBlend = 0.f;
	float Cooldown = 0.f;
};

/**
 * 玻璃管（决策 K15）：一条半透明的通道。墙是实体（管口小，分裂 2 块才钻得进），里面正常走跳。
 * 从出口那头（最后一段空间的外面）出来时，放出去的粘土全部飞回身上（决策 K19）。
 * 布局 JSON：rooms [[x0, z0, x1, z1], ...]（管子里面的空间）、walls [[x0, z0, x1, z1], ...]（管壁，实体）、
 * path [[x, z], ...]（中线，直角折线）、outer（外径）。由 Tools/prepare_ring03_layout.py 按管子的中线算好。
 * 有美术图（R3.TubeH / TubeV / TubeCorner / CollarH / CollarV）时按中线拼：直管拉长、拐弯处放弯头、两个管口套塑料环；
 * 没有时画淡青色的色块
 */
UCLASS()
class TAPTAP_API AGlassTube : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AGlassTube();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 角色在不在管子里面（自动测试用） */
	bool Contains(const FVector2D& P) const;

private:
	/** 按中线拼美术图（直管 + 弯头 + 塑料环）；没有美术图时返回 false */
	bool BuildArt();

	TArray<FBox2D> Rooms;
	TArray<FBox2D> Walls;
	TArray<FVector2D> Path;
	float Outer = 144.f;
	bool bWasInside = false;
};
